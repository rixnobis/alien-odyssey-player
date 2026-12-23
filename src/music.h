// The game's music: XMIDI tunes, on the FM chip of a Sound Blaster with the game's own instruments, or on a SoundFont.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "data.h"
#include "xmi.h"

constexpr int MIX_RATE = 44100;

std::unique_ptr<MusicSynth> makeFmSynth(const GameData& d);  // null when the instruments are missing
// A SoundFont file (.sf2) with the General MIDI instruments. Null when it is not one.
std::unique_ptr<MusicSynth> makeFontSynth(const std::string& path);

class Music {
  public:
    // Every tune is there twice: arranged for General MIDI, and for the Sound Blaster.
    void setSynth(std::unique_ptr<MusicSynth> synth, bool fm);
    void setVolume(int v);  // 0-100
    void play(const Bytes& tune);
    void fade(int ms);
    void stop();
    void render(int16_t* stereo, int n);

  private:
    std::unique_ptr<MusicSynth> synth_;
    std::unique_ptr<XmiSequencer> tune_;
    bool fm_ = true;
    int volume_ = 127;
};
