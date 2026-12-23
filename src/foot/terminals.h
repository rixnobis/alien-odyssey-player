// The computer terminals: a screen of its own with pages, maps and films, and what the player can do there. What is on a
// page is a list in the program, which also says for each button what to do with it.
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>

#include "../film.h"
#include "controls.h"
#include "sprites.h"
#include "world.h"

namespace foot {

class Terminals {
  public:
    explicit Terminals(World& w);
    // The one of the room the player is in. Comes back when he leaves it.
    void run();

  private:
    enum Flag { BUTTON = 1, ON_MAP = 2, SHOWN = 4 };
    struct Button {
        int flags, sprite, x, y;
        int room;    // where it is on a map
        int value;
        uint32_t draw, look, act;  // see the lists in the .cpp files
    };
    struct Page {
        std::vector<Button> buttons;
        int under = -1;  // the button the pointer is on
    };
    enum Place { InTheMiddle, OnTop };  // of a message

    World& world_;
    Host& host_;
    const Program& program_;
    Controls controls_;
    Sprites sprites_;
    Writer writer_;
    // Pages stay as they were left: where the map is, which lamps are lit.
    std::map<uint32_t, Page> pages_;
    uint32_t page_ = 0;
    std::vector<uint32_t> before_;  // the pages that lead here
    Canvas back_, screens_[2];  // the picture to come and the one that is shown take turns
    int next_ = 0;
    Palette colours_{};
    World::Sound sound_;

    // Where the pointer is. It is the same one for all terminals.
    int x_ = 160, y_ = 100;
    bool onButton_ = false;
    int clearance_ = 0;
    bool leaving_ = false;
    int cage_ = 0;         // pictures until the screen goes after the cage was opened
    uint32_t lastPage_ = 0;  // the button that was pressed last
    int lastButton_ = -1;
    bool still_ = false;   // it was pressed in the picture before, too
    bool quiet_ = false;   // the button makes no noise of its own this time
    bool findRoom_ = false;  // the map has to show where the player is

    int message_ = 0;  // pictures it stays
    Place messageAt_ = InTheMiddle;
    std::string messageText_;

    // A film in the window
    Film film_;
    double filmStart_ = 0;
    std::string filmName_;
    bool filmOn_ = false;     // one is shown over and over
    bool filmNext_ = false;   // there will be one after the button that is being pressed
    bool filmWaits_ = false;  // until the message is gone
    bool filmGoesOn_ = false;  // the button does not end it
    int fileFilm_ = 0;  // of the films about persons and techniques

    int word_ = 0;  // a state in words, as a number in the list of them
    // Lamps and what else moves
    int blink_ = 5, here_ = 8, camera_ = 6, pipes_ = 15;
    std::array<int, 3> furnace_ = {63, 0, 0};
    int regulators_ = 0;  // a bit for each that was destroyed
    int upgrade_ = 1, upgradeShown_ = 0, upgradeSaid_ = 0;  // of the weapon
    std::array<int, 3> code_ = {0, 0, 2};  // of a cell
    // The two of six elements that are mixed
    enum Mix { NotMixed = 0, Mixed = 1, Spoilt = -1 };
    int elements_ = 0, mixTime_ = 0;
    std::array<int, 2> chosen_{};
    int oldest_ = 0;
    Mix mix_ = NotMixed;
    bool tableLit_ = false, elementsSaid_ = false;

    // terminals.cpp
    Page& page() { return pages_.at(page_); }
    Button& button(size_t n) { return page().buttons.at(n); }
    Page& load(uint32_t at);
    uint32_t openFiles();
    Canvas& canvas() { return screens_[next_]; }
    void draw();
    void findButton();
    void swap(double until);
    void loopFilm();
    bool filmPicture();
    void openFilm();
    void mixtureOver();
    void drawMessage();
    void lookAtInput();
    bool press();
    void showHere();
    void fade(const Palette& to);
    void waitForUse();

    // terminalparts.cpp
    void look(Button& b, bool under);
    void drawButton(Button& b);
    void drawOnMap(int sprite, int x, int y);
    void gauge(const Button& b, int textX, Put put);
    void drawUpgrade(const Button& b);
    void drawFurnace(const Button& b, size_t phase);
    void drawElement(Button& b);
    void drawMix(Button& b);
    void write(uint32_t text, int x, int y, Put put) { writer_.write(canvas(), program_.text(text), x, y, put); }

    // terminalacts.cpp
    bool act(Button& b);  // false when it may go on without letting go
    void go(uint32_t page);
    void goBack();
    void say(uint32_t text, Place place, int pictures = 15);
    void refuse(uint32_t text);
    void deny();
    bool allowed(int clearance);
    void show(uint32_t film);  // once, before anything else goes on
    void loop(uint32_t film);  // in the window of the page
    void light(size_t button, bool on);
    bool here(const Button& b) const { return b.room == world_.roomNumber; }
    void weapons(uint32_t page, int clearance);
    void takeUpgrade(const Button& b);
    void files(int step);
    void switchVent(Button& b);
    void switchBeam();
    void switchCover();
    void chooseElement(const Button& b);
    void mix();
    void changeCode(int digit);
    void tryCode();
};

void runTerminal(World& w);

}  // namespace foot
