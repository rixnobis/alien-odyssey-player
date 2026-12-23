// A level of the parts on foot, as its script says it: SCRIPTS/*.SCT, and saved games, which are the same kind of file.
// Everything that changes while the game runs and has to outlast leaving the room is in here.
#pragma once
#include <array>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../data.h"
#include "fixed.h"

namespace foot {

class Actor;

// What the cells of a room's floor map are. A cell only has the number of its colour, 0 to 31.
struct Colour {
    enum Kind : uint8_t {
        None, Floor, Door, DoorSensor, Acid, Conveyor, Beam, BlastDoor, PanelDoor, Lift, Chasm, DeadlyColour,
        TerminalDoor, LowCeiling, FilmDoor, BeamBridgeDoor, Train, Truck, Press
    };
    Kind kind = None;
    bool stoodOn = false;  // the player stands on it in this picture; not in the script
    int walkable = 0;
    int open = 0;  // to sight and shots
    Fix height = 0;
    int surface = 0;  // what steps sound like, 0 to 4

    // Which of these a colour has depends on its kind (see fields() of a Colour in level.cpp).
    int trigger = 0;  // another colour of the room that sets this one off
    int room = 0, colour = 0;  // where a way through leads
    Fix x = 0, z = 0;          // the middle of a door, or one post of a beam
    Fix x2 = 0, z2 = 0;        // the other post
    int state = 0;             // of a door: 0 closed, 1 open, 2 closing, 3 opening, 4 a door without a leaf, 5 locked
    std::string film;          // a .TAB; for a door the line that says why it is locked
    int angle = 0;
    int sound = 0;
    int code = 0;  // of a locked door, digits 1 to 6
    Fix speed = 0;
    Fix y = 0;     // of a beam, or where a lift starts from
    Fix life = 0;
    int direction = 0;  // of a lift: 0 the way up its table, 1 down

    // Not in the script
    int touched = 0;                 // of a door: when somebody last stood on its sensor, by World::clock
    Actor* standing = nullptr;  // of a beam: who is in it
};

struct WayPoint {
    Fix x = 0, z = 0, y = 0;
};
using Path = std::array<WayPoint, 20>;

// The objects of a room. A field whose use is not known keeps the name of its place in the original's record.
struct Fan {
    Fix x, z, y;
    int angle;
    Fix force;
    int spread;
    Fix range;
    std::string death, won;
    Fix life, afterX, afterZ;  // where the player is when it is gone
    int afterAngle;
};
struct ScanGun {
    Fix x, z, y;
    int from, to;
    Fix range;
    int state;
    Fix life;
};
struct BeamGun {
    Fix x, z, y;
    int wire1, wire2, angle, shots, state, part;
    Fix life;
};
struct HurtBox {
    Fix x, z, y;
    int range, state, part;
};
struct DestructBox {
    Fix x, z, y, radius, life;
    int room1, colour1, room2, colour2, state, part;
    std::string film;
    Fix afterX, afterZ;
    int afterAngle;
};
struct Robot3D {  // INCAPACITATOR
    Fix life;
    int point, mode, frames;
    Fix range;
    Path path;
};
struct RobotGunner {  // INCAPGUNNER
    Fix life;
    int point, mode, frames;
    Fix range;
    int angle;
    Path path;
};
// Everybody who walks: STAFF_WORKER, LIZARD, SOLDIER, CENTURIAN, BASE_LEADER, DAK_ESCORT, DAK_MASTER.
struct Fighter {
    Fix x, z;
    int angle;
    Fix life;
    int point, state;
    Fix near, far;
    int sight;       // half the angle
    int shots = 0;   // LIZARD: pictures between two spits; SOLDIER, CENTURIAN: shots in a row
    Fix shield = 0;  // CENTURIAN
    int animation, frame;
    Path path;
};
struct FilmOnEntry {  // AVC_PLAYER1
    std::string film;
};
struct Alarm {
    int room;
};
struct TerminalSpot {
    Fix x, z, range;
    int enabled;
};
struct Crystal {
    Fix x, z, y, radius, life;
    int beam, part;
    Fix afterX, afterZ;
    int afterAngle, broken;
};
struct TimeTerminal {
    struct {
        Fix x, z, radius;
    } spot[3];
    Fix afterX, afterZ;
    int afterAngle;
};
struct WallPod {
    Fix x, z, y;
    int angle;
    Fix life;
    int state, kind;
};
struct Pickup {
    int item;
    Fix x, z, y;
};
struct RockFall {
    Fix x, z, y, radius, life;
    int state, part;
    std::string film;
    Fix afterX, afterZ;
    int afterAngle;
};
struct Liquid {
    int state;
};
struct Regulator {  // TEMP_REG
    Fix x, z, y, radius, life;
    int state;
};
struct Slime {
    struct {
        Fix x, z;
    } spot[3];
};
struct FloorMine {  // MINE
    Fix x, z;
    int state;
    Fix trigger, fuse, reach, harm;
};
struct Window {  // a shot breaks it that goes below x1 or z1, or above x2 or z2; 0 for a side without a window
    Fix x1, z1, x2, z2, life;
};

struct Object {
    enum Kind : uint8_t {
        FAN = 0x13, SCAN_GUN, BEAM_GUN, HURT_BOX, DESTRUCT_BOX, INCAPACITATOR, STAFF_WORKER, AVC_PLAYER1,
        INTRUDER_ALARM, TERMINAL, LIZARD, CRYSTAL, SOLDIER, TIME_TERMINAL, WALL_POD, PICKUP, CENTURIAN, BASE_LEADER,
        ROCK_FALL, LIQUID, TEMP_REG, SLIME, DAK_ESCORT, DAK_MASTER, INCAPGUNNER, MINE, WINDOW, MISTRESS, FREE = 0xff
    };
    Kind kind = FREE;
    std::variant<std::monostate, Fan, ScanGun, BeamGun, HurtBox, DestructBox, Robot3D, RobotGunner, Fighter,
                 FilmOnEntry, Alarm, TerminalSpot, Crystal, TimeTerminal, WallPod, Pickup, RockFall, Liquid, Regulator,
                 Slime, FloorMine, Window>
        is;
    template <class T>
    T& as() {
        return std::get<T>(is);
    }
};

struct Room {
    static constexpr int COLOURS = 32, OBJECTS = 10, VIEWS = 8;
    int variant = 0;  // which of its two files is in use: Rn.DAT or RnB.DAT
    Fix quiet = 0;    // makes the enemies see less far; 0 in all rooms
    struct View {
        int lightX = 0, lightY = 0;
        Fix light = ONE;
        int volume = 0, pan = 0;  // of the room's background sound
    };
    View views[VIEWS][2];  // for both variants
    std::array<Colour, COLOURS> colours;
    std::array<Object, OBJECTS> objects;
};

// The line PSAPH: the player.
struct Player {
    int room = 1;
    Fix x = 0, z = 0, y = 0;  // y 0: on the floor
    int angle = 0;
    int placed = 0;  // 1: put here by an event, gets up; 2: has gone to another room. Not in the script
    int result = 0;  // 0 the game goes on, 1 lost, 2 to be left
    unsigned items = 0;  // see Item
    Fix life = fix(50);
    unsigned said[2] = {};  // lines that are only spoken once
    int weapon = 0, animation = 0;
    int time = -1;  // pictures until the end of a countdown
    int view = 0;
};
enum Item : unsigned {
    AUDIO_KEY = 1, CARTRIDGE_2 = 2, CARTRIDGE_3 = 4, CARTRIDGE_4 = 8, CARTRIDGE_5 = 0x10, CARTRIDGE_6 = 0x20,
    STAFF_HAND = 0x40, SOLDIER_HAND = 0x80, CENTURIAN_HAND = 0x100, LEADER_HAND = 0x200, ESCORT_HAND = 0x400,
    MASTER_HAND = 0x800, SLIME_COAT = 0x1000
};

struct Level {
    enum Name { Commbunk, Armoury, Spaceport };
    static constexpr int ROOMS = 80;
    static constexpr int LAST_ROOM = 76;  // the last fight
    std::string identifier;
    Name name = Commbunk;
    Player player;
    Player beforeLastFight;  // as he was when he came into the last room; whoever takes him there sets it
    std::array<std::optional<Room>, ROOMS> rooms;

    // Gives back what is wrong, or nothing. What was here before goes, unless something is wrong. Numbers of rooms and of
    // colours are in range afterwards, but a room can be missing.
    std::string read(const Bytes& text);
    std::string write() const;  // the text, as the original writes a saved game
    const char* folder() const;  // "COMMBUNK"
};

}  // namespace foot
