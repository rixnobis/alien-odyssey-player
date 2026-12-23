#include "story.h"

Opening::Opening(Host& host, const Settings& settings) : Stage(host, settings) {
    needProgram(PROGRAM);
    needFont(small, "GLOBAL/FONT.BIN", 13);
}

// Between the last logo and the film the original has a title of its 3D library, which is not here yet.
bool Opening::run() {
    constexpr uint32_t SUBTITLES = 0x8bb84;
    struct {
        const char* list;
        Show how;
    } const films[] = {{"ALOGO", {.ask = false}},
                       {"PHILLOGO", {.ask = false}},
                       {"ARGOLOGO", {.ask = false}},
                       {"FULLINT", {.swapHalves = true, .ask = false, .subtitles = SUBTITLES}}};
    for (const auto& f : films) {
        End e = playFilms(std::string("INTRO/DATA/") + f.list + ".SCR", f.how);
        host.scr.dac = black();
        clearScreen();
        if (e != End::Finished) return false;
    }
    return true;
}

Village::Village(Host& host, const Settings& settings, int which) : Stage(host, settings), which_(which) {
    needProgram(programOf(which));
    needText(which == 1 ? 0x560b4 : 0x560b0, 2, 4);
    needShade("VILLAGE" + std::to_string(which) + "/DATA/TRANSPAR.BIN");
    needFont(font, "GLOBAL/FONT2.BIN", 22);
    needFont(small, "GLOBAL/FONT.BIN", 13);
}

Outcome Village::run() {
    const std::string folder = "VILLAGE" + std::to_string(which_) + "/DATA/";
    // The second village has a list of opening films too, but its program never plays it.
    if (which_ == 1 && playFilms(folder + "INTRO.SCR", {.shadedQuestion = false}) == End::Left) return Outcome::Left;
    host.scr.dac = black();
    clearScreen();
    End e = playFilms(folder + "SEQ.SCR", {.colours = Colours::FadeIn, .subtitles = which_ == 1 ? 0x5651cu : 0x564a0u});
    fadeTo(black());
    clearScreen();
    return e == End::Left ? Outcome::Left : Outcome::Won;
}
