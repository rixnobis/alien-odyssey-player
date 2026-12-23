#include "xmi.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

// Addresses in comments are those of FOREST.EXE.

namespace {

uint32_t big32(std::span<const uint8_t> data, size_t at) {
    if (at + 4 > data.size()) return 0;
    return uint32_t(data[at]) << 24 | uint32_t(data[at + 1]) << 16 | uint32_t(data[at + 2]) << 8 | data[at + 3];
}

bool isTag(std::span<const uint8_t> data, size_t at, const char* tag) {
    return at + 8 <= data.size() && std::memcmp(data.data() + at, tag, 4) == 0;
}

// The body of the FORM XMID number `index` (32f90): either the file is one FORM XMID, or they are in a CAT XMID. AIL steps from chunk to chunk
// without padding odd lengths.
std::span<const uint8_t> findSequence(std::span<const uint8_t> file, int index) {
    size_t at = 0;
    while (isTag(file, at, "FORM") || isTag(file, at, "CAT ")) {
        const size_t end = std::min<size_t>(file.size(), at + 8 + big32(file, at + 4));
        if (!isTag(file, at + 8, "XMID")) {
            at += 8 + size_t(big32(file, at + 4));
            continue;
        }
        if (isTag(file, at, "FORM")) return index == 0 ? file.subspan(at + 12, end - at - 12) : std::span<const uint8_t>{};
        for (size_t form = at + 12; form + 12 <= end; form += 8 + size_t(big32(file, form + 4))) {
            if (!isTag(file, form + 8, "XMID") || index-- != 0) continue;
            const size_t formEnd = std::min<size_t>(end, form + 8 + big32(file, form + 4));
            return file.subspan(form + 12, formEnd - form - 12);
        }
        return {};
    }
    return {};
}

}  // namespace

void openSynth(MusicSynth& synth) {
    synth.reset();
    for (uint8_t channel = 0; channel < 16; channel++) {
        const uint8_t control = 0xb0 | channel;
        synth.event(control, 114, 0);
        synth.event(0xc0 | channel, 0, 0);
        synth.event(0xe0 | channel, 0, 0x40);
        static constexpr uint8_t defaults[][2] = {{112, 0}, {1, 0},   {7, 127}, {10, 64}, {11, 127}, {64, 0},
                                                  {91, 40}, {93, 0}, {100, 0}, {101, 0}, {38, 0},   {6, 2}};
        for (auto& [number, value] : defaults) synth.event(control, number, value);
    }
}

XmiSequencer::XmiSequencer(MusicSynth& synth) : synth_(synth) { initState(); }

int XmiSequencer::sequenceCount(std::span<const uint8_t> file) {
    int count = 0;
    while (!findSequence(file, count).empty()) count++;
    return count;
}

bool XmiSequencer::load(const std::vector<uint8_t>& file, int index) {
    end();
    status_ = Status::Stopped;
    events_.clear();
    branches_.clear();
    const auto sequence = findSequence(file, index);
    std::vector<std::pair<uint8_t, uint8_t>> timbres;
    for (size_t at = 0; at + 8 <= sequence.size(); at += 8 + size_t(big32(sequence, at + 4))) {
        const auto body = sequence.subspan(at + 8, std::min<size_t>(big32(sequence, at + 4), sequence.size() - at - 8));
        const auto little16 = [&](size_t p) { return uint16_t(body[p] | body[p + 1] << 8); };
        if (isTag(sequence, at, "EVNT")) {
            events_.assign(body.begin(), body.end());
        } else if (isTag(sequence, at, "TIMB") && body.size() >= 2) {
            timbres.clear();
            for (size_t i = 0; i < little16(0) && 4 + 2 * i <= body.size(); i++) timbres.emplace_back(body[2 + 2 * i], body[3 + 2 * i]);
        } else if (isTag(sequence, at, "RBRN") && body.size() >= 2) {
            branches_.clear();
            for (size_t i = 0; i < little16(0) && 8 + 6 * i <= body.size(); i++) {
                branches_.emplace_back(little16(2 + 6 * i), little16(4 + 6 * i) | uint32_t(little16(6 + 6 * i)) << 16);
            }
        }
    }
    if (events_.empty()) return false;
    for (auto [patch, bank] : timbres) synth_.installTimbre(bank, patch);
    initState();
    loopCount_ = 1;
    volume_ = volumeTarget_ = 127;
    volumeTime_ = volumePeriod_ = 0;
    tempo_ = 100;
    tempoTime_ = 0;
    return true;
}

// 33c70
void XmiSequencer::initState() {
    for (int i = 0; i < 16; i++) {
        auto& channel = channels_[i];
        channel.controllers.fill(-1);
        channel.program = channel.bendLow = channel.bendHigh = -1;
        channel.physical = i;
    }
    loops_.fill({});
    notes_.fill({});
    interval_ = 0;
    serviceCount_ = 0;
}

// 353f0
void XmiSequencer::start() {
    if (events_.empty()) return;
    stop();
    initState();
    position_ = 0;
    loopsLeft_ = loopCount_;
    status_ = Status::Playing;
}

// 35430: sustain, protection and locks the tune left on are undone, everything else stays in the synth.
void XmiSequencer::stop() {
    if (status_ != Status::Playing) return;
    status_ = Status::Stopped;
    releaseNotes();
    for (int i = 0; i < 16; i++) {
        auto& channel = channels_[i];
        const uint8_t control = 0xb0 | channel.physical;
        if (channel.controllers[64] >= 64) synth_.event(control, 64, 0);
        if (channel.controllers[111] >= 64) physical_[channel.physical].lock = Lock::Free;
        if (channel.controllers[112] >= 64) synth_.event(control, 112, 0);
        if (channel.controllers[110] >= 64) unlockChannel(channel.physical);
    }
}

// 35500 and 33a30
void XmiSequencer::resume() {
    if (status_ != Status::Stopped || events_.empty()) return;
    for (int i = 0; i < 16; i++) {
        if (channels_[i].controllers[110] < 64) continue;
        // AIL does not note whose lock it is here, so the channel stays silent.
        const int physical = lockChannel();
        channels_[i].physical = physical == -1 ? i : physical;
    }
    for (int i = 0; i < 16; i++) resend(i);
    status_ = Status::Playing;
}

void XmiSequencer::resend(int number) {
    const auto channel = channels_[number];
    const uint8_t low = uint8_t(number);
    const auto again = [&](uint8_t which) {
        if (channel.controllers[which] != -1) send(0xb0 | low, which, uint8_t(channel.controllers[which]));
    };
    again(114);
    if (channel.program != -1) send(0xc0 | low, uint8_t(channel.program), 0);
    if (channel.bendHigh != -1) send(0xe0 | low, uint8_t(channel.bendLow), uint8_t(channel.bendHigh));
    for (uint8_t which : keptControllers) {
        if (which != 114) again(which);
    }
}

void XmiSequencer::end() {
    stop();
    if (!events_.empty()) status_ = Status::Done;
}

// 35640
void XmiSequencer::setVolume(int volume, int milliseconds) {
    volumeTarget_ = volume;
    if (volume_ == volumeTarget_) return;
    if (milliseconds == 0) {
        volume_ = volumeTarget_;
    } else {
        volumeTime_ = 0;
        volumePeriod_ = milliseconds * 1000 / std::abs(volume_ - volumeTarget_);
    }
    sendVolumes();
}

void XmiSequencer::setMasterVolume(int volume) {
    if (volume == masterVolume_) return;
    masterVolume_ = volume;
    if (status_ == Status::Playing) sendVolumes();
}

void XmiSequencer::sendVolumes() {
    for (uint8_t i = 0; i < 16; i++) {
        if (channels_[i].controllers[7] != -1) send(0xb0 | i, 7, uint8_t(channels_[i].controllers[7]));
    }
}

// 35a40. The FOR loops in progress are forgotten.
bool XmiSequencer::branch(int index) {
    const auto found = std::ranges::find(branches_, index, [](auto& branch) { return int(branch.first); });
    if (found == branches_.end()) return false;
    position_ = found->second;
    interval_ = 0;
    loops_.fill({});
    return true;
}

uint32_t XmiSequencer::variableLength(size_t& position) const {
    uint32_t value = 0;
    for (int i = 0; i < 4; i++) {
        const uint8_t byte = byteAt(position++);
        value = value << 7 | (byte & 0x7f);
        if (!(byte & 0x80)) break;
    }
    return value;
}

void XmiSequencer::releaseNotes() {
    for (auto& note : notes_) {
        if (note.channel == -1) continue;
        send(0x80 | note.channel, note.key, 0);
        note.channel = -1;
    }
}

void XmiSequencer::releaseNotesOf(int channel) {
    for (auto& note : notes_) {
        if (note.channel != channel) continue;
        send(0x80 | note.channel, note.key, 0);
        note.channel = -1;
    }
}

void XmiSequencer::releaseNotesOn(int physical) {
    for (auto& note : notes_) {
        if (note.channel == -1 || channels_[note.channel].physical != physical) continue;
        send(0x80 | note.channel, note.key, 0);
        note.channel = -1;
    }
}

// 33250: what resume sends again.
void XmiSequencer::remember(int channel, uint8_t type, uint8_t a, uint8_t b) {
    auto& c = channels_[channel];
    if (type == 0xc0) c.program = a;
    if (type == 0xe0) {
        c.bendLow = a;
        c.bendHigh = b;
    }
    if (type == 0xb0 && (a == 110 || std::ranges::find(keptControllers, a) != keptControllers.end())) c.controllers[a] = b;
}

// 33420
void XmiSequencer::send(uint8_t status, uint8_t a, uint8_t b) {
    const uint8_t type = status & 0xf0;
    const uint8_t channel = status & 0x0f;
    remember(channel, type, a, b);
    if (type == 0xb0) return controller(channel, a, b);
    auto& physical = physical_[channels_[channel].physical];
    if (physical.lock == Lock::Locked && !physical.ours) return;
    physical.used = true;
    if (type == 0x90) physical.notes++;
    if (type == 0x80) physical.notes--;
    // Controller 107 mutes a channel by dropping its note-ons.
    if (type == 0x90 && channels_[channel].controllers[107] >= 64) return;
    synth_.event(type | channels_[channel].physical, a, b);
}

void XmiSequencer::controller(int channel, uint8_t number, uint8_t value) {
    auto& c = channels_[channel];
    auto& physical = physical_[c.physical];
    switch (number) {
        case 6:
            // The data entry of a file always means the pitch bend range.
            send(0xb0 | channel, 100, 0);
            send(0xb0 | channel, 101, 0);
            send(0xb0 | channel, 38, 0);
            break;
        case 7:
            value = uint8_t(std::clamp(volume_ * value * masterVolume_ / (127 * 127), 0, 127));
            break;
        case 109:
            branch(value);
            return;
        case 110:
            if (value >= 64) {
                if (physical.lock == Lock::Locked) return;
                const int locked = lockChannel();
                if (locked != -1) mapChannel(channel, locked);
            } else if (physical.lock == Lock::Locked) {
                releaseNotesOf(channel);
                unlockChannel(c.physical);
                mapChannel(channel, channel);
            }
            return;
        case 111:
            if (physical.lock != Lock::Locked) physical.lock = value >= 64 ? Lock::Protected : Lock::Free;
            return;
        case 116: {
            // FOR: a count of 0 repeats for ever.
            const auto free = std::ranges::find(loops_, -1, &Loop::count);
            if (free != loops_.end()) *free = {value, position_};
            return;
        }
        case 117: {
            // NEXT goes back to the event FOR, whose three bytes the caller then skips.
            if (value < 64) return;
            for (int i = 3; i >= 0; i--) {
                auto& loop = loops_[i];
                if (loop.count == -1) continue;
                if (loop.count == 0 || --loop.count != 0) {
                    position_ = loop.position;
                } else {
                    loop.count = -1;
                }
                return;
            }
            return;
        }
        case 118:
            // Resets the bar and beat count, which nothing here uses.
            return;
        case 119:
            if (onTrigger) onTrigger(channel, value);
            return;
        default:
            // 108 calls the program and 115 reads an array of the program for the value of the next controller; the game sets up neither.
            break;
    }
    if (physical.lock == Lock::Locked && !physical.ours) return;
    physical.used = true;
    synth_.event(0xb0 | c.physical, number, value);
}

// 35be0: of the synth's channels 8 down to 1 (counted from 0) the one with the fewest notes; one protected by controller 111 only when no other
// is left.
int XmiSequencer::lockChannel() {
    int best = -1;
    for (bool takeProtected : {false, true}) {
        int fewest = 0x7fffffff;
        for (int i = 8; i > 0; i--) {
            const auto& physical = physical_[i];
            if (physical.lock == Lock::Locked || (physical.lock == Lock::Protected && !takeProtected)) continue;
            if (physical.notes < fewest) {
                best = i;
                fewest = physical.notes;
            }
        }
        if (best != -1) break;
    }
    if (best == -1) return -1;
    synth_.event(0xb0 | best, 64, 0);
    releaseNotesOn(best);
    auto& physical = physical_[best];
    physical.ours = false;
    physical.before = physical.lock;
    physical.usedBefore = physical.used;
    physical.lock = Lock::Locked;
    return best;
}

// 35eb0
void XmiSequencer::mapChannel(int channel, int physical) {
    channels_[channel].physical = physical;
    if (physical_[physical].lock == Lock::Locked) physical_[physical].ours = true;
}

// 35d80: the channel goes back to who used it before, with its state.
void XmiSequencer::unlockChannel(int number) {
    auto& physical = physical_[number];
    if (physical.lock != Lock::Locked) return;
    physical.lock = physical.before;
    physical.used = physical.usedBefore;
    synth_.event(uint8_t(0xb0 | number), 64, 0);
    releaseNotesOn(number);
    if (physical.usedBefore) resend(number);
}

// 33e18-343ee: one quantised unit of the file's time.
void XmiSequencer::interval(bool& looped) {
    for (auto& note : notes_) {
        if (note.channel == -1 || --note.left > 0) continue;
        send(0x80 | note.channel, note.key, 0);
        note.channel = -1;
    }
    if (--interval_ > 0 || looped) return;
    while (true) {
        if (position_ >= events_.size()) {
            end();
            return;
        }
        const uint8_t status = events_[position_];
        if (status < 0x80) {
            // A delay of 0 lasts as long as one of 1.
            interval_ = status;
            position_++;
            return;
        }
        if (status == 0xff) {
            const uint8_t type = byteAt(position_ + 1);
            position_ += 2;
            const uint32_t length = variableLength(position_);
            if (type == 0x2f) {
                if (loopsLeft_ == 0 || --loopsLeft_ != 0) {
                    // The events of the start come with the next service.
                    position_ = 0;
                    looped = true;
                    return;
                }
                end();
                return;
            }
            // The tempo (0x51) and time signature (0x58) only drive AIL's bar count: the delays are already in 120ths of a second.
            position_ += length;
            continue;
        }
        if (status == 0xf0 || status == 0xf7) {
            position_++;
            const uint32_t length = variableLength(position_);
            position_ += length;
            continue;
        }
        const uint8_t type = status & 0xf0;
        send(status, byteAt(position_ + 1), byteAt(position_ + 2));
        if (type == 0x90) {
            const auto free = std::ranges::find(notes_, -1, &Note::channel);
            if (free == notes_.end()) {
                // AIL stops the tune when a 33rd note is due.
                end();
                return;
            }
            free->channel = status & 0x0f;
            free->key = byteAt(position_ + 1);
            position_ += 3;
            free->left = int(variableLength(position_));
        } else {
            // After NEXT or a branch this is the length of the event gone to, which is then skipped; delays and meta events are not.
            const uint8_t now = byteAt(position_);
            if (now >= 0x80 && now < 0xf0) position_ += (now & 0xe0) == 0xc0 ? 2 : 3;
            // Not in a valid file: AIL hangs here.
            if (status >= 0xf0) return end();
        }
        if (status_ != Status::Playing) return;
    }
}

// 33d90
void XmiSequencer::tick() {
    if (status_ != Status::Playing) return;
    serviceCount_++;
    tempoTime_ += tempo_;
    bool looped = false;
    while (tempoTime_ >= 100) {
        tempoTime_ -= 100;
        interval(looped);
        if (status_ != Status::Playing) return;
    }
    if (looped || volume_ == volumeTarget_) return;
    volumeTime_ += 1000000 / serviceRate;
    while (volume_ != volumeTarget_ && volumeTime_ >= volumePeriod_) {
        volumeTime_ -= volumePeriod_;
        volume_ += volume_ < volumeTarget_ ? 1 : -1;
    }
    // Every eighth service only, so the last steps of a ramp may never reach the synth.
    if ((serviceCount_ & 7) == 0) sendVolumes();
}

void XmiSequencer::render(int16_t* stereo, int n) {
    while (n > 0) {
        // frames_ counts in 1/120 frames: 44100 of them are a service.
        if (frames_ <= 0) {
            tick();
            frames_ += 44100;
        }
        const int frames = std::min(n, (frames_ + serviceRate - 1) / serviceRate);
        synth_.render(stereo, frames);
        stereo += 2 * frames;
        n -= frames;
        frames_ -= frames * serviceRate;
    }
}
