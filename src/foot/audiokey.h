// The audio key: locked doors hum a tune, and the player has to play it back.
#pragma once
#include "world.h"

namespace foot {

class AudioKey {
  public:
    explicit AudioKey(World& w) : world_(w) {}
    bool on = false;    // it is on the screen; the player stands still
    bool held = false;  // the key that opened it was not let go yet
    Actor* touched = nullptr;    // the locked door the player stands at
    Colour* touchedColour = nullptr;

    void hum();   // a door with a code plays it when the player comes to it
    void open();
    void draw(Canvas& c);  // and what happens on it

  private:
    World& world_;
};

}  // namespace foot
