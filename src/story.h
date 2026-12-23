// The parts of the game in which one only watches: the logos and the opening film, and the two villages.
#pragma once
#include "stage.h"

class Opening : public Stage {
  public:
    static constexpr const char* PROGRAM = "INTRO.EXE";
    Opening(Host& host, const Settings& settings);
    bool run();  // false when the player skipped the rest of it
};

class Village : public Stage {
  public:
    Village(Host& host, const Settings& settings, int which);  // 1 or 2
    static std::string programOf(int which) { return "VILLAGE" + std::to_string(which) + ".EXE"; }
    Outcome run();

  private:
    int which_;
};
