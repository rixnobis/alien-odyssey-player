// The two parts on foot: the comms bunker and the armoury.
#pragma once
#include <string>

#include "stage.h"

class OnFoot : public Stage {
  public:
    OnFoot(Host& host, const Settings& settings);
    // `script`: a level, or a saved game. Lost, or left from the menu, or won. Throws std::runtime_error when the text is
    // wrong or a file is missing.
    Outcome run(const Bytes& script);
    static std::string levelScript(bool armoury, bool hard);  // its name on the disc
};
