// What the sections of the game have in common: text in six languages, videos, fades, the question before leaving.
#pragma once
#include <string>
#include <vector>

#include "film.h"
#include "host.h"
#include "program.h"

enum Language { English, Dutch, German, French, Spanish, Italian, LANGUAGES };

struct Settings {
    int language = English;
    bool hard = false;  // the scripts called NORM...; otherwise the ones called EASY...
};

enum class Outcome { Won, Lost, Left };

class Stage {
  public:
    static constexpr int W = 320, H = 150;  // the picture of a section, with black above and below it
    static constexpr double TICK = 1000.0 / 15;

    Stage(Host& host, const Settings& settings);

    Host& host;
    const Settings& settings;
    const GameData& data;

    // These throw std::runtime_error with the name of a file that is missing.
    void needProgram(const std::string& name);
    void needText(const std::string& name);
    void needShade(const std::string& name);
    void needFont(const std::string& name);
    Sound needSound(const std::string& name);
    Bytes needFile(const std::string& name);
    void needFilm(Film& film, const std::string& name, uint8_t base = 0);

    Program program;
    Shade shade;
    Font font;
    // The text files have every line six times, once in each language.
    const std::string& line(int n) const;

    Canvas picture;                      // what is put on the screen
    void put(const Canvas& c);           // in the middle of the screen
    void clearScreen();
    void fadeTo(const Palette& to);      // takes eight ticks
    static Palette black() { return {}; }

    enum class End { Finished, Skipped, Left };
    enum class Colours {
        Apply,
        FadeIn,  // from what is on the screen to the first film's
        Keep     // what is on the screen stays, also after a skip
    };
    // Plays videos in a row, from a list such as FOREST/DATA/INTRO.SCR. A click or Enter skips the rest.
    End playFilms(const std::string& list, Colours colours, uint8_t swapHalves = 0);
    End playFilm(const std::string& name, Colours colours = Colours::Apply, uint8_t base = 0);

    // Asks whether to leave, over the picture. `shaded`: the picture has the section's own palette.
    bool askToLeave(bool shaded);

    void playTune(const Bytes& tune);
    void fadeTune();
    void stopTune();

    void quietSounds();

  private:
    std::vector<std::string> lines_;
};
