// Shots, what they hit, and what else flies: spit and rockets.
#pragma once
#include "world.h"

namespace foot {

// One shot from a part of somebody, along `yaw` unless there is a target near that direction. How hard it hits depends
// on who shoots.
void shoot(World& w, Actor& shooter, const Node& muzzle, Angle yaw);
struct Power {
    Fix damage;
    int colour;  // of its light
    int help;    // how far beside the direction a target may be, an angle
};
void shoot(World& w, Actor& shooter, const Node& muzzle, Angle yaw, const Power& power);

// Out of a mouth, forwards with `speed` and upwards with `rise` for each picture.
void spit(World& w, Actor& from, const Node& mouth, Angle yaw, Fix speed, Fix rise);
// Starts at the place of a part, but `height` above the floor; its motor comes on after half a second.
void launchRocket(World& w, Actor& from, const Node& part, Angle yaw, Fix height);

// What lights up when a shot meets the shield of a fighter.
void flashShield(World& w, Fix x, Fix z, Fix y, Angle yaw);

// The part a weapon's flash is drawn with gets the colour of the weapon.
void setWeapon(World& w, int number);

}  // namespace foot
