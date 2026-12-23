// Shots, what they hit, and what else flies: spit and rockets.
#pragma once
#include "world.h"

namespace foot {

// One shot from a part of somebody, along `yaw` unless there is a target near that direction. How hard it hits depends
// on who shoots.
void shoot(World& w, Actor& shooter, const Node& muzzle, Angle yaw);
// The part a weapon's flash is drawn with gets the colour of the weapon.
void setWeapon(World& w, int number);

}  // namespace foot
