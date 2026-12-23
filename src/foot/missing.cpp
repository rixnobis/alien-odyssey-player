// Pieces that are not written yet do nothing. Each goes away with the file that has the real one.
#include "audiokey.h"
#include "makers.h"
#include "panel.h"
#include "things.h"
#include "weapons.h"

namespace foot {

// colours.cpp
void makeColour(World&, int) {}
// things.cpp
void dropPickup(World&, int, const Node&, Fix, Fix) {}
void makeThing(World&, Object&) {}
int World::regulatorsDone() const { return 0; }
// robots.cpp, boss.cpp
void makeRobot(World&, Object&) {}
void makeBoss(World&) {}
// weapons.cpp, effects.cpp
void shoot(World&, Actor&, const Node&, Angle) {}
void spit(World&, Actor&, const Node&, Angle, Fix, Fix) {}
void launchRocket(World&, Actor&, const Node&, Angle, Fix) {}
void setWeapon(World&, int) {}
Node* World::effect(Models, int) { return nullptr; }
// cheats.cpp
void makeCheats(World&) {}
void makeClock(World&) {}
// panel.cpp, audiokey.cpp
void Panel::draw(Canvas&) {}
void AudioKey::hum() {}
void AudioKey::open() {}
void AudioKey::draw(Canvas&) {}
// sound.cpp
void World::sound(int, const Node*, int, Sound*, bool) {}
void World::stopSound(Sound&) {}
void World::sayOnce(int flag, int) { setSaid(flag, true); }
void World::sayGotcha() {}
void World::playTune(int) {}
void World::stopTune() {}
void World::changeTune() {}
void World::branchTune(int) {}
void World::stopSounds() {}
void World::stopRoomSounds() {}
void World::fullVolume() {}
void World::startBackground() {}
void World::setBackground(int, int) {}
void World::drawSubtitle(Canvas&) {}
void World::giveHints() {}
// films.cpp
void World::playFilms(const std::string&, Then then, int) {
    if (then) then();
    paused = false;
}
void World::fadeIn(Then then, bool) {
    for (size_t i = 0; i < 768; i++) host.scr.dac[i] = (i < 384 ? models.palette()[i] : files.palette[i]) >> 2;
    if (then) then();
}
void World::fadeOut(Then then, bool) {
    if (then) then();
}
void World::drawFilm(Canvas&) {}

}  // namespace foot
