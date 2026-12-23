#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "opl3.h"
#include "xmi.h"

// The FM drivers of AIL 3: ADLIB.MDI and SBLASTER.MDI drive an OPL2 with 9 voices, OPL3.MDI and SBPRO2.MDI an OPL3 with 18 voices in stereo.
class OplSynth : public MusicSynth {
  public:
    enum class Chip { Opl2, Opl3 };
    // Sbpro2 differs from Opl3 in one thing: left and right are exchanged, as the card's connector does it again.
    enum class Stereo { Opl3, Sbpro2 };

    explicit OplSynth(Chip chip, Stereo stereo = Stereo::Opl3);
    // The chip points into itself.
    OplSynth(const OplSynth&) = delete;
    OplSynth& operator=(const OplSynth&) = delete;

    void reset() override;
    void event(uint8_t status, uint8_t a, uint8_t b) override;
    void render(int16_t* stereo, int n) override;
    void setBank(const std::vector<uint8_t>& bank) override;
    void installTimbre(uint8_t bank, uint8_t patch) override;

    // Sees every register write (0x100 is the second half of an OPL3), for tests.
    std::function<void(uint16_t, uint8_t)> onWrite;

  private:
    static constexpr int none = -1;
    static constexpr int drums = 9;
    static constexpr int maxSlots = 20;
    static constexpr int maxVoices = 18;

    struct Operator {
        uint8_t flags = 0;     // register 20
        uint8_t level = 0;     // register 40
        uint8_t attack = 0;    // register 60
        uint8_t sustain = 0;   // register 80
        uint8_t waveform = 0;  // register e0
    };
    struct Pair {
        std::array<Operator, 2> operators;
        uint8_t feedback = 0;
        uint8_t connection = 0;
        uint8_t carriers = 0;  // the operators whose level follows the volume
    };
    struct Timbre {
        uint8_t transpose = 0;
        bool fourOperators = false;
        std::array<Pair, 2> pairs;
    };
    // A sounding note. There are more of them than voices.
    struct Slot {
        bool used = false;
        bool sustained = false;
        int voice = none;
        uint8_t channel = 0;
        uint8_t note = 0;
        uint8_t key = 0;
        int8_t transpose = 0;
        uint8_t velocity = 0;
        uint8_t update = 0;
        uint8_t keyOn = 0;
        uint8_t blockShadow = 0;
        Timbre timbre;
    };
    struct Channel {
        uint8_t bank = 0;
        uint8_t program = 255;
        uint8_t volume = 0;
        uint8_t expression = 0;
        uint8_t pan = 0;
        uint8_t modulation = 0;
        uint8_t sustain = 0;
        uint8_t protect = 0;
        uint8_t bendLow = 0;
        uint8_t bendHigh = 0;
        uint8_t bendRange = 0;
        uint8_t voices = 0;
        // The program as it was found installed when it was chosen, or installed later.
        const Timbre* timbre = nullptr;
    };

    void write(int reg, uint8_t value);
    void writeOperator(int voice, int index, uint8_t base, uint8_t value);
    void writeVoice(int voice, uint8_t base, uint8_t value);
    void noteOn(int channel, uint8_t note, uint8_t velocity);
    void noteOff(int channel, uint8_t note);
    void controller(int channel, uint8_t number, uint8_t value);
    void updateChannel(int channel, uint8_t what);
    void releaseSustained(int channel);
    void assignVoice(Slot& slot);
    void takeVoice(Slot& slot, int voice);
    void stealVoices();
    void releaseVoice(Slot& slot);
    void updateVoice(Slot& slot);
    void updatePair(Slot& slot, int voice, const Pair& pair, int volume, uint8_t& update);
    void updatePitch(Slot& slot);
    void setFourOperators(int voice, bool on);
    const Timbre* find(uint8_t bank, uint8_t patch) const;
    std::optional<Timbre> read(uint8_t bank, uint8_t patch) const;

    const bool opl3_;
    const bool swap_;
    const int slotCount_;
    const int voiceCount_;
    opl3_chip chip_;
    float level_[2] = {};  // the middle of each side
    std::vector<uint8_t> bank_;
    std::map<uint16_t, Timbre> timbres_;
    std::array<Slot, maxSlots> slots_;
    std::array<Channel, 16> channels_;
    std::array<int, maxVoices> owner_;
    std::array<uint16_t, 192> frequencies_;
    int lastVoice_ = none;
    int lastFourVoice_ = none;
    uint8_t fourOperators_ = 0;
};
