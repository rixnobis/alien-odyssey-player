// The game's own menu, and the credits. INTRO.EXE, which also keeps the words for both.
#pragma once
#include <array>
#include <functional>
#include <string>

#include "stage.h"

class Menu : public Stage {
  public:
    static constexpr const char* PROGRAM = "INTRO.EXE";
    Menu(Host& host, Settings& settings, std::function<void()> save);

    enum class Choice { NewGame, Load, Exit, Idle };  // Idle: nobody has touched anything for two minutes
    Choice run();

    std::string saveFolder;  // where the parts on foot keep their saved games
    std::string loadPath;    // after Choice::Load: the saved game

  private:
    Settings& edit_;
    std::function<void()> save_;
    Canvas back_, screen_;
    Palette colours_{};

    // A page as the program has it, but only with the rows that do something here.
    struct Page {
        uint32_t at;
        std::vector<int> rows;
        int selected = 0;
    };
    enum { Main, Leave, Configuration, Subtitle, Languages, Difficulty, Sounds, Load, PAGES };
    std::array<Page, PAGES> pages_;
    int page_ = Main;

    void loadBackground(const std::string& name);
    std::string words(uint32_t table) const;
    static constexpr int SAVED_GAMES = 8;
    std::array<std::string, SAVED_GAMES> slots_;  // what the rows of the saved games say
    std::string savedGame(int slot) const;
    void listSavedGames();
    std::string rowText(int row) const;
    int top(const Page& p) const;  // of the first row
    void draw(int leaving = -1, int level = 2);
    void select(int row);
    void open(int page, int row = KEEP);  // without a row it is the one that was selected there before
    static constexpr int KEEP = -1;
    bool choose(Choice& result);  // true to leave the menu
    void say(uint32_t table);
    void adjust(uint32_t title, int& value);
    void showScreen();
};

class Credits : public Stage {
  public:
    Credits(Host& host, const Settings& settings);
    void run();

  private:
    void drawPage(Canvas& c, int page, int picture);
};
