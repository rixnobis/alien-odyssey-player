// Shots, what they hit, and what else flies: spit and rockets.
#pragma once
#include "world.h"

namespace foot {

// One shot from a part of somebody, along `yaw` unless there is a target near that direction. How hard it hits depends
// on who shoots.
void shoot(World& w, Actor& shooter, const Node& muzzle, Angle yaw);
// A lizard spits from its head: `speed` along the floor, `rise` upwards, which gets less.
void spit(World& w, Actor& shooter, const Node& from, Angle yaw, Fix speed, Fix rise);
// A rocket that goes after the player: it falls from a part of somebody, which is `height` above the floor, until its
// motor starts.
void launchRocket(World& w, Actor& shooter, const Node& from, Angle yaw, Fix height);
// The part a weapon's flash is drawn with gets the colour of the weapon.
void setWeapon(World& w, int number);

}  // namespace foot
