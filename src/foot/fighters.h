// Everybody who walks in the rooms and is not the player: what others need of them.
#pragma once
#include "world.h"

namespace foot {

class Fighter3D : public Actor {
  public:
    Fighter3D(World& w, Type type, Fighter& r) : Actor(w, type, PUSHED | KNOWN), record(r) {}

    // Lies there, whatever the flags say.
    virtual bool gone() const = 0;

    Fighter& record;  // in the room; its x and z are where he wanted to go in his last turn, even through a wall
    Fix shield = 0;   // of a CENTURIAN and a DAK_MASTER: it has to be broken before a shot is a HIT
};

}  // namespace foot
