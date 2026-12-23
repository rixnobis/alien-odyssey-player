// The floor of a room and who stands on it. The map is a picture of the room from above, so a line on the floor is a
// line of pixels.
#include <algorithm>
#include <cstdlib>

#include "world.h"

namespace foot {

namespace {

constexpr Fix STEP_UP = fix(25);   // the highest one that somebody can walk up
constexpr Fix BOSS_LOW = fix(75);  // under this height the boss can be run into

// Calls `at(cx, cz)` along a line of cells until it says stop; whether it did. `last`: also for the end of the line.
template <class F>
bool alongCells(const RoomFiles& files, Fix x0, Fix z0, Fix x1, Fix z1, bool last, F at) {
    int cx, cz, toX, toZ;
    files.cell(x0, z0, cx, cz);
    files.cell(x1, z1, toX, toZ);
    const int dx = toX - cx, dz = toZ - cz, n = std::max(std::abs(dx), std::abs(dz));
    if (n == 0) return false;
    for (int i = 0; i < n + last; i++)
        if (at(cx + dx * i / n, cz + dz * i / n)) return true;
    return false;
}

}  // namespace

bool World::lowCeiling(Fix x, Fix z, unsigned flags) {
    const Colour::Kind k = floorAt(x, z).kind;
    return (k == Colour::LowCeiling || k == Colour::TerminalDoor) && !(flags & Actor::LOW);
}

bool World::wall(Fix x0, Fix z0, Fix x1, Fix z1, Fix y) {
    return alongCells(files, x0, z0, x1, z1, true, [&](int cx, int cz) {
        const Colour& c = room().colours[(size_t)files.colourOfCell(cx, cz)];
        return !c.walkable || foot::add(y, STEP_UP) < c.height;
    });
}

bool World::sees(Fix x0, Fix z0, Fix x1, Fix z1) {
    return !alongCells(files, x0, z0, x1, z1, false,
                       [&](int cx, int cz) { return !room().colours[(size_t)files.colourOfCell(cx, cz)].open; });
}

// Feels the way with ten points around the front of the body, and then for everybody else in the room.
bool World::blocked(const Actor* self, Fix fromX, Fix fromZ, Fix y, Fix x, Fix z, Fix radius, unsigned flags) {
    const Angle ahead = way(fromX, fromZ, x, z).yaw;
    for (int degrees = -90; degrees <= 90; degrees += 20) {
        const Angle a = (Angle)(ahead + degrees * 65536 / 360);
        const Fix dx = mul(radius, sine(a)), dz = -mul(radius, cosine(a));
        if (wall(foot::add(fromX, dx), foot::add(fromZ, dz), foot::add(x, dx), foot::add(z, dz), y)) return true;
        if (lowCeiling(foot::add(x, dx), foot::add(z, dz), flags)) return true;
    }
    for (const auto& a : actors_) {
        if (!a || a.get() == self || a->flags & Actor::DEAD || !a->radius) continue;
        if (a->type == Actor::BOSS && a->y >= BOSS_LOW) continue;
        if (way(x, z, a->x, a->z).distance < foot::add(radius, a->radius)) return true;
    }
    return false;
}

// Goes there, or along the wall, or stays.
Going World::slide(const Actor* self, Fix fromX, Fix fromZ, Fix y, Fix x, Fix z, Fix radius, unsigned flags) {
    if (!blocked(self, fromX, fromZ, y, x, z, radius, flags)) return {x, z, false};
    if (!blocked(self, fromX, fromZ, y, fromX, z, radius, flags)) return {fromX, z, false};
    if (!blocked(self, fromX, fromZ, y, x, fromZ, radius, flags)) return {x, fromZ, false};
    return {fromX, fromZ, true};
}

unsigned World::sideOf(Fix x, Fix z, Fix otherX, Fix otherZ, Angle yaw) {
    const Angle a = (Angle)(way(x, z, otherX, otherZ).yaw - yaw);
    if (a < TURN_EIGHTH || a >= 0xdff2) return Actor::HIT_FRONT;
    if (a < 0x5ffa) return Actor::HIT_RIGHT;
    if (a < 0x9ff6) return Actor::HIT_BACK;
    return Actor::HIT_LEFT;
}

void World::clearShots() {
    for (auto& a : actors_)
        if (a && (a->type == Actor::SHOT || a->type == Actor::SPIT || a->type == Actor::ROCKET ||
                  a->type == Actor::EFFECT || a->type == Actor::SHIELD_FLASH))
            a.reset();
}

}  // namespace foot
