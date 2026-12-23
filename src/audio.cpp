#include "audio.h"

#include <algorithm>

Audio::~Audio() {
    if (stream_) SDL_DestroyAudioStream(stream_);
}

bool Audio::openDevice() {
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, MIX_RATE};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, this);
    if (stream_) SDL_ResumeAudioStreamDevice(stream_);
    return stream_ != nullptr;
}

void Audio::feed(void* self, SDL_AudioStream* s, int need, int) {
    std::vector<int16_t> buf((size_t)(need / 4 + 1) * 2, 0);
    ((Audio*)self)->render(buf.data(), (int)buf.size() / 2);
    SDL_PutAudioStreamData(s, buf.data(), (int)(buf.size() * 2));
}

Sound Audio::loadWav(const GameData& d, const std::string& name) {
    Bytes b;
    if (!d.load(name, b) || u32at(b, 0) != 0x46464952) return nullptr;
    auto s = std::make_shared<Sample>();
    uint32_t bits = 16;
    for (size_t p = 12; p + 8 <= b.size();) {
        uint32_t kind = u32at(b, p), size = u32at(b, p + 4);
        p += 8;
        if (kind == 0x20746d66) {  // "fmt "
            s->channels = (int)std::clamp(u16at(b, p + 2), 1u, 2u);
            s->rate = (int)u32at(b, p + 4);
            bits = u16at(b, p + 14);
        } else if (kind == 0x61746164) {  // "data"
            size_t n = std::min<size_t>(size, b.size() - p);
            if (bits == 8)
                for (size_t i = 0; i < n; i++) s->px.push_back((int16_t)((b[p + i] - 128) * 256));
            else
                for (size_t i = 0; i + 1 < n; i += 2) s->px.push_back((int16_t)u16at(b, p + i));
        }
        p += size + (size & 1);
    }
    return s->px.empty() ? nullptr : s;
}

void Audio::play(const Sound& s, bool once) {
    if (!s) return;
    std::lock_guard g(lock_);
    Voice* pick = nullptr;
    for (Voice& v : voices_) {
        if (!v.hold) pick = &v;
        else if (once && v.hold == s) return;
    }
    if (pick) *pick = {s, 0, once};
}

void Audio::stop(const Sound& s) {
    std::lock_guard g(lock_);
    for (Voice& v : voices_)
        if (v.hold == s) v = {};
}

void Audio::stopSounds() {
    std::lock_guard g(lock_);
    for (Voice& v : voices_) v = {};
    for (Voice& v : places_) v = {};
}

void Audio::playAt(int place, const Sound& s, bool loop, float left, float right) {
    std::lock_guard g(lock_);
    places_[place] = {s, 0, loop, left, right};
}

void Audio::moveAt(int place, float left, float right) {
    std::lock_guard g(lock_);
    places_[place].left = left;
    places_[place].right = right;
}

void Audio::stopAt(int place) {
    std::lock_guard g(lock_);
    places_[place] = {};
}

void Audio::holdAt(int place, bool on) {
    std::lock_guard g(lock_);
    places_[place].held = on;
}

bool Audio::busy(int place) {
    std::lock_guard g(lock_);
    return places_[place].hold != nullptr;
}

void Audio::fadeSounds(float share) {
    std::lock_guard g(lock_);
    share_ = share;
}

void Audio::queueFilm(const std::vector<int16_t>& stereo, int rate) {
    if (stereo.empty()) return;
    std::lock_guard g(lock_);
    film_.push_back({stereo, (double)rate / MIX_RATE});
}

void Audio::stopFilm() {
    std::lock_guard g(lock_);
    film_.clear();
    filmPos_ = 0;
}

void Audio::setVolumes(int sound, int music) {
    std::lock_guard g(lock_);
    soundVolume_ = sound;
    music_.setVolume(music);
}

void Audio::pause(bool on) {
    std::lock_guard g(lock_);
    paused_ = on;
}

void Audio::mix(Voice& v, std::vector<float>& to) {
    if (!v.hold || v.held) return;
    const Sample& s = *v.hold;
    const size_t c = (size_t)s.channels, count = s.px.size() / c;
    const double step = (double)s.rate / MIX_RATE;
    for (size_t i = 0; i < to.size(); i += 2, v.pos += step) {
        size_t k = (size_t)v.pos;
        if (k >= count) {
            if (!v.loop) {
                v = {};
                return;
            }
            v.pos -= (double)count;
            k = (size_t)v.pos;
        }
        float t = (float)(v.pos - (double)k);
        for (size_t side = 0; side < 2; side++) {
            float a = s.px[k * c + (side % c)], b = k + 1 < count ? s.px[(k + 1) * c + (side % c)] : a;
            to[i + side] += (a + (b - a) * t) * (side ? v.right : v.left);
        }
    }
}

void Audio::render(int16_t* out, int n) {
    std::lock_guard g(lock_);
    if (paused_) return;
    std::vector<float> mix((size_t)n * 2, 0.0f);
    for (Voice& v : voices_) Audio::mix(v, mix);
    for (Voice& v : places_) Audio::mix(v, mix);
    for (int i = 0; i < n && !film_.empty(); i++) {
        const Block& now = film_.front();
        size_t k = (size_t)filmPos_, count = now.px.size() / 2;
        float t = (float)(filmPos_ - (double)k);
        for (size_t side = 0; side < 2; side++) {
            float a = now.px[k * 2 + side], b = a;
            if (k + 1 < count) b = now.px[(k + 1) * 2 + side];
            else if (film_.size() > 1) b = film_[1].px[side];
            mix[(size_t)i * 2 + side] += a + (b - a) * t;
        }
        filmPos_ += now.step;
        while (!film_.empty() && filmPos_ >= (double)(film_.front().px.size() / 2)) {
            filmPos_ -= (double)(film_.front().px.size() / 2);
            film_.pop_front();
        }
        if (film_.empty()) filmPos_ = 0;
    }
    const float gain = (float)soundVolume_ / 100 * share_;
    for (size_t i = 0; i < mix.size(); i++) out[i] = (int16_t)std::clamp((int)(mix[i] * gain), -32768, 32767);
    music_.render(out, n);
}
