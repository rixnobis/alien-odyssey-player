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

// What a button does: the lists of the pages name a function of the original for each.
enum class TerminalAct : uint32_t {
    // To another page
    SURVEILLANCE = 0x43c2c, DATA_CONTROL = 0x45f8a, FAN_MAP = 0x43f30, SECURITY_MAP = 0x43f7e, GANTRY_MAP = 0x43fcc,
    GROUND_MAP = 0x4401a, MIDDLE_MAP = 0x440b6,
    // Everything else
    LEAVE = 0x43ac3, BACK_PAGE = 0x43aee, FILES = 0x43b79, FILE_BEFORE = 0x48755, FILE_AFTER = 0x487f0,
    MAP_LEFT = 0x485e5, MAP_RIGHT = 0x4862e, MAP_UP = 0x4869c, MAP_DOWN = 0x486e5, DENY = 0x4815d, NOTHING = 0x4898a,
    FAN_PAGE = 0x481c2, REACTOR_PAGE = 0x48305, GATE_PAGE = 0x43cb9, GATE = 0x43e53,
    ALARM_PAGE = 0x4443b, ALARM_REFUSES = 0x444cc, ALARM = 0x446e7,
    BRIDGE_PAGE = 0x447fe, BRIDGE = 0x449d4, REPAIR_PAGE = 0x44a6f, REPAIR = 0x44c20,
    EMERGENCY_PAGE = 0x44ccc, EMERGENCY = 0x44e94,
    ENTRANCE_PAGE = 0x44fce, ENTRANCE = 0x4502d, BAY_PAGE = 0x450a7, BAY = 0x45106, PLANT_PAGE = 0x45180, PLANT = 0x45214,
    COVER_PAGE = 0x45313, COVER = 0x454f0, BEAM_PAGE = 0x455e9, BEAM = 0x4570b, SLAVE_PAGE = 0x4601a, SLAVE = 0x46194,
    WEAPON_1 = 0x459c7, WEAPON_2 = 0x45a88, WEAPON_3 = 0x45b49, WEAPON_4 = 0x45c0a, UPGRADE = 0x45edf,
    SWING_PAGE = 0x46278, SWING = 0x463cb, FURNACE_PAGE = 0x464b0, SLUG = 0x46761,
    SYSTEM_PAGE = 0x467a2, PIPES_PAGE = 0x46a60, FUEL_PAGE = 0x46d13, ELEMENT = 0x47348, MIX = 0x47429,
    CELLS_PAGE = 0x47658, CODE = 0x479a9, TRY_CODE = 0x47ae4, LIFT_PAGE = 0x47c91, LIFT = 0x47e9e,
    CAGE_PAGE = 0x47f18, CAGE = 0x48102
};

class Terminals {
  public:
    explicit Terminals(World& w);
    // The one of the room the player is in. Comes back when he leaves it.
    void run();

    // For a robot, which has no eyes: how many buttons were pressed so far, whether the page has one that does this, and
    // whether the pointer is on it. `x`, `y`: where the pointer has to go for it. `value`: of a digit or an element.
    int presses() const { return presses_; }
    bool find(TerminalAct act, int value, int& x, int& y, bool& there);

  private:
    int presses_ = 0;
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
    Canvas back_, screen_;
    Palette colours_{};
    std::array<uint8_t, 768> colours8_{};  // the same with 8 bits, for the words of what is said
    World::Sound sound_;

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
    std::array<int, 3> code_{};  // of a cell; it stays as it was left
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
    void draw();
    void findButton();
    void swap(double until);
    void loopFilm();
    bool filmPicture();
    void openFilm();
    void mixtureOver();
    void drawMessage();
    bool lookAtInput();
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
    void write(uint32_t text, int x, int y, Put put) { writer_.write(screen_, program_.text(text), x, y, put); }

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
