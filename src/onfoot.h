// The two parts on foot: the comms bunker and the armoury.
#pragma once
#include <string>

#include "stage.h"

namespace foot {
class World;
}

class OnFoot : public Stage {
  public:
    OnFoot(Host& host, const Settings& settings);
    std::string saveFolder;  // where saved games are; without one there are none
    std::function<void(bool subtitles)> keepSettings;  // that were changed in the menu; the volumes are those of the host
    // `script`: a level, or a saved game. Lost, or left from the menu, or won. Throws std::runtime_error when the text is
    // wrong or a file is missing.
    Outcome run(const Bytes& script);
    foot::World** shown = nullptr;  // for who looks on: is set while it runs
    bool unhurt = false;            // the player's life stays full
    bool armoury = false;  // after run(): which of the two it was in the end, because a saved game can be of the other one
    static std::string levelScript(bool armoury, bool hard);  // its name on the disc
};
