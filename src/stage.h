// What the sections of the game have in common: text in six languages, videos, fades, the question before leaving.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "film.h"
#include "host.h"
#include "program.h"

enum Language { English, Dutch, German, French, Spanish, Italian, LANGUAGES };

struct Settings {
    int language = English;
    bool subtitles = true;
    int sound = 100, music = 100;  // volumes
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
    void needText(uint32_t table, int first, int count);  // the same, from the program, for `count` lines from `first` on
    void needShade(const std::string& name);
    void needFont(Font& f, const std::string& name, int lineHeight);
    Sound needSound(const std::string& name);
    Bytes needFile(const std::string& name);
    void needFilm(Film& film, const std::string& name, bool swapHalves = false);

    Program program;
    Shade shade;
    Font font, small;  // small: for subtitles
    // The text files have every line six times, once in each language.
    const std::string& line(int n) const;

    Canvas picture;                      // what is put on the screen
    void put(const Canvas& c);           // in the middle of the screen
    void clearScreen();
    void fadeTo(const Palette& to);      // takes eight ticks, or no time when nothing changes
    static Palette black() { return {}; }

    enum class End { Finished, Skipped, Left };
    enum class Colours {
        Apply,
        FadeIn,  // from what is on the screen to the film's
        Keep     // what is on the screen stays, also after a skip
    };
    struct Show {
        Colours colours = Colours::Apply;
        bool swapHalves = false;   // see Film
        bool shadedQuestion = true;  // the question before leaving can use the section's shades
        bool ask = true;           // before leaving; otherwise Esc only skips
        uint32_t subtitles = 0;    // where the program has them, for the first film
        std::function<void(Canvas&, const Film&)> over = {};  // draws something more
    };
    // Plays videos in a row, from a list such as FOREST/DATA/INTRO.SCR. A click or Enter skips the rest, and the picture
    // fades while the video goes on. When the player leaves it stands still on the screen.
    End playFilms(const std::string& list, Show how);
    End playFilm(const std::string& name, Show how);

    // Asks whether to leave, over the picture. `shaded`: the picture has the section's own palette.
    bool askToLeave(bool shaded);

    void playTune(const Bytes& tune);
    void fadeTune();
    void stopTune();

    void quietSounds();

    // A subtitle: lines in the middle of a black strip. `bottom` is under the last line.
    void drawStrip(Canvas& c, const std::string& text, int bottom, uint8_t white) const;

  private:
    std::vector<std::string> lines_;
    struct Subtitles {
        uint32_t table = 0;  // 0: none
        int left = 0;        // pictures the present one stays
        std::string text;
        uint8_t white = 0;
    };
    void drawSubtitle(Subtitles& s, Canvas& c, int number, uint8_t white);
};
