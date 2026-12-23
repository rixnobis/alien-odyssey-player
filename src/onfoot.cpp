#include "onfoot.h"

#include <fstream>
#include <memory>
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
    // Both are too large for the stack of a Windows program.
    const auto place = std::make_unique<foot::World>(*this);
    foot::World& world = *place;
    struct Shown {
        foot::World** at;
        ~Shown() {
            if (at) *at = nullptr;
        }
    } onlooker{shown};
    if (shown) *shown = &world;
    world.unhurt = unhurt;
    if (std::string wrong = world.level.read(script); !wrong.empty()) throw std::runtime_error(wrong);
    world.saveFolder = saveFolder;
    world.keepSettings = keepSettings;
    world.begin();
    for (;;) {
        while (world.picture()) {}
        if (world.loadThis.empty()) break;
        std::ifstream in(world.loadThis, std::ios::binary);
        const Bytes saved(std::istreambuf_iterator<char>(in), {});
        world.stopSounds();
        world.stopTune();
        world.level = *std::make_unique<foot::Level>();
        if (std::string wrong = world.level.read(saved); !wrong.empty()) throw std::runtime_error(wrong);
        world.player.result = 0;
        world.begin();
    }
    armoury = world.level.name == foot::Level::Armoury;
    if (world.left) return Outcome::Left;
    return world.player.result == 2 ? Outcome::Won : Outcome::Lost;
}
