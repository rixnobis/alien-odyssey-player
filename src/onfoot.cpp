#include "onfoot.h"

#include <stdexcept>

#include "foot/world.h"

OnFoot::OnFoot(Host& h, const Settings& s) : Stage(h, s) {
    needProgram("3DGAME.EXE");
    picture.resize(Screen::W, Screen::H);
}

std::string OnFoot::levelScript(bool armoury, bool hard) {
    return std::string("SCRIPTS/") + (armoury ? hard ? "ARMOURY" : "ARMEASY" : hard ? "COMMBUNK" : "COMMEASY") + ".SCT";
}

Outcome OnFoot::run(const Bytes& script) {
    foot::World world(*this);
    if (std::string wrong = world.level.read(script); !wrong.empty()) throw std::runtime_error(wrong);
    world.begin();
    while (world.picture()) {}
    return world.player.result == 2 ? Outcome::Won : Outcome::Lost;
}
