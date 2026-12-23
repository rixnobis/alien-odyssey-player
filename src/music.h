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

    // A tune in parts, which goes on from one to another only at places that the composer chose. It starts with `part`.
    void playParts(const Bytes& tune, int part);
    // The part to go on with: a number below 0 at the next place, one above 0 at the next good place, 0 for none.
    void want(int part) { wanted_ = part; }
    void endAfter(int partA, int partB);  // the tune ends at the next place in one of these
    int part() const { return part_; }
    int wanted() const { return wanted_; }
    bool ended() const { return ending_ == Ended; }
    bool fm() const { return fm_; }
    void setBank(const Bytes& bank);  // other instruments for the FM chip; ends the tune

    void fade(int ms);
    void stop();
    void render(int16_t* stereo, int n);

  private:
    std::unique_ptr<MusicSynth> synth_;
    std::unique_ptr<XmiSequencer> tune_;
    bool fm_ = true;
    int volume_ = 127;
    Bytes bank_;  // empty: the one the chip came with

    enum Ending { No, Soon, Ended } ending_ = No;
    int part_ = 0, wanted_ = 0, last_[2] = {};
    void atPlace(int value);
};
