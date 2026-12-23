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
}  // namespace foot
