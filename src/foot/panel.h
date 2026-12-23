// What is drawn over the rooms: the player's life, the badge for the terminals, the countdown; and the menu.
#pragma once
#include "world.h"

namespace foot {

class Panel {
  public:
    explicit Panel(World& w) : world_(w) {}
    int life = 100;  // per cent
    void draw(Canvas& c);

  private:
    World& world_;
};

}  // namespace foot
