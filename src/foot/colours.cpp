#include "colours.h"

#include <algorithm>
#include <bit>
#include <stdexcept>

#include "audiokey.h"
#include "makers.h"
#include "player.h"

namespace foot {

namespace {

// Where the program keeps its lists: two sounds for each kind of door, to open and to close, and for each kind of
// lift, when it starts and when it arrives.
constexpr uint32_t DOOR_SOUNDS = 0xbbd20, LIFT_SOUNDS = 0xbb4f0;

// How far each lift is from its start, one number for each picture of its way, the end first. `forward`: the pictures
// of its part are in the order of the way.
constexpr struct {
    Level::Name level;
    int room;
    uint32_t table;
    bool forward;
} LIFTS[] = {
    {Level::Commbunk, 13, 0xbb584, false}, {Level::Commbunk, 18, 0xbb584, false}, {Level::Commbunk, 19, 0xbb508, false},
    {Level::Commbunk, 21, 0xbb508, false}, {Level::Commbunk, 30, 0xbb508, false}, {Level::Commbunk, 33, 0xbb600, true},
    {Level::Commbunk, 34, 0xbb600, true},  {Level::Commbunk, 39, 0xbb67c, true},  {Level::Commbunk, 40, 0xbb508, false},
    {Level::Commbunk, 42, 0xbb6f8, true},  {Level::Commbunk, 43, 0xbb774, false}, {Level::Commbunk, 45, 0xbb600, true},
    {Level::Commbunk, 46, 0xbb7f0, false}, {Level::Commbunk, 48, 0xbb86c, true},  {Level::Armoury, 2, 0xbb8e8, true},
    {Level::Armoury, 10, 0xbb91c, true},   {Level::Armoury, 12, 0xbb944, true},   {Level::Armoury, 17, 0xbb9a8, true},
    {Level::Armoury, 20, 0xbb9dc, false},  {Level::Armoury, 21, 0xbba10, false},  {Level::Armoury, 22, 0xbba50, true},
    {Level::Armoury, 23, 0xbba84, false},  {Level::Armoury, 32, 0xbbb1c, true},   {Level::Armoury, 33, 0xbbab8, true},
    {Level::Armoury, 37, 0xbbb1c, true},   {Level::Armoury, 39, 0xbbb50, false},  {Level::Armoury, 40, 0xbbb84, false},
    {Level::Armoury, 45, 0xbbbb8, false},  {Level::Armoury, 65, 0xbbc0c, false},  {Level::Armoury, 68, 0xbbc70, true},
    {Level::Armoury, 75, 0xbbca4, false},
};

constexpr int LIFT_PART = 5, PANEL_LIGHT = 12;  // kinds of moving parts

enum DoorState { Closed, Open, Closing, Opening, NoLeaf, Locked };

Colour& colourOf(World& w, int room, int number) {
    if (room < 0 || room >= Level::ROOMS || !w.level.rooms[(size_t)room] || number < 0 || number >= Room::COLOURS)
        throw std::runtime_error("A way leads to a place that is not there: room " + std::to_string(room));
    return w.room(room).colours[(size_t)number];
}

int partOfColour(int number) { return (number - 4) / 2; }

void setOpen(Colour& c, bool open) {
    c.walkable = c.open = open;
    if (c.kind != Colour::Train) c.state = open;  // a train's is something else
}

void enterNextRoom(World& w) {
    w.cameFrom = w.roomNumber;
    w.enterRoom(w.player.room);
    w.paused = false;
}

void dieWithFilm(World& w, const std::string& film) {
    w.playFilms(film, [&w] { playerDead(w); }, World::KEEP_PALETTE);
}

Psaph* psaphOn(World& w, int number) {
    auto* const p = static_cast<Psaph*>(w.psaph());
    return p && p->standsOn == number ? p : nullptr;
}

class Lift : public ColourActor {
  public:
    Lift(World& w, int number);
    void run() override;

  private:
    enum { Start, Returning, Moving, Arrived };
    Colour& call_;            // to stand on it sends the lift back
    Colour* other_ = nullptr;  // where it goes on in another room
    int part_, last_;
    int step_ = 0;  // 0 at its start, last_ at its end
    uint32_t table_ = 0;
    bool forward_ = false;
    World::Sound sound_;
    void noise(int which);
    void setHeight();
    void arrive();
    bool used() const { return colour.stoodOn && !world.audioKey->on && world.key(USE); }
};

Lift::Lift(World& w, int n)
    : ColourActor(w, LIFT, n), call_(colourOf(w, w.roomNumber, colour.trigger)),
      part_(w.files.slotOfKind(LIFT_PART)) {
    if (w.level.name == Level::Commbunk && w.roomNumber == 21) part_ = n == 6 ? 5 : 6;  // it has two
    last_ = std::max(w.files.frames(part_) - 1, 0);
    if (colour.room || colour.colour) other_ = &colourOf(w, colour.room, colour.colour);
    for (const auto& l : LIFTS)
        if (l.level == w.level.name && l.room == w.roomNumber) {
            table_ = l.table;
            forward_ = l.forward;
        }
    if (colour.state == Returning) {
        step_ = last_;
        if (colour.film.empty()) {
            noise(1);
        } else {  // the first ride is a film
            w.playFilms(colour.film, {}, World::NO_FADE_OUT | World::KEEP_PALETTE);
            colour.film.clear();
            step_ = 0;
            colour.state = Start;
        }
    } else if (colour.state == Arrived) {
        step_ = last_;
    }
    setHeight();
}

void Lift::noise(int which) {
    world.soundAt(world.program.shortAt(LIFT_SOUNDS, colour.sound * 2 + which), {colour.x, colour.height, colour.z}, 0,
                  &sound_);
}

void Lift::setHeight() {
    // While it moves the floor is one picture ahead.
    int at = last_ - step_;
    if (colour.state == Returning) at = std::min(at + 1, last_);
    if (colour.state == Moving) at = std::max(at - 1, 0);
    // One room shows its lift only in its second file; in the first it stays where it is, away from its start or not.
    if (part_ < 0) at = 0;
    const bool there = part_ >= 0 || colour.state == Returning || colour.state == Arrived;
    const Fix way = table_ && there ? (Fix)((double)std::bit_cast<float>(world.program.at(table_, at)) * 65536)
                                     : 0;
    if (colour.direction == 0) colour.height = add(colour.y, -way);
    if (colour.direction == 1) colour.height = add(colour.y, way);
}

void Lift::arrive() {
    colour.state = Arrived;
    if (!other_) return;
    if (!colour.stoodOn) {
        colour.state = Returning;
        return;
    }
    Player& p = world.player;
    p.room = colour.room;
    p.x = other_->x;
    p.z = other_->z;
    p.y = 0;
    p.angle = other_->angle;
    other_->state = Returning;
}

void Lift::run() {
    if (!awake()) return;
    switch (colour.state) {
        case Start:
            step_ = 0;
            if (used()) {
                colour.state = Moving;
                noise(0);
            }
            colour.walkable = 1;
            break;
        case Returning:
            if (--step_ == 0) colour.state = Start;
            colour.walkable = 0;
            break;
        case Moving:
            if (++step_ == last_) arrive();
            colour.walkable = 0;
            break;
        case Arrived:
            step_ = last_;
            if (call_.stoodOn) colour.state = Returning;
            colour.walkable = !other_;
            if (!other_ && used()) colour.state = Returning;
            break;
    }
    setHeight();
    showPart(part_, forward_ ? step_ : last_ - step_);
}

class Door : public ColourActor {
  public:
    Door(World& w, int number);
    void run() override;

  private:
    static constexpr int STAYS_OPEN = 30, UNTIL_REFUSED = 30;  // pictures
    Colour& sensor_;
    Colour& other_;  // the same door in the other room
    int state_, part_, last_, frame_ = 0;
    int touched_ = 0;
    int refuse_ = UNTIL_REFUSED;
    World::Sound sound_;
    void noise(int which);
    void setBoth(bool open);
    void somebodyComes();
    void nobodyThere();
    void moveLeaf();
    int place() const;
};

Door::Door(World& w, int n)
    : ColourActor(w, DOOR, n), sensor_(colourOf(w, w.roomNumber, colour.trigger)),
      other_(colourOf(w, colour.room, colour.colour)), state_(colour.state), part_(partOfColour(n)),
      last_(w.files.framesOfDoor(part_) - 1) {
    if (state_ != NoLeaf) {
        touched_ = colour.touched;
        if ((unsigned)(w.clock - touched_) > STAYS_OPEN && state_ != Locked) state_ = Closed;
        if (state_ == Closed || state_ == Locked) touched_ = 0;
        else frame_ = last_;
    }
    // Who comes out of the slime gets rid of it here.
    constexpr unsigned WANTED = SLIME_COAT | CARTRIDGE_5;
    if (w.level.name == Level::Armoury && w.roomNumber == 40 && w.cameFrom == 41 &&
        (w.player.items & WANTED) == WANTED) {
        w.playFilms("r40slime.tab", [&w] { w.fadeIn(); }, 0);
        suitOff(w);
        w.player.items &= ~SLIME_COAT;
    }
}

void Door::noise(int which) {
    if (world.level.name == Level::Commbunk && world.roomNumber == 37) return;
    world.soundAt(world.program.shortAt(DOOR_SOUNDS, colour.sound * 2 + which), {colour.x, colour.height, colour.z}, 0,
                  &sound_);
}

void Door::setBoth(bool open) {
    setOpen(other_, open);
    setOpen(colour, open);
}

int Door::place() const {
    for (int i = 0; i < World::ACTORS; i++)
        if (world.actors()[(size_t)i].get() == this) return i;
    return -1;
}

void Door::somebodyComes() {
    AudioKey& music = *world.audioKey;
    if (state_ == Locked) {
        music.touched = this;
        music.touchedColour = &colour;
        if (colour.code) {
            if (refuse_ > 0) refuse_ = UNTIL_REFUSED;
        } else {
            if (refuse_ >= 0 && refuse_-- == 0) world.sayOnce(8, 0x90);
            world.lastRefusal = place();
        }
        return;
    }
    touched_ = colour.touched = other_.touched = world.clock;
    if (state_ == Closed || state_ == Closing) {
        state_ = Opening;
        noise(0);
    }
    music.touched = nullptr;
}

void Door::nobodyThere() {
    if (world.audioKey->touched == this) world.audioKey->touched = nullptr;
    // The next time it is said again that the door is locked. The door is known by its place among the actors, so one
    // of another room can take this over.
    if (world.said(8) && world.lastRefusal == place() && !world.speaking()) world.setSaid(8, false);
    if ((unsigned)(world.clock - touched_) <= STAYS_OPEN || state_ == Locked || colour.stoodOn) return;
    if (state_ == Open) noise(1);
    state_ = Closing;
    setBoth(false);
}

void Door::moveLeaf() {
    if (state_ == Opening) {
        if (frame_ == last_) {
            state_ = Open;
            setBoth(true);
        } else {
            frame_++;
        }
    }
    if (state_ == Closing) {
        if (frame_ == 0) {
            state_ = Closed;
            setBoth(false);
        } else {
            frame_--;
        }
    }
}

void Door::run() {
    if (!awake()) return;
    if (state_ == Locked && colour.state == Closed) state_ = Closed;  // somebody unlocked it
    if (state_ != NoLeaf) {
        if (sensor_.stoodOn) somebodyComes();
        else nobodyThere();
        moveLeaf();
    }
    if (colour.stoodOn) goThrough(other_);
    else if (state_ != NoLeaf) showPart(part_, frame_);
}

// Inside one room, with a light that shows whether somebody is on its sensor.
class PanelDoor : public ColourActor {
  public:
    PanelDoor(World& w, int number);
    void run() override;

  private:
    static constexpr int STAYS_OPEN = 45;
    Colour& sensor_;
    int state_, part_, last_, light_, frame_ = 0;
    int touched_;
    World::Sound sound_;
    void noise(int which);
    void moveLeaf();
};

PanelDoor::PanelDoor(World& w, int n)
    : ColourActor(w, PANEL_DOOR, n), sensor_(colourOf(w, w.roomNumber, colour.trigger)), state_(colour.state),
      part_(partOfColour(n)), last_(w.files.framesOfDoor(part_) - 1), light_(w.files.slotOfKind(PANEL_LIGHT)),
      touched_(colour.touched) {
    if ((unsigned)(w.clock - touched_) > STAYS_OPEN && state_ != Locked) state_ = Closed;
    if (state_ == Closed || state_ == Locked) touched_ = 0;
    else frame_ = last_;
}

void PanelDoor::noise(int which) {
    world.soundAt(world.program.shortAt(DOOR_SOUNDS, colour.sound * 2 + which), {colour.x, colour.height, colour.z}, 0,
                  &sound_);
}

void PanelDoor::moveLeaf() {
    if (state_ == Opening) {
        if (frame_ == last_) {
            state_ = Open;
            setOpen(colour, true);
        } else {
            frame_++;
        }
    }
    if (state_ == Closing) {
        if (frame_ == 0) {
            state_ = Closed;
            setOpen(colour, false);
        } else {
            frame_--;
        }
    }
}

void PanelDoor::run() {
    if (!awake()) return;
    if (state_ == Locked && colour.state == Closed) state_ = Closed;
    if (state_ != NoLeaf) {
        if (sensor_.stoodOn || colour.stoodOn) {
            if (state_ != Locked) touched_ = colour.touched = world.clock;
            if (state_ == Closed || state_ == Closing) {
                state_ = Opening;
                noise(0);
            }
        } else if ((unsigned)(world.clock - touched_) > STAYS_OPEN && state_ != Locked) {
            if (state_ == Open) noise(1);
            state_ = Closing;
        }
        moveLeaf();
    }
    showPart(part_, frame_);
    showPart(light_, sensor_.stoodOn ? 0 : 1);
}

// Shuts when the player touches a beam, and opens for good when that beam was shot away.
class BlastDoor : public ColourActor {
  public:
    BlastDoor(World& w, int number);
    void run() override;

  private:
    enum { Shut, StandsOpen, Shutting, Freeing, Free };
    // Its pictures: it shuts, then a few again and again while it is shut, then it opens.
    static constexpr int SHUTS = 5, IS_SHUT = 0x11, SHUT_PICTURES = 5, OPENS = 0x16, IS_FREE = 0x32;
    Colour* beam_ = nullptr;
    Colour& other_;
    int state_, part_, frame_ = 0;
    bool loops_ = false;
    int loop_ = 0;
    World::Sound sound_;
    void change(int state, int frame, bool open);
};

BlastDoor::BlastDoor(World& w, int n)
    : ColourActor(w, BLAST_DOOR, n), other_(colourOf(w, colour.room, colour.colour)), state_(colour.state),
      part_(partOfColour(n)) {
    if (colour.trigger) beam_ = &colourOf(w, w.roomNumber, colour.trigger);
    if (state_ != StandsOpen) {
        frame_ = beam_ ? IS_SHUT : SHUTS;
        loops_ = beam_ != nullptr;
        return;
    }
    const Colour& alarm = beam_ ? *beam_ : colourOf(w, colour.room, other_.trigger);
    if (alarm.kind == Colour::Beam) {
        loops_ = true;
    } else if (beam_) {
        frame_ = IS_FREE;
        state_ = Free;
    } else {
        frame_ = SHUTS + 1;
    }
}

void BlastDoor::change(int state, int frame, bool open) {
    state_ = state;
    frame_ = frame;
    loops_ = false;
    loop_ = 0;
    setOpen(other_, open);
    setOpen(colour, open);
    world.soundAt(world.program.shortAt(DOOR_SOUNDS, colour.sound * 2 + !open), {colour.x, colour.height, colour.z}, 0,
                  &sound_);
}

void BlastDoor::run() {
    if (!awake()) return;
    if (state_ == StandsOpen && beam_ && (beam_->kind != Colour::Beam || beam_->stoodOn)) change(Shutting, SHUTS, false);
    if (state_ == Shutting) {
        if (frame_ == IS_SHUT) {
            state_ = Shut;
            loops_ = true;
            loop_ = 0;
        } else {
            frame_++;
        }
    }
    if (state_ == Shut && beam_ && beam_->kind != Colour::Beam) change(Freeing, OPENS, true);
    if (state_ == Freeing) {
        if (frame_ == IS_FREE) state_ = Free;
        else frame_++;
    }
    if (colour.stoodOn) {
        goThrough(other_);
    } else {
        if (loops_ && ++loop_ == SHUT_PICTURES) loop_ = 0;
        showPart(part_, loops_ ? frame_ + loop_ : frame_);
    }
}

// The player falls into another room, onto the place of its colour.
class Chasm : public ColourActor {
  public:
    Chasm(World& w, int number)
        : ColourActor(w, CHASM, number), bottom_(colour.room ? &colourOf(w, colour.room, colour.colour) : nullptr) {}
    void run() override {
        if (!awake() || !bottom_ || !colour.stoodOn) return;
        Player& p = world.player;
        p.room = colour.room;
        p.x = bottom_->x;
        p.z = bottom_->z;
        p.y = add(bottom_->height, fix(150));
        p.angle = 0xffff;  // as it is
    }

  private:
    const Colour* bottom_;
};

// Open or not as a terminal says; nobody sees it move.
class TerminalDoor : public ColourActor {
  public:
    TerminalDoor(World& w, int number)
        : ColourActor(w, DOOR, number), last_(w.files.framesOfDoor(partOfColour(number)) - 1) {}
    void run() override {
        if (!awake()) return;
        const bool open = colour.state != Closed;
        setOpen(colour, open);
        showPart(partOfColour(number), open ? last_ : 0);
    }

  private:
    int last_;
};

// The way to the other room is a film.
class FilmDoor : public ColourActor {
  public:
    FilmDoor(World& w, int number)
        : ColourActor(w, FILM_DOOR, number), other_(colourOf(w, colour.room, colour.colour)) {}
    void run() override {
        if (!awake() || !colour.stoodOn) return;
        goThrough(other_);
        world.player.placed = 2;
        world.playFilms(colour.film, [&w = world] { enterNextRoom(w); }, World::KEEP_PALETTE);
    }

  private:
    Colour& other_;
};

// A bridge that a terminal puts there; without it the player falls.
class BeamBridge : public ColourActor {
  public:
    BeamBridge(World& w, int number)
        : ColourActor(w, DOOR, number), other_(colourOf(w, colour.room, colour.colour)) {}
    void run() override {
        if (!awake() || colour.state > Opening) return;
        const bool there = colour.state == Open || colour.state == Opening;
        showPart(partOfColour(number), there);
        setOpen(other_, there);
        colour.state = there;
        colour.height = there ? fix(-1) : fix(-200);
        if (colour.stoodOn) {
            if (there) goThrough(other_);
            else dieWithFilm(world, world.secondFile() ? "r21fallb.tab" : "r21fall.tab");
        }
        if (there) colour.touched = other_.touched = world.clock;
    }

  private:
    Colour& other_;
};

class Conveyor : public ColourActor {
  public:
    Conveyor(World& w, int number) : ColourActor(w, CONVEYOR, number) {}
    void run() override {
        if (!awake() || !colour.stoodOn) return;
        if (Psaph* const p = psaphOn(world, number)) push(*p);
    }

  protected:
    void push(Actor& a) {
        if (!(a.flags & PUSHED)) return;
        a.pushX = add(a.pushX, mul(colour.speed, sine((Angle)colour.angle)));
        a.pushZ = add(a.pushZ, -mul(colour.speed, cosine((Angle)colour.angle)));
    }
};

// A conveyor under two presses, which are the first of the parts that loop.
class Press : public Conveyor {
  public:
    using Conveyor::Conveyor;
    void run() override {
        if (!awake()) return;
        const Actor* const psaph = world.psaph();
        if (!psaph) return;
        const int frame = world.files.frame[5];
        const bool down = psaph->x < fix(1615) ? frame >= 3 && frame <= 5 : frame >= 8 && frame <= 10;
        colour.walkable = colour.open = !down;
        Psaph* const p = colour.stoodOn ? psaphOn(world, number) : nullptr;
        if (!p) return;
        if (down) dieWithFilm(world, world.mildFilms ? "error.tab" : "r35conv.tab");
        else push(*p);
    }
};

class DeadlyColour : public ColourActor {
  public:
    DeadlyColour(World& w, int number) : ColourActor(w, DEADLY_COLOUR, number) {}
    void run() override {
        if (!awake() || !colour.stoodOn) return;
        if (world.level.name == Level::Commbunk && world.roomNumber == 8 && world.mildFilms)
            dieWithFilm(world, "error.tab");
        else if (world.level.name == Level::Armoury && world.roomNumber == 21 && world.secondFile())
            dieWithFilm(world, "r21lavab.tab");
        else
            dieWithFilm(world, colour.film);
        world.remove(*this);
    }
};

class Truck : public ColourActor {
  public:
    Truck(World& w, int number) : ColourActor(w, TRUCK, number) {}
    void run() override {
        if (!awake() || !colour.stoodOn) return;
        world.paused = true;
        world.fadeOut([&w = world] { w.truck = true; }, false);
        world.remove(*this);
    }
};

// The player is in it. It goes to and fro between two rooms.
class Train : public ColourActor {
  public:
    Train(World& w, int number) : ColourActor(w, TRAIN, number) {}
    void run() override;

  private:
    enum { FromFirst = 1, FromSecond = 3, ToSecond, ToFirst, InFirst, InSecond };
    static constexpr int RIDE = 225;  // pictures
    int left_ = RIDE;
    void ride(int next) {
        colour.state = next;
        left_ = RIDE;
    }
    void leave(int next) {
        colour.state = next;
        world.playFilms("r58dep.tab", {}, World::NO_FADE_OUT | World::KEEP_PALETTE | World::ONE_HALF);
    }
    void arrive(int next, int room, int door);
};

void Train::arrive(int next, int room, int door) {
    if (left_-- != 0) return;
    colour.state = next;
    world.playFilms("r58arr.tab", [&w = world] { enterNextRoom(w); }, World::KEEP_PALETTE | World::ONE_HALF);
    Colour& c = colourOf(world, room, door);
    Player& p = world.player;
    p.room = room;
    p.x = c.x;
    p.z = c.z;
    p.y = 0;
    p.angle = c.angle;
    p.placed = 2;
    setOpen(c, true);
}

void Train::run() {
    if (!awake()) return;
    switch (colour.state) {
        case InFirst: leave(FromFirst); break;
        case FromFirst: ride(ToSecond); break;
        case ToSecond: arrive(InSecond, 60, 4); break;
        case InSecond: leave(FromSecond); break;
        case FromSecond: ride(ToFirst); break;
        case ToFirst: arrive(InFirst, 56, 6); break;
    }
}

}  // namespace

ColourActor::ColourActor(World& w, Type t, int n) : Actor(w, t, 0), number(n), colour(w.room().colours[(size_t)n]) {}

void ColourActor::showPart(int slot, int frame) {
    if (slot >= 0 && slot < RoomFiles::SLOTS) world.files.frame[slot] = frame;
}

void ColourActor::goThrough(const Colour& to) {
    Player& p = world.player;
    p.room = colour.room;
    p.x = to.x;
    p.z = to.z;
    p.y = 0;
    p.angle = (Angle)(p.angle + TURN_HALF + to.angle - colour.angle);
}

void Beam::run() {
    if (!awake()) return;
    if (flags & HIT) {
        if (colour.life < 1) {
            colour.kind = Colour::Floor;
            world.remove(*this);
            return;
        }
        flags &= (uint16_t)~HIT;
    }
    colour.standing = psaphOn(world, number);
}

void makeColour(World& w, int number) {
    switch (w.room().colours[(size_t)number].kind) {
        case Colour::Door: w.add<Door>(number); break;
        case Colour::Conveyor: w.add<Conveyor>(number); break;
        case Colour::Beam: w.add<Beam>(number); break;
        case Colour::BlastDoor: w.add<BlastDoor>(number); break;
        case Colour::PanelDoor: w.add<PanelDoor>(number); break;
        case Colour::Lift: w.add<Lift>(number); break;
        case Colour::Chasm: w.add<Chasm>(number); break;
        case Colour::DeadlyColour: w.add<DeadlyColour>(number); break;
        case Colour::TerminalDoor: w.add<TerminalDoor>(number); break;
        case Colour::FilmDoor: w.add<FilmDoor>(number); break;
        case Colour::BeamBridgeDoor: w.add<BeamBridge>(number); break;
        case Colour::Train: w.add<Train>(number); break;
        case Colour::Truck: w.add<Truck>(number); break;
        case Colour::Press: w.add<Press>(number); break;
        default: break;
    }
}

}  // namespace foot
