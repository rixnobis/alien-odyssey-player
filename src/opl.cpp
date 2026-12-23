#include "opl.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Addresses in comments are those of OPL3.MDI, the offset in the file. The other three drivers are the same source with other constants.

namespace {

enum Update : uint8_t {
    Pitch = 0x01,
    Connection = 0x08,
    Waveforms = 0x10,
    Envelopes = 0x20,
    Levels = 0x40,
    Flags = 0x80,
    Everything = 0xf9,
};

uint8_t scale(int a, int b) {
    const int product = (a * b * 2) >> 8;
    return product == 0 ? 0 : uint8_t(product + 1);
}

// Voices 0-2 and 9-11 can be joined with the voice three higher.
bool firstOfFour(int voice) { return voice % 9 < 3; }

}  // namespace

OplSynth::OplSynth(Chip chip, Stereo stereo)
    : opl3_(chip == Chip::Opl3),
      swap_(stereo == Stereo::Sbpro2),
      slotCount_(opl3_ ? 20 : 16),
      voiceCount_(opl3_ ? 18 : 9) {
    // The table at 7da: an octave from C in 16 steps per semitone, 689.765 being middle C in block 3. This gives all 192 of its numbers. From
    // 1024 on the numbers are halved, and the table says so in its top bit.
    for (int i = 0; i < 192; i++) {
        const double number = 689.765 * std::exp2(i / 192.0);
        frequencies_[i] = number < 1023.5 ? uint16_t(std::lround(number)) : uint16_t(0x8000 | std::lround(number / 2));
    }
    reset();
}

void OplSynth::write(int reg, uint8_t value) {
    if (onWrite) onWrite(uint16_t(reg), value);
    // Buffered writes come two chip samples apart, about the pace of the driver with its waits. Written at once, a note off and on again would
    // not start a new envelope.
    OPL3_WriteRegBuffered(&chip_, uint16_t(reg), value);
}

void OplSynth::writeOperator(int voice, int index, uint8_t base, uint8_t value) {
    const int local = voice % 9;
    write((voice / 9) << 8 | (base + local / 3 * 8 + local % 3 + index * 3), value);
}

void OplSynth::writeVoice(int voice, uint8_t base, uint8_t value) { write((voice / 9) << 8 | (base + voice % 9), value); }

// 2bf7 and 2f91. The values are the driver's tables at a1a and b0f.
void OplSynth::reset() {
    OPL3_Reset(&chip_, 44100);
    if (opl3_) {
        write(0x105, 1);
        write(0x104, 0);
    }
    const auto initial = [](int reg) -> uint8_t {
        const int local = reg & 0xff;
        const int number = local & 0x1f;
        if (reg == 0x01) return 0x20;
        if (reg == 0x04) return 0x60;
        if (reg == 0xbd) return 0xc0;
        if (reg == 0x105) return 1;
        if (local < 0x20 || local > 0x95 || number > 0x15) return 0;
        switch (local >> 5) {
            case 1:
                return 0x01;
            case 2:
                return 0x3f;
            case 3:
                return 0xff;
            default:
                return 0x0f;
        }
    };
    for (int half = 0; half < (opl3_ ? 2 : 1); half++) {
        for (int reg = 1; reg <= 0xf5; reg++) write(half << 8 | reg, initial(half << 8 | reg));
    }
    timbres_.clear();
    slots_.fill({});
    channels_.fill({});
    owner_.fill(none);
    lastVoice_ = lastFourVoice_ = none;
    fourOperators_ = 0;
}

// The tunes use a tenth of the range of the chip; this puts them beside the sound of the videos.
constexpr int LOUDER = 4;

void OplSynth::render(int16_t* stereo, int n) {
    for (int i = 0; i < n; i++) {
        int16_t frame[2];
        OPL3_GenerateResampled(&chip_, frame);
        for (int side = 0; side < 2; side++, stereo++) {
            // Many of the chip's waves are only above zero. A sound card has a capacitor behind it that takes the middle away.
            const float in = float(frame[side] * LOUDER);
            level_[side] += (in - level_[side]) * 0.001f;
            *stereo = int16_t(std::clamp(*stereo + int(in - level_[side]), -32768, 32767));
        }
    }
}

void OplSynth::setBank(const std::vector<uint8_t>& bank) { bank_ = bank; }

// The library is a list of (patch, bank, u32 offset) closed by bank 255; at the offset, u16 length, transposition, then the registers.
std::optional<OplSynth::Timbre> OplSynth::read(uint8_t bank, uint8_t patch) const {
    for (size_t at = 0; at + 6 <= bank_.size() && bank_[at + 1] != 0xff; at += 6) {
        if (bank_[at] != patch || bank_[at + 1] != bank) continue;
        const size_t offset = bank_[at + 2] | bank_[at + 3] << 8 | bank_[at + 4] << 16 | size_t(bank_[at + 5]) << 24;
        if (offset + 2 > bank_.size()) return {};
        const size_t length = bank_[offset] | bank_[offset + 1] << 8;
        // 14 bytes are two operators, 25 are four. Other lengths are timbres that change with time, which no library of the game has.
        if ((length != 14 && length != 25) || offset + length > bank_.size()) return {};
        const uint8_t* data = bank_.data() + offset;
        const auto readOperator = [](const uint8_t* d) { return Operator{d[0], d[1], d[2], d[3], d[4]}; };
        Timbre timbre;
        timbre.transpose = data[2];
        auto& first = timbre.pairs[0];
        first.operators = {readOperator(data + 3), readOperator(data + 9)};
        first.feedback = data[8] & 0x0e;
        first.connection = data[8] & 1;
        first.carriers = first.connection | 2;
        // The OPL2 drivers do not know four operators.
        if (length == 25 && opl3_) {
            timbre.fourOperators = true;
            auto& second = timbre.pairs[1];
            second.operators = {readOperator(data + 14), readOperator(data + 20)};
            second.connection = data[8] >> 7;
            const int algorithm = first.connection | second.connection << 1;
            first.carriers = algorithm == 0 ? 0 : algorithm == 2 ? 2 : 1;
            second.carriers = algorithm == 3 ? 3 : 2;
        }
        return timbre;
    }
    return {};
}

const OplSynth::Timbre* OplSynth::find(uint8_t bank, uint8_t patch) const {
    const auto found = timbres_.find(uint16_t(bank << 8 | patch));
    return found == timbres_.end() ? nullptr : &found->second;
}

// 2ec5. The driver's store holds 192 timbres or 4096 bytes and then drops the one unused for longest; no program of the game loads that many.
void OplSynth::installTimbre(uint8_t bank, uint8_t patch) {
    if (find(bank, patch)) return;
    const auto timbre = read(bank, patch);
    if (!timbre) return;
    const auto* installed = &timbres_.emplace(uint16_t(bank << 8 | patch), *timbre).first->second;
    for (auto& channel : channels_) {
        if (channel.bank == bank && channel.program == patch) channel.timbre = installed;
    }
}

// 3b04
void OplSynth::event(uint8_t status, uint8_t a, uint8_t b) {
    const int number = status & 0x0f;
    auto& channel = channels_[number];
    switch (status & 0xf0) {
        case 0x80:
            noteOff(number, a);
            break;
        case 0x90:
            if (b == 0) {
                noteOff(number, a);
            } else {
                noteOn(number, a, b);
            }
            break;
        case 0xb0:
            controller(number, a, b);
            break;
        case 0xc0:
            channel.program = a;
            channel.timbre = find(channel.bank, a);
            break;
        case 0xe0:
            channel.bendLow = a;
            channel.bendHigh = b;
            updateChannel(number, Pitch);
            break;
        default:
            break;
    }
}

void OplSynth::controller(int number, uint8_t which, uint8_t value) {
    auto& channel = channels_[number];
    switch (which) {
        case 1:
            channel.modulation = value;
            updateChannel(number, Flags);
            break;
        case 6:
            channel.bendRange = value;
            break;
        case 7:
            channel.volume = value;
            updateChannel(number, Levels);
            break;
        case 10:
            channel.pan = value;
            // The OPL2 drivers write the levels again instead, to no effect.
            updateChannel(number, opl3_ ? Connection : Levels);
            break;
        case 11:
            channel.expression = value;
            updateChannel(number, Levels);
            break;
        case 64:
            channel.sustain = value;
            if (value < 64) releaseSustained(number);
            break;
        case 112:
            channel.protect = value;
            break;
        case 114:
            channel.bank = value;
            break;
        case 121:
            channel.sustain = 0;
            releaseSustained(number);
            channel.modulation = 0;
            channel.expression = 127;
            channel.bendLow = 0;
            channel.bendHigh = 64;
            updateChannel(number, Flags | Levels | Pitch);
            break;
        case 123:
            for (int i = 0; i < slotCount_; i++) {
                if (slots_[i].used && slots_[i].channel == number) noteOff(number, slots_[i].key);
            }
            break;
        default:
            // 113 protects the timbre from being dropped from the store. Reverb and chorus (91, 93) do nothing here.
            break;
    }
}

void OplSynth::updateChannel(int channel, uint8_t what) {
    for (int i = 0; i < slotCount_; i++) {
        auto& slot = slots_[i];
        if (!slot.used || slot.channel != channel) continue;
        slot.update |= what;
        updateVoice(slot);
    }
}

// 3ace. The driver passes the key, which for a drum is the pitch of its timbre and not the note: a drum held by the pedal may stay on.
void OplSynth::releaseSustained(int channel) {
    for (int i = 0; i < slotCount_; i++) {
        if (slots_[i].used && slots_[i].channel == channel && slots_[i].sustained) noteOff(channel, slots_[i].key);
    }
}

// 39df
void OplSynth::noteOn(int channel, uint8_t note, uint8_t velocity) {
    const Timbre* timbre = channel == drums ? find(127, note) : channels_[channel].timbre;
    if (!timbre) return;
    const auto free = std::find_if(slots_.begin(), slots_.begin() + slotCount_, [](auto& slot) { return !slot.used; });
    if (free == slots_.begin() + slotCount_) return;
    auto& slot = *free;
    slot = {};
    slot.used = true;
    slot.channel = uint8_t(channel);
    slot.note = note;
    // A drum's timbre holds the key to play, other timbres a number of semitones.
    slot.key = channel == drums ? timbre->transpose : note;
    slot.transpose = channel == drums ? 0 : int8_t(timbre->transpose);
    // The table at c04.
    slot.velocity = uint8_t(82 + 3 * (velocity >> 3));
    slot.keyOn = 0x20;
    slot.timbre = *timbre;
    assignVoice(slot);
}

// 397c
void OplSynth::noteOff(int channel, uint8_t note) {
    for (int i = 0; i < slotCount_; i++) {
        auto& slot = slots_[i];
        if (!slot.used || slot.note != note || slot.channel != channel) continue;
        if (channels_[channel].sustain >= 64) {
            slot.sustained = true;
        } else {
            releaseVoice(slot);
            slot.used = false;
        }
    }
}

// 3035: the next free voice after the last one given.
void OplSynth::assignVoice(Slot& slot) {
    if (slot.timbre.fourOperators) {
        for (int i = 0; i < 6; i++) {
            lastFourVoice_ = (lastFourVoice_ + 1) % 6;
            const int voice = lastFourVoice_ % 3 + lastFourVoice_ / 3 * 9;
            if (owner_[voice] == none && owner_[voice + 3] == none) return takeVoice(slot, voice);
        }
    } else {
        for (int i = 0; i < voiceCount_; i++) {
            lastVoice_ = (lastVoice_ + 1) % voiceCount_;
            if (owner_[lastVoice_] == none) return takeVoice(slot, lastVoice_);
        }
    }
    stealVoices();
}

void OplSynth::takeVoice(Slot& slot, int voice) {
    slot.voice = voice;
    owner_[voice] = slot.channel;
    if (slot.timbre.fourOperators) owner_[voice + 3] = slot.channel;
    channels_[slot.channel].voices++;
    slot.update = Everything;
    updateVoice(slot);
}

// 36a6. The more voices a channel has, the lower the rank of its notes; controller 112 raises them. The note without a voice of the highest
// rank takes the voice of the lowest rank unless that rank is higher, and so on with the ranks as they were at first.
void OplSynth::stealVoices() {
    std::array<int, maxSlots> ranks{};
    int count = 0;
    for (int i = 0; i < slotCount_; i++) {
        const auto& slot = slots_[i];
        if (!slot.used) continue;
        count++;
        const auto& channel = channels_[slot.channel];
        ranks[i] = (channel.protect >= 64 ? 0xffff : 0x7fff) - channel.voices;
    }
    while (count > 0) {
        int highest = 0;
        int lowest = 0xffff;
        int lowestFour = 0xffff;
        int waiting = none;
        int victim = none;
        int victimFour = none;
        for (int i = 0; i < slotCount_; i++) {
            const auto& slot = slots_[i];
            if (!slot.used) continue;
            const int rank = ranks[i];
            if (slot.voice == none) {
                if (rank < highest) continue;
                highest = rank;
                waiting = i;
                continue;
            }
            if (firstOfFour(slot.voice) && rank <= lowestFour) {
                lowestFour = rank;
                victimFour = i;
            }
            if (rank <= lowest) {
                lowest = rank;
                victim = i;
            }
        }
        if (highest < lowest || highest == 0 || victim == none) return;
        if (slots_[waiting].timbre.fourOperators) {
            if (victimFour == none) return;
            victim = victimFour;
            if (!slots_[victim].timbre.fourOperators) {
                // The driver looks up the partner by the number of the slot instead of the voice. Read as meant, since the game has no timbre of
                // four operators to compare with.
                const int partner = slots_[victim].voice + 3;
                for (int i = 0; i < slotCount_; i++) {
                    if (slots_[i].used && slots_[i].voice == partner) {
                        releaseVoice(slots_[i]);
                        slots_[i].used = false;
                    }
                }
            }
        }
        const int voice = slots_[victim].voice;
        releaseVoice(slots_[victim]);
        slots_[victim].used = false;
        takeVoice(slots_[waiting], voice);
        count--;
    }
}

// 30d7
void OplSynth::releaseVoice(Slot& slot) {
    if (slot.voice == none) return;
    slot.keyOn = 0;
    slot.update |= Pitch;
    updateVoice(slot);
    channels_[slot.channel].voices--;
    if (slot.timbre.fourOperators) owner_[slot.voice + 3] = none;
    owner_[slot.voice] = none;
    slot.voice = none;
}

// Register 104 joins pairs of voices.
void OplSynth::setFourOperators(int voice, bool on) {
    const int local = voice % 9;
    if (local >= 6) return;
    const uint8_t bit = uint8_t(1 << (local % 3 + voice / 9 * 3));
    const uint8_t joined = on ? fourOperators_ | bit : fourOperators_ & ~bit;
    if (joined == fourOperators_) return;
    fourOperators_ = joined;
    write(0x104, joined);
    if (on) return;
    // The other half of the parted voice is silenced.
    const int partner = local < 3 ? voice + 3 : voice - 3;
    writeOperator(partner, 0, 0x80, 0x0f);
    writeOperator(partner, 1, 0x80, 0x0f);
    writeVoice(partner, 0xb0, 0);
}

// 3134
void OplSynth::updateVoice(Slot& slot) {
    if (slot.voice == none) return;
    const auto& channel = channels_[slot.channel];
    const int volume = scale(scale(channel.volume, channel.expression), slot.velocity);
    if (opl3_) setFourOperators(slot.voice, slot.timbre.fourOperators);
    if (slot.timbre.fourOperators) {
        uint8_t update = slot.update & ~Pitch;
        updatePair(slot, slot.voice + 3, slot.timbre.pairs[1], volume, update);
    }
    updatePair(slot, slot.voice, slot.timbre.pairs[0], volume, slot.update);
    if (slot.update & Pitch) updatePitch(slot);
    slot.update = 0;
}

void OplSynth::updatePair(Slot& slot, int voice, const Pair& pair, int volume, uint8_t& update) {
    const auto& channel = channels_[slot.channel];
    const auto& operators = pair.operators;
    if (update & Flags) {
        // The modulation wheel is a switch for the chip's vibrato.
        const uint8_t vibrato = channel.modulation >= 64 ? 0x40 : 0;
        for (int i = 0; i < 2; i++) writeOperator(voice, i, 0x20, operators[i].flags | vibrato);
    }
    if (update & Levels) {
        for (int i = 0; i < 2; i++) {
            int level = ~operators[i].level & 0x3f;
            if (pair.carriers & (1 << i)) level = level * volume / 127;
            writeOperator(voice, i, 0x40, uint8_t((~level & 0x3f) | (operators[i].level & 0xc0)));
        }
    }
    if (update & Envelopes) {
        for (int i = 0; i < 2; i++) writeOperator(voice, i, 0x60, operators[i].attack);
        for (int i = 0; i < 2; i++) writeOperator(voice, i, 0x80, operators[i].sustain);
    }
    if (update & Waveforms) {
        writeOperator(voice, 1, 0xe0, operators[1].waveform);
        writeOperator(voice, 0, 0xe0, operators[0].waveform);
    }
    if (update & Connection) {
        uint8_t value = pair.feedback | pair.connection;
        if (opl3_) {
            uint8_t left = 0x10;
            uint8_t right = 0x20;
            if (swap_) std::swap(left, right);
            if (channel.pan < 100) value |= left;
            if (channel.pan > 27) value |= right;
        }
        writeVoice(voice, 0xc0, value);
    }
}

// 3586
void OplSynth::updatePitch(Slot& slot) {
    if (!slot.keyOn) {
        writeVoice(slot.voice, 0xb0, slot.blockShadow & ~0x20);
        return;
    }
    const auto& channel = channels_[slot.channel];
    const int bend = int16_t((((channel.bendHigh << 7 | channel.bendLow) - 0x2000) >> 5) * channel.bendRange);
    int key = slot.key + slot.transpose - 24;
    do key += 12;
    while (key < 0);
    while (key > 95) key -= 12;
    // In sixteenths of a semitone, from here the C below MIDI note 0 on; the 256 steps of the bend are a semitone.
    int pitch = (int16_t(bend + key * 256 + 8) >> 4) - 192;
    do pitch += 192;
    while (pitch < 0);
    while (pitch >= 8 * 192) pitch -= 192;
    const uint16_t entry = frequencies_[pitch % 192];
    int block = pitch / 192 - (entry & 0x8000 ? 0 : 1);
    int number = entry & 0x3ff;
    if (block < 0) {
        block = 0;
        number >>= 1;
    }
    writeVoice(slot.voice, 0xa0, uint8_t(number));
    slot.blockShadow = uint8_t(number >> 8 | block << 2 | slot.keyOn);
    writeVoice(slot.voice, 0xb0, slot.blockShadow);
}
