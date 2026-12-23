// What is drawn over the rooms: the player's life, the badge for the terminals, the countdown; and the menu.
#pragma once
#include <array>
#include <string>

#include "sprites.h"
#include "world.h"

namespace foot {

class Panel {
  public:
    explicit Panel(World& w);
    int life = 100;  // per cent
    void draw(Canvas& c);

    // The menu, while `World::paused`. The rooms stay as they are under it.
    void openMenu();
    bool menuOpen() const { return open_; }
    void menu(Canvas& c);  // one picture of it, and what is chosen; nothing while it is not open

    static constexpr int SAVED_GAMES = 8;
    static std::string fileName(int number);  // of a saved game: GAME00.SCT
    static std::string nameIn(const Bytes& text);  // that the player gave it

    Sprites sprites;  // also those of the audio key

  private:
    World& world_;
    Writer writer_;
    int heart_ = -6, blink_ = 0, colon_ = 0;  // what moves in the overlay

    enum Page { Main, Subtitles, Music, Effects, Leave };
    enum Slots { NoSlots, Save, Load };
    enum Step { Choosing, Typing, Asking };  // of saving and loading
    bool open_ = false;
    Page page_ = Main;
    int row_ = 0, subtitlesRow_ = 0, leaveRow_ = 1;
    int music_ = 0, effects_ = 0;  // volumes, 0 to 127
    uint8_t bright_ = 0, dark_ = 0;

    Slots slots_ = NoSlots;
    Step step_ = Choosing;
    int slot_ = 0, askRow_ = 0, cursor_ = 0;
    struct Slot {
        bool used = false;
        std::string name;
    };
    std::array<Slot, SAVED_GAMES> saved_;
    std::string typed_;

    int heldKey_ = 0;          // nothing happens before it was let go
    bool heldButton_ = false;  // the same for the mouse
    bool chosen_ = false;
    int move_ = 0;  // -1 up, 1 down

    void number(Canvas& c, int digit, int x, int y);
    void line(Canvas& c, uint32_t words, int y, bool bright);
    void title(Canvas& c, uint32_t words, int y) { line(c, words, y, true); }
    bool letGo();
    void lookAtInput(bool wrapped);
    void listMenu(Canvas& c);
    void volumeMenu(Canvas& c, uint32_t words, int& volume, int& per100);
    void choose();
    void leaveMenu();
    void keep(bool subtitles);
    void pickRow(int& row, int rows, bool around);
    void hover(int& row, int rows, int top, int high);

    void openSlots(Slots what);
    void closeSlots();
    void drawSlots(Canvas& c);
    void slotsMenu(Canvas& c);
    void chooseSlot();
    void type();
    std::string path(int number) const;
};

}  // namespace foot
