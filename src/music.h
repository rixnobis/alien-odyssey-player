// The game's music: XMIDI tunes, on the FM chip of a Sound Blaster with the game's own instruments, or on a SoundFont.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "data.h"

constexpr int MIX_RATE = 44100;

class MusicSynth {
  public:
    virtual ~MusicSynth() = default;
    virtual void reset() = 0;
    virtual void event(uint8_t status, uint8_t a, uint8_t b) = 0;
    virtual void render(int16_t* stereo, int n) = 0;  // adds n frames
};

// A SoundFont file (.sf2) with the General MIDI instruments. Null when it is not one.
std::unique_ptr<MusicSynth> makeFontSynth(const std::string& path);

class Music {
  public:
    void setSynth(std::unique_ptr<MusicSynth>& synth) { synth_.swap(synth); }
    void setVolume(int v) { volume_ = v; }  // 0-100
    void play(const Bytes& tune);
    void fade(int ms);
    void stop();
    void render(int16_t*, int) {}

  private:
    std::unique_ptr<MusicSynth> synth_;
    int volume_ = 100;
};
