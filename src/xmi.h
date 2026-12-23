#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

// What plays the MIDI events of a tune. A driver file of the game (*.MDI) is the original of this interface.
struct MusicSynth {
    virtual ~MusicSynth() = default;
    // The state after the driver's initialisation: chip registers, voices and channels cleared, no instrument installed.
    virtual void reset() = 0;
    // One channel message, status with the channel in its low half.
    virtual void event(uint8_t status, uint8_t a, uint8_t b) = 0;
    // Adds n stereo frames at 44100 Hz to the buffer.
    virtual void render(int16_t* stereo, int n) = 0;
    // The global timbre library: the whole file SAMPLE.AD or SAMPLE.OPL.
    virtual void setBank(const std::vector<uint8_t>&) {}
    // Takes one timbre from the library into the driver. A note whose timbre is not installed is silent.
    virtual void installTimbre(uint8_t, uint8_t) {}
};

// Resets the synth and sends it what AIL sends when it opens a driver (FOREST 34ba0). Channel state then lives in the synth and passes from tune
// to tune, as in the game.
void openSynth(MusicSynth& synth);

class XmiSequencer {
  public:
    static constexpr int serviceRate = 120;

    enum class Status { Stopped, Playing, Done };

    explicit XmiSequencer(MusicSynth& synth);

    // Takes sequence `index` of the file and installs its timbres. False when the file has no such sequence. The game plays sequence 1 on a
    // Sound Blaster, sequence 0 on a General MIDI synth.
    bool load(const std::vector<uint8_t>& file, int index);
    static int sequenceCount(std::span<const uint8_t> file);

    void start();
    // Pause: notes off, position and controllers are kept for resume.
    void stop();
    void resume();
    void end();

    // 0-127, reached over `milliseconds`. The game starts tunes at 127 and fades with volume 0 over 533 ms.
    void setVolume(int volume, int milliseconds = 0);
    int volume() const { return volume_; }
    // The MusicVolume of game.cfg, 0-127.
    void setMasterVolume(int volume);
    // Percent; 200 is twice as fast. The game leaves it at 100.
    void setTempo(int percent) { tempo_ = percent; }
    // How often the whole sequence plays, 0 = for ever. The game leaves it at 1.
    void setLoopCount(int count) { loopCount_ = count; }
    // Goes on at the marker `index` of the RBRN chunk. May be called from onTrigger.
    bool branch(int index);

    Status status() const { return status_; }
    bool done() const { return status_ == Status::Done; }

    // Controller 119 (channel, value). 3DGAME changes its music at these: see the music section.
    std::function<void(int, int)> onTrigger;

    // One service of AIL's timer, 120 times per second.
    void tick();
    // Runs the ticks in time with the synth and adds n frames to the buffer.
    void render(int16_t* stereo, int n);

  private:
    struct Note {
        int channel = -1;
        uint8_t key = 0;
        int left = 0;
    };
    struct Loop {
        int count = -1;
        size_t position = 0;
    };

    void initState();
    void send(uint8_t status, uint8_t a, uint8_t b);
    void controller(int channel, uint8_t number, uint8_t value);
    void remember(int channel, uint8_t type, uint8_t a, uint8_t b);
    void sendVolumes();
    void releaseNotes();
    void releaseNotesOf(int channel);
    void releaseNotesOn(int physical);
    void resend(int channel);
    void mapChannel(int channel, int physical);
    void interval(bool& looped);
    int lockChannel();
    void unlockChannel(int physical);
    uint8_t byteAt(size_t position) const { return position < events_.size() ? events_[position] : 0; }
    uint32_t variableLength(size_t& position) const;

    // The controllers AIL keeps to send them again after a pause, in the order it sends them. Volumes are kept as written in the file.
    static constexpr std::array<uint8_t, 12> keptControllers{107, 111, 112, 1, 7, 10, 11, 64, 91, 93, 6, 114};
    struct Channel {
        std::array<int, 128> controllers;
        int program;
        int bendLow;
        int bendHigh;
        int physical;
    };
    enum class Lock { Free, Locked, Protected };
    struct Physical {
        Lock lock = Lock::Free;
        Lock before = Lock::Free;
        bool ours = false;  // whether the locked channel plays for the tune
        bool used = false;  // whether a tune sent to the channel, and the same from before the lock
        bool usedBefore = false;
        int notes = 0;
    };

    MusicSynth& synth_;
    std::vector<uint8_t> events_;
    std::vector<std::pair<uint16_t, uint32_t>> branches_;
    Status status_ = Status::Stopped;
    size_t position_ = 0;
    int interval_ = 0;
    int loopCount_ = 1;
    int loopsLeft_ = 1;
    int serviceCount_ = 0;
    int volume_ = 127;
    int volumeTarget_ = 127;
    int volumeTime_ = 0;
    int volumePeriod_ = 0;
    int masterVolume_ = 127;
    int tempo_ = 100;
    int tempoTime_ = 0;
    std::array<Channel, 16> channels_;
    std::array<Physical, 16> physical_;
    std::array<Note, 32> notes_;
    std::array<Loop, 4> loops_;
    int frames_ = 0;
};
