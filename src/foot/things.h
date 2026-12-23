// The things that stand in the rooms: what others need to know of them.
#pragma once
#include "world.h"

namespace foot {

// Something that can be shot. A hit takes from `*life` and sets the flag HIT; the rest is done by the thing itself in
// its next turn. `life` is in the room's record, not in Actor::life.
class Thing : public Actor {
  public:
    struct Target {
        Vector at;           // where a shot is aimed, and the middle of what it hits
        Fix radius = 0;      // of what is hit, besides the shot's own
        Fix* life = nullptr;  // null: it is not a target now
        bool round = false;  // aimed at as a circle of the radius; if not, as a point, where the height counts as well
    };
    using Actor::Actor;
    virtual Target aimedAt() = 0;                  // by a shot that is just fired
    virtual Target hit() { return aimedAt(); }     // by one that flies
};

// The walls of glass under the water. Whoever shoots at them takes from the life of the window, sets HIT, and is told
// once that it is not a good idea. A side that is 0 has no glass.
class Pane : public Actor {
  public:
    Pane(World& w, Window& window) : Actor(w, WINDOW, 0), window(window) {}
    void run() override;
    Window& window;
};

// Something falls down from a part of somebody (`from`): in the air it goes away from x, z, or towards it when `from`
// is in a wall. The items are numbered by their bits in Player::items. It stays in the room as an object.
void dropPickup(World& w, int item, const Node& from, Fix x, Fix z);

// Two guns that turn; see guns.cpp.
void makeScanGun(World& w, ScanGun& gun);
void makeBeamGun(World& w, BeamGun& gun);

}  // namespace foot
