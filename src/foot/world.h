// What goes on in the rooms: a hundred places for actors, which all have their turn in every picture, one after the other.
// Everything is an actor: the player, enemies, shots, doors, films and fades.
#pragma once
#include <array>
#include <bitset>
#include <functional>
#include <memory>
#include <string>

#include "../stage.h"
#include "level.h"
#include "models.h"
#include "roomfiles.h"
#include "sound.h"

namespace foot {

class World;
class AudioKey;
class Panel;
class Terminals;

class Actor {
  public:
    enum Type : uint8_t {  // the numbers of the original
        PSAPH = 0, DOOR = 2, CONVEYOR = 3, FAN = 4, SCAN_GUN = 5, BEAM = 6, BEAM_GUN = 7, BLAST_DOOR = 8, PANEL_DOOR = 9,
        HURT_BOX = 0xa, SHOT = 0xb, LIFT = 0xc, DESTRUCT_BOX = 0xd, INCAPACITATOR = 0xe, STAFF_WORKER = 0xf, FILM = 0x10,
        FADE = 0x11, CHASM = 0x12, DEADLY_COLOUR = 0x13, ALARM = 0x14, TERMINAL = 0x15, FILM_DOOR = 0x16, LIZARD = 0x18,
        EFFECT = 0x19, CRYSTAL = 0x1a, SOLDIER = 0x1b, SPIT = 0x1c, TRAIN = 0x1d, TIME_TERMINAL = 0x1e, WALL_POD = 0x1f,
        GLOBE = 0x20, PICKUP = 0x21, CENTURIAN = 0x22, TRUCK = 0x23, BASE_LEADER = 0x24, CHEATS = 0x25, HEAL = 0x26,
        ROCK_FALL = 0x27, LIQUID = 0x28, ROCKET = 0x29, REGULATOR = 0x2b, SLIME = 0x2c, ESCORT = 0x2d, DAK_MASTER = 0x2e,
        SHIELD_FLASH = 0x2f, INCAPGUNNER = 0x30, MINE = 0x31, WINDOW = 0x32, BOSS = 0x33, CLOCK = 0x34
    };
    enum Flag : uint16_t {
        PUSHED = 1,  // by fans and conveyors
        KNOWN = 2,   // most have it, nothing asks for it
        DEAD = 4,    // or switched off: nobody runs into it or aims at it
        LOW = 8,     // fits under a low ceiling
        // Where the player, or a fighter, was hit
        HIT_LEFT = 0x10, HIT_RIGHT = 0x20, HIT_FRONT = 0x40, HIT_BACK = 0x80,
        THROWN_LEFT = 0x100, THROWN_RIGHT = 0x200, THROWN_FRONT = 0x400, THROWN_BACK = 0x800,
        HIT = 0x1000, REACTS = 0x2000, FALLS = 0x4000, BY_SHOT = 0x8000
    };

    Actor(World& w, Type type, unsigned flags);
    virtual ~Actor() = default;
    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;

    virtual void run() = 0;

    World& world;
    const Type type;
    uint16_t flags;
    int room;  // it goes when the player leaves this one
    Fix x = 0, z = 0, y = 0;
    Angle yaw = 0;
    Fix radius = 0;      // 0: nobody runs into it
    Fix pushX = 0, pushZ = 0;  // what a fan or a conveyor adds in this picture
    Fix life = 0;
    int alarm = 0;       // pictures an enemy still knows where the player is after a hit

    // Whether it is part of the room that is on, and this picture is not one of a film or the menu. Actors of another
    // room go: after `false`, return at once.
    bool awake();
};

// The twelve keys of the parts on foot, by their numbers in the program.
enum Key { FORWARD, RIGHT, LEFT, BACK, FIRE, USE, CROUCH, RUN, SIDESTEP, DRAW_GUN, JUMP, KEY_AUDIO, KEYS };

struct Going {  // what became of a step
    Fix x, z;
    bool stuck;
};

class World {
  public:
    explicit World(Stage& stage);
    ~World();

    Stage& stage;
    Host& host;
    const Program& program;  // 3DGAME.EXE
    Level level;
    Player& player = level.player;
    ModelStore models;
    Renderer renderer;
    RoomFiles files;

    int roomNumber = -1;
    Room& room() { return *level.rooms[(size_t)roomNumber]; }
    Room& room(int n) { return *level.rooms[(size_t)n]; }
    bool secondFile() { return room().variant != 0; }
    int view = -1;
    int clock = 90;  // counts the pictures; the original starts here, and doors ask how long ago something was
    bool paused = false;  // a film or the menu is on: nobody but those moves

    // ---- actors ----
    static constexpr int ACTORS = 100;
    // Takes the first free place; or the last one, for what has to have its turn after everybody else.
    template <class T, class... A>
    T* add(A&&... a) {
        return static_cast<T*>(place(std::make_unique<T>(*this, std::forward<A>(a)...), firstPlace_, false));
    }
    // The first free place that is not before this one.
    template <class T, class... A>
    T* addFrom(size_t first, A&&... a) {
        return static_cast<T*>(place(std::make_unique<T>(*this, std::forward<A>(a)...), first, false));
    }
    template <class T, class... A>
    T* addLast(A&&... a) {
        return static_cast<T*>(place(std::make_unique<T>(*this, std::forward<A>(a)...), 0, true));
    }
    void remove(Actor& a);  // frees its place at once; it may be called for `this`, as the last thing
    void removeAll();
    size_t placeOf(const Actor& a) const;
    const std::array<std::unique_ptr<Actor>, ACTORS>& actors() const { return actors_; }
    Actor* find(Actor::Type t) const;  // the first one, or null
    Actor* psaph() const { return find(Actor::PSAPH); }

    // ---- rooms ----
    void enterRoom(int number);  // reads its files; its objects and colours become actors when it is another room
    void toSecondFile();         // of this room, for good
    void lookFrom(int views);    // changes the view if the one that is on is not among them (a bit for each)

    // ---- the floor (collision.cpp) ----
    int colourAt(Fix x, Fix z) const { return files.colour(x, z); }
    Colour& floorAt(Fix x, Fix z) { return room().colours[(size_t)files.colour(x, z)]; }
    Fix height(Fix x, Fix z) { return floorAt(x, z).height; }
    bool lowCeiling(Fix x, Fix z, unsigned flags);  // that somebody with these flags does not fit under
    bool wall(Fix x0, Fix z0, Fix x1, Fix z1, Fix y);  // on the way; also a step up of more than 25
    bool sees(Fix x0, Fix z0, Fix x1, Fix z1);         // nothing on the way that stops sight and shots
    bool blocked(const Actor* self, Fix fromX, Fix fromZ, Fix y, Fix x, Fix z, Fix radius, unsigned flags);
    Going slide(const Actor* self, Fix fromX, Fix fromZ, Fix y, Fix x, Fix z, Fix radius, unsigned flags);
    // Which side of somebody at x, z who looks along `yaw` faces the other place: one of the HIT_ flags.
    static unsigned sideOf(Fix x, Fix z, Fix otherX, Fix otherZ, Angle yaw);
    int regulatorsDone() const;  // of the eight of the armoury's reactor
    void clearShots();  // shots, spit, rockets, effects

    // ---- input ----
    void readKeys();  // once for each picture
    bool key(Key k) const;
    void eat(Key k);  // counts as up for the rest of this picture
    bool typed(int n) const { return n > 0 && n < 128 && keys_[(size_t)n] != Up; }  // by its number on a PC keyboard
    // Only once for each time it goes down.
    bool typedOnce(int n) {
        if (n <= 0 || n >= 128 || keys_[(size_t)n] != Down) return false;
        keys_[(size_t)n] = Eaten;
        return true;
    }
    void forgetKeys() {  // as if all were let go
        keys_.fill(Up);
        lastTyped_ = 0;
    }
    int lastTyped() const { return lastTyped_; }  // the last key that went down since then, or 0
    const Input& input() const { return input_; }  // of this picture, for the mouse
    // The pointer of the menus, the audio key, the terminals and the truck: one for all of them, and it stays where it
    // was left. The mouse puts it where it is when it has moved in this picture. Gives back whether its button is down.
    int pointerX = 160, pointerY = 100;
    bool readPointer();

    // ---- what is heard (sound.cpp) ----
    struct Sound {
        int id = 0;
    };
    // `n` as in the original's calls: under 0x13 the surface decides which one it is, from 0x88 on it is a line that is
    // spoken, with its subtitle; -1 is none. `at`: what it comes from, or null for the middle. What the handle had is
    // stopped first.
    void sound(int n, const Node* at = nullptr, int surface = 0, Sound* handle = nullptr, bool loop = false);
    void soundAt(int n, const Vector& place, int surface = 0, Sound* handle = nullptr, bool loop = false);
    void stopSound(const Sound& handle);
    void moveSound(const Sound& handle, Hearing h);  // of one that is on
    Hearing hear(const Vector& place) const;         // from `camera`
    Camera camera;  // of the picture before this one; in a new room still that of the old one
    void sayOnce(int flag, int n);  // a line that is spoken only the first time
    bool speaking() const { return heard_.left != 0; }  // a line is on
    void sayGotcha();               // sometimes, when an enemy dies

    void openSounds();   // once the program is there; throws std::runtime_error when a file is missing
    void closeSounds();  // at the end
    void stopSounds();         // all of them, the room's too
    void stopRoomSounds();     // that belong to the room that was left; what somebody says goes on
    void fullVolume();         // after a fade
    void holdSounds(bool on);  // for the menu: all but the room's
    void holdLoops(bool on);   // for the terminal

    // The background sound. It is silent until setBackground(), which is for each change of the view.
    void startBackground();     // of this room, when roomNumber is the new one and `view` -1
    void setBackground(int volume, int pan);
    void changeReactorSound();  // when a regulator was destroyed

    enum Tune { FilmTune = 0, CommbunkTune = 1, CountdownTune = 2, ArmouryFilmTune = 3, ArmouryTune = 4 };
    void playTune(int number);
    void playLevelTune();      // the one that belongs here; not when a film has just brought its own
    void stopTune();
    void changeTune();         // in every picture: goes on to where the game's events want it to be
    void branchTune(int to);   // of the countdown: -2 for the truck, -3 when it is lost, -4 when it is won

    // On each picture of a room, over everything else. `colours`: another palette than that of the rooms.
    void drawSubtitle(Canvas& c, const uint8_t* colours = nullptr);
    void forgetSubtitle() { heard_.left = 0; }  // of a line that is said
    void giveHints() { giveHints(true); }  // spoken ones that some rooms have; with each picture, after drawSubtitle()

    // ---- films and fades (films.cpp) ----
    using Then = std::function<void()>;
    // HOLD_SOUNDS: those that are on go on after it. DROP_LATE is for slow computers; there is nothing to do for it.
    enum FilmFlag { NO_FADE_OUT = 1, KEEP_PALETTE = 2, ONE_HALF = 4, NO_SKIP = 8, HOLD_SOUNDS = 0x10, DROP_LATE = 0x20 };
    void playFilms(const std::string& tab, Then then, int how);  // GRAPHICS/LEVEL/*.TAB; everything stands still
    void fadeIn(Then then = {}, bool sound = false);
    void fadeOut(Then then, bool sound);
    // While `paused`: the film with its subtitle. Leaves the picture as it is when the last thing drawn was a room.
    void drawFilm(Canvas& c);
    FilmShow films;

    // ---- effects (effects.cpp) ----
    Node* effect(Models kind, int animation);  // plays once; the caller puts it in its place

    bool said(int flag) const { return player.said[flag / 32] >> (flag % 32) & 1; }
    void setSaid(int flag, bool on) {
        const unsigned bit = 1u << (flag % 32);
        if (on) player.said[flag / 32] |= bit;
        else player.said[flag / 32] &= ~bit;
    }

    int random() { return host.random(); }

    std::unique_ptr<AudioKey> audioKey;
    std::unique_ptr<Panel> panel;
    std::unique_ptr<Terminals> terminals;  // since the first use of one
    int cameFrom = -1;      // the room before this one
    bool blueSuit = false;  // the player's skin is the one covered with slime
    bool toPrison = false;  // the cage was opened: the last fight
    bool terminal = false;  // the player uses a terminal: a screen of its own
    bool truck = false;     // the last ride of the first level
    bool riding = false;    // it is on, or one of its films
    const Mask* targets = nullptr;  // what can be shot from it
    int lastRefusal = -1;    // the place among the actors of the locked door the player was last sent away from
    bool left = false;      // from the menu: `player.result` is 2 for that, too

    // ---- what was typed (cheats.cpp) ----
    bool cheats = false;     // they are allowed
    bool unhurt = false;     // the player's life stays full
    bool healed = false;     // it becomes full once
    bool mildFilms = false;  // a few deaths have another film, which shows less

    // ---- from the menu (panel.cpp) ----
    std::string saveFolder;  // where saved games are; without one there are none
    std::function<void(bool subtitles)> keepSettings;  // writes them down; the volumes are those of the host
    std::string loadThis;    // a saved game was chosen: what to go on with after picture() gave back false

    void begin();  // after the level was read

    // One picture. False when the level is over; see player.result.
    bool picture();

  private:
    enum KeyState : uint8_t { Up, Down, Eaten };
    std::array<KeyState, 128> keys_{};
    Input input_;
    bool pointerTaken_ = false;
    std::bitset<128> held_;
    int lastTyped_ = 0;
    std::array<std::unique_ptr<Actor>, ACTORS> actors_;
    std::vector<std::unique_ptr<Actor>> gone_;  // removed in this turn
    size_t firstPlace_ = 0;
    Actor* place(std::unique_ptr<Actor> a, size_t first, bool last);
    int viewDrawn_ = -1;
    int unseen_ = 0;  // pictures in a row without a view
    std::vector<uint16_t> depth_;
    void draw();
    void useTerminal();

    // sound.cpp
    Heard heard_;
    size_t bankOf(int number) const;
    ::Sound sampleOf(int number);
    ::Sound reactorSound() const;
    int start(const ::Sound& s, bool loop, Hearing h, bool spoken, bool stays);
    void play(int n, int surface, Sound* handle, bool loop, const Vector* place);
    int commbunkPart(int part, int wanted);
    int armouryPart(int part) const;
    int countdownPart();
    int partOf(int tune, int part, int wanted);
    void pickTune(int number);
    void startTune();
    void giveHints(bool drawn);  // else after a fade
    friend class FadeActor;
    friend class FilmActor;
};

}  // namespace foot
