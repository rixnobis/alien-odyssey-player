// Everybody who walks in the rooms and is not the player: what others need of them.
#pragma once
#include "world.h"

namespace foot {

// What a shot has to break before it hurts a CENTURIAN or a DAK_MASTER; null for everybody else. While it is above 0
// only this goes down, there is no HIT, and the flash of the shield is seen.
Fix* shieldOf(Actor& a);

// The shield of a centurian lights up: it hangs over a place on the floor, turned as he is.
void shieldFlash(World& w, Fix x, Fix z, Angle yaw);

}  // namespace foot
