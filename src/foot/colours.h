// The actors behind the kinds of floor: doors, lifts, beams, conveyors and what else happens to somebody who stands on
// a colour. What they are is in the Colour records, those of both rooms for a way from one room to another.
#pragma once
#include "world.h"

namespace foot {

class ColourActor : public Actor {
  public:
    ColourActor(World& w, Type type, int number);
    const int number;
    Colour& colour;

  protected:
    void showPart(int slot, int frame);  // of the room's moving parts
    void goThrough(const Colour& to);    // the player, to the other side of a way
};

// A wall of light. What hits it takes from its colour's life and sets the flag HIT; without life it is plain floor.
// The player in it is Colour::standing.
class Beam : public ColourActor {
  public:
    Beam(World& w, int number) : ColourActor(w, BEAM, number) {}
    void run() override;
};

}  // namespace foot
