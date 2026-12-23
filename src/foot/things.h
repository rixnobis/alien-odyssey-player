// The things that stand in the rooms: what others need to know of them.
#pragma once
#include "world.h"

namespace foot {

// Something falls down from a part of somebody (`from`): in the air it goes away from x, z, or towards it when `from` is
// in a wall. The items are numbered by their bits in Player::items. It stays in the room as an object.
void dropPickup(World& w, int item, const Node& from, Fix x, Fix z);

}  // namespace foot
