// What World keeps for sound.cpp and films.cpp.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "../audio.h"
#include "../picture.h"

namespace foot {

struct Hearing {
    int volume = 100, side = 64;  // both 0 to 127; side 0 is left
};

// The colour that is nearest to white among 128, which have three bytes each.
uint8_t whiteOf(const uint8_t* colours);

struct Heard {
    // The voices of the original: seven that take what comes, and the last for the sound of the room.
    static constexpr int VOICES = 7, ROOM = 7, BANKS = 11;
    struct Voice {
        int id = 0;
        bool loop = false;
        bool stays = false;  // goes on in the next room: it is something that is said
    };
    std::array<Voice, VOICES + 1> voices;
    int count = 0;

    struct Bank {
        Bytes file;
        std::vector<::Sound> samples;  // unpacked when they are first played
    };
    std::array<Bank, BANKS> banks;

    // The line that is spoken, or that a film has.
    int left = 0;  // pictures it stays
    std::string text;
    uint8_t white = 0;

    int tune = -1;
    int part = 0;  // that it starts with
    Bytes tuneFile;
    int escape = 0;
};

struct FilmShow {
    bool on = false;      // one is open
    bool shown = false;   // the last thing that was drawn was one
    bool tune = false;    // it has music of its own, which is on or about to be
    int number = 0;       // of the picture that is on, from 1
    int subtitles = 0;    // which list of the program, 0 for none, -1 for a film with music but no words
    int how = 0;
    bool swapHalves = false;
    uint8_t half = 0;     // of the palette that is in use
    Palette colours{};    // 8 bits
    Canvas picture;       // without the subtitle
    int w = 0, h = 0;     // of the film, which is in the middle of the picture
};

}  // namespace foot
