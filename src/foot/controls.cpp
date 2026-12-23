#include "controls.h"

namespace foot {

namespace {

constexpr int CLOSED = 0, OPEN = 1, NO_LEAF = 4, LOCKED = 5;  // states of a door
constexpr int CELLS[4] = {10, 4, 8, 6};  // the colours of their doors
constexpr uint32_t REGULATOR_ROOMS = 0xbbdc8;

void flip(int& state) { state = state != 1; }

// The first object of a room, if it still is what it should be.
template <class T>
T& first(Room& r) {
    static T none{};
    T* const p = std::get_if<T>(&r.objects[0].is);
    return p ? *p : none = T{};
}

void setDoor(Colour& c, bool locked) {
    c.state = locked ? LOCKED : NO_LEAF;
    c.walkable = c.open = !locked;
}

}  // namespace

bool Controls::fanRuns() { return room(4).objects[0].kind == Object::FAN; }
int Controls::reactor() { return first<DestructBox>(room(10)).state; }
bool Controls::ventClosed() { return room(10).colours[4].state == CLOSED; }
void Controls::switchVent() { flip(room(10).colours[4].state); }

Controls::Alarm Controls::alarm() {
    if (room(17).variant != 1) return AlarmOff;
    return first<DestructBox>(room(17)).state == 2 ? AlarmBroken : AlarmOn;
}
void Controls::switchAlarm() { switchVariant(17); }

bool Controls::bridgeOut() { return room(21).colours[8].state == OPEN; }
void Controls::switchBridge() { flip(room(21).colours[8].state); }
bool Controls::maintained() { return room(21).variant == 1; }
void Controls::maintain() { room(21).variant = 1; }

bool Controls::emergencyLocked() { return room(30).colours[6].state == LOCKED; }
void Controls::switchEmergency() {
    const bool lock = !emergencyLocked();
    setDoor(room(30).colours[6], lock);
    setDoor(room(33).colours[4], lock);
}

bool Controls::plantPowered() { return room(40).variant != 0; }
void Controls::switchPlant() { switchVariant(40); }

bool Controls::slaveChannel() {
    const TerminalSpot* const t = std::get_if<TerminalSpot>(&room(41).objects[3].is);
    return t && t->enabled == 1;
}
void Controls::switchSlave() {
    if (TerminalSpot* const t = std::get_if<TerminalSpot>(&room(41).objects[3].is)) flip(t->enabled);
}

Crystal& Controls::crystal() { return first<Crystal>(room(43)); }
bool Controls::beamOff() { return crystal().beam == 1; }
bool Controls::coverClosed() { return crystal().part == 1; }
bool Controls::crystalBroken() { return crystal().broken == 1; }
void Controls::switchBeam() {
    if (coverClosed()) crystal().beam = crystal().beam == 0;
}
void Controls::switchCover() {
    if (beamOff()) flip(crystal().part);
}
bool Controls::escaping() { return room(43).variant != 0; }
void Controls::escape() {
    room(43).variant = 1;
    world_.player.time = 5 * 60 * 15;
}

bool Controls::swingBridgeOut() { return room(21).variant != 0; }
void Controls::switchSwingBridge() { switchVariant(21); }

Liquid* Controls::liquid() {
    for (Object& o : room(16).objects)
        if (o.kind == Object::LIQUID) return std::get_if<Liquid>(&o.is);
    return nullptr;
}
int Controls::fuel() {
    const Liquid* const l = liquid();
    return l ? l->state : 0;
}
void Controls::spoilFuel() {
    if (Liquid* const l = liquid(); l && l->state == 1) l->state = 2;
}

bool Controls::cellLocked(int cell) { return room(65).colours[(size_t)CELLS[cell]].state == LOCKED; }
void Controls::openCell(int cell) {
    if (cellLocked(cell)) room(65).colours[(size_t)CELLS[cell]].state = CLOSED;
}

bool Controls::liftReleased() { return room(68).variant != 0; }
void Controls::switchLift() { room(68).variant = room(68).variant == 0; }

int Controls::regulators() {
    int done = 0;
    for (int i = 0; i < 8; i++) {
        const Regulator* const r = std::get_if<Regulator>(&room(world_.program.at(REGULATOR_ROOMS, i)).objects[0].is);
        if (r && r->state) done |= 1 << i;
    }
    return done;
}

}  // namespace foot
