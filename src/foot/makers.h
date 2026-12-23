// What a room is made of becomes actors when the player comes in.
#pragma once
#include "world.h"

namespace foot {

void makeColour(World& w, int number);   // doors, lifts, conveyors and other floors that do something
void makeThing(World& w, Object& o);     // fans, guns, boxes, crystals, pick-ups, pods, terminals
void makeFighter(World& w, Object& o);   // everybody who walks
void makeRobot(World& w, Object& o);     // the two floating robots
void makeBoss(World& w);                 // of the last room
void makeCheats(World& w);               // listens to what is typed
void makeClock(World& w);                // counts the pictures

}  // namespace foot
