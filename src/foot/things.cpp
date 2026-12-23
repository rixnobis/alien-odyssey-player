#include "things.h"

#include <algorithm>
#include <cstdlib>

#include "audiokey.h"
#include "makers.h"
#include "player.h"

namespace foot {

namespace {

// Where the program keeps its lists.
constexpr uint32_t REGULATOR_ROOMS = 0xbbdc8;  // the eight rooms with one
constexpr uint32_t DROP_SOUNDS = 0xbbea4;      // when an item falls on the floor
constexpr int REGULATORS = 8;

Psaph& player(World& w) { return *static_cast<Psaph*>(w.psaph()); }

// He is somewhere else after a film, and gets up there. 0, 0 leaves him where he is.
void putPlayer(World& w, Fix x, Fix z, int angle) {
    if (!x && !z) return;
    w.player.x = x;
    w.player.z = z;
    w.player.angle = angle;
    w.player.placed = 1;
}

void soundAt(World& w, Fix x, Fix y, Fix z, int number, int surface = 0, World::Sound* handle = nullptr) {
    w.soundAt(number, {x, y, z}, surface, handle);
}

void effectAt(World& w, Models kind, const Vector& place) {
    if (Node* n = w.effect(kind, 0)) n->matrix.setPlace(place);
}

// A piece of the room's picture that a thing moves.
struct Part {
    int slot = 0, frames = 0, frame = 0;
    void find(const World& w, int kind) {
        slot = w.files.slotOfKind(kind);
        frames = w.files.frames(slot);
    }
    void show(World& w) const { show(w, frame); }
    void show(World& w, int number) const {
        if (slot >= 0) w.files.frame[slot] = number;
    }
    // Goes on, and after `last` starts again.
    void next(int last) {
        if (++frame > last) frame = 0;
    }
};

// For those that go with the room even while everything stands still.
bool stays(Actor& a) {
    if (a.room == a.world.roomNumber) return true;
    a.world.remove(a);
    return false;
}

// ---- the fan ----

class Blower : public Thing {
  public:
    Blower(World& w, Object& o) : Thing(w, FAN, 0), object_(o), fan_(o.as<Fan>()) {}
    void run() override;
    Target aimedAt() override { return {{fan_.x, fan_.y, fan_.z}, 0, &fan_.life, false}; }

  private:
    Object& object_;
    Fan& fan_;
    void blowUp();
    void blow(Psaph& p);
    void gone() {
        object_.kind = Object::FREE;
        world.remove(*this);
    }
};

void Blower::blowUp() {
    putPlayer(world, fan_.afterX, fan_.afterZ, fan_.afterAngle);
    if (fan_.afterX || fan_.afterZ) world.player.y = 0;
    world.clearShots();
    World& w = world;
    world.playFilms(fan_.won, fan_.won.empty() ? World::Then() : [&w] { w.toSecondFile(); }, World::KEEP_PALETTE);
    gone();
}

// The nearer he is and the more in front of it, the harder it pulls.
void Blower::blow(Psaph& p) {
    const Way to = way(fan_.x, fan_.z, p.x, p.z);
    const Angle spread = (Angle)fan_.spread;
    const Fix near = divide(fan_.range, add(fan_.range, to.distance));
    const Fix front = divide(spread, spread + std::abs((Angle)fan_.angle - to.yaw));
    const Fix force = mul(fan_.force, mul(front, near));
    p.pushX = add(p.pushX, mul(sine((Angle)fan_.angle), force));
    p.pushZ = add(p.pushZ, mul(cosine((Angle)fan_.angle), force));
}

void Blower::run() {
    if (!awake()) return;
    if (flags & HIT) {
        if (fan_.life < 1) {
            blowUp();
            return;
        }
        flags ^= HIT;
    }
    Psaph& p = player(world);
    if (!(p.flags & PUSHED)) return;
    blow(p);
    if (p.x - p.radius < fix(32)) world.sayOnce(3, 0x8a);
    if (p.x - p.radius < fan_.x) {
        World& w = world;
        const bool mild = w.mildFilms && w.level.name == Level::Commbunk && room == 4;
        world.playFilms(mild ? "error.tab" : fan_.death, [&w] { playerDead(w); }, World::KEEP_PALETTE);
        gone();
    }
}

// ---- boxes ----

// Shows its part once. No room has one.
class Hurter : public Actor {
  public:
    Hurter(World& w, HurtBox& box) : Actor(w, HURT_BOX, 0), box_(box) {
        if (box.state != Once && box.state != Done) return;
        part_.find(w, box.part);
        part_.frame = box.state == Once ? 0 : part_.frames - 1;
    }
    void run() override {
        if (!awake() || (box_.state != Once && box_.state != Done)) return;
        if (box_.state == Once && ++part_.frame == part_.frames - 1) box_.state = Done;
        part_.show(world);
    }

  private:
    enum State { Nothing, Once, Done };
    HurtBox& box_;
    Part part_;
};

class Destructible : public Thing {
  public:
    Destructible(World& w, DestructBox& box) : Thing(w, DESTRUCT_BOX, 0), box_(box) {
        findPart();
        if (box.state == Explodes || box.state == Gone) flags |= DEAD;
        if (box.state == Gone) part_.frame = part_.frames - 1;
    }
    void run() override;
    Target aimedAt() override {
        return {{box_.x, box_.y, box_.z}, box_.radius, box_.state == Whole ? &box_.life : nullptr, true};
    }

  private:
    enum State { Whole, Explodes, Gone, Locked };
    DestructBox& box_;
    Part part_;

    void findPart() {
        if (box_.part) part_.find(world, box_.part);
    }
    void whole();
    void explode();
    void unlock(int room, int colour) {
        if (room && colour && room < Level::ROOMS && colour < Room::COLOURS && world.level.rooms[(size_t)room])
            world.room(room).colours[(size_t)colour].state = 0;
    }
};

void Destructible::explode() {
    box_.state = Explodes;
    world.paused = true;
    putPlayer(world, box_.afterX, box_.afterZ, box_.afterAngle);
    world.clearShots();
    World& w = world;
    if (part_.frames) world.playFilms(box_.film, {}, World::NO_FADE_OUT | World::KEEP_PALETTE);
    else world.playFilms(box_.film, [&w] { w.toSecondFile(); }, World::KEEP_PALETTE);
}

void Destructible::whole() {
    if (part_.frames) {
        part_.next(part_.frames - 3);
        part_.show(world);
    }
    if (!(flags & HIT)) return;
    if (box_.life < 1) explode();
    else flags ^= HIT;
}

void Destructible::run() {
    if (!stays(*this)) return;
    if (box_.state == Locked) {
        if (!world.secondFile()) return;
        box_.state = Whole;
        part_ = {};
        findPart();
    }
    if (box_.state == Whole) {
        whole();
        return;
    }
    if (part_.frames) part_.show(world, part_.frames - 1);
    if (box_.state != Explodes) return;
    unlock(box_.room1, box_.colour1);
    unlock(box_.room2, box_.colour2);
    // The others move again as soon as the last picture of the film was shown, even while it fades.
    if (!world.films.on) {
        box_.state = Gone;
        world.paused = false;
    }
}

// ---- the crystal and its beam ----

class Lens : public Thing {
  public:
    Lens(World& w, Crystal& c);
    void run() override;
    Target aimedAt() override {
        return {{crystal_.x, crystal_.y, crystal_.z}, 0, open() ? &crystal_.life : nullptr, false};
    }
    Target hit() override {
        Target t = aimedAt();
        if (crystal_.broken) t.life = nullptr;
        return t;
    }

  private:
    enum What { CoverOpen, CoverClosed, OnlyBeam };
    static constexpr int ROOM = 43;  // where the crystal is; the beam goes through the room before it
    Crystal& crystal_;
    Part part_;
    bool open() const { return crystal_.part == CoverOpen && crystal_.beam == 1; }
};

Lens::Lens(World& w, Crystal& c) : Thing(w, CRYSTAL, 0), crystal_(c) {
    part_.find(w, 8);
    if (c.part == OnlyBeam && w.level.rooms[ROOM])
        if (const Crystal* real = std::get_if<Crystal>(&w.room(ROOM).objects[0].is)) c.beam = real->beam;
}

void Lens::run() {
    if (!stays(*this)) return;
    // The last three pictures are: the cover closed, the cover open, the crystal broken. The others are the beam.
    if (world.secondFile() ? crystal_.part == OnlyBeam : crystal_.beam == 0) {
        if (!part_.frames) return;
        part_.next(part_.frames - (crystal_.part == OnlyBeam ? 2 : 4));
        part_.show(world);
        return;
    }
    if (world.secondFile()) return;
    if (crystal_.part == CoverClosed) {
        part_.show(world, part_.frames - 3);
    } else if (crystal_.part == OnlyBeam || crystal_.broken) {
        part_.show(world, part_.frames - 1);
    } else if (crystal_.part == CoverOpen) {
        part_.show(world, part_.frames - 2);
        if (!(flags & HIT)) return;
        if (crystal_.life < 1) {
            crystal_.broken = 1;
            world.playFilms("r43exp.tab", {}, World::NO_FADE_OUT | World::KEEP_PALETTE);
        } else {
            flags ^= HIT;
        }
    }
}

// ---- rocks that fall when the soldier is dead ----

class Rocks : public Thing {
  public:
    Rocks(World& w, RockFall& r) : Thing(w, ROCK_FALL, 0), rocks_(r) {
        part_.find(w, r.part);
        if (r.state == Fall || r.state == Lie) {
            part_.frame = LAST;
            r.state = Lie;
        } else if (r.state == Gone) {
            flags |= DEAD;
        }
    }
    void run() override;
    Target aimedAt() override {
        return {{rocks_.x, rocks_.y, rocks_.z}, rocks_.radius, rocks_.state == Lie ? &rocks_.life : nullptr, true};
    }

  private:
    enum State { Hang, Fall, Lie, Gone };
    static constexpr int ROOM = 4, WAY = 2, LAST = 0x1f;  // WAY: the colour under them
    static constexpr Fix FULL = fix(10);
    RockFall& rocks_;
    Part part_;

    void setWay(int walkable) {
        if (world.level.rooms[ROOM]) world.room(ROOM).colours[WAY].walkable = walkable;
    }
    void hang();
    void lie();
    void breakUp();
};

void Rocks::hang() {
    for (const auto& a : world.actors())
        if (a && a->type == SOLDIER && a->flags & DEAD) {
            rocks_.state = Fall;
            setWay(0);
            world.sound(0x6a);
        }
    world.files.frame[0] = -1;
}

// They heal, and only a strong weapon can break them.
void Rocks::lie() {
    static constexpr Fix LEAST[3] = {fix(5), fix(3.5), fix(2)};
    const int weapon = world.player.weapon;
    if (weapon >= 0 && weapon < 3) rocks_.life = std::max(rocks_.life, LEAST[weapon]);
    rocks_.life = std::min(rocks_.life + 0x1333, FULL);
    part_.show(world, whole(add(FULL, -rocks_.life)) + LAST);
    if (!(flags & HIT)) return;
    if (rocks_.life < 1) breakUp();
    else flags ^= HIT;
}

void Rocks::breakUp() {
    flags |= DEAD;
    rocks_.state = Gone;
    world.paused = true;
    putPlayer(world, rocks_.afterX, rocks_.afterZ, rocks_.afterAngle);
    world.clearShots();
    while (Actor* soldier = world.find(SOLDIER)) {
        world.remove(*soldier);
        if (world.level.rooms[ROOM]) world.room(ROOM).objects[0].kind = Object::FREE;
    }
    World& w = world;
    world.playFilms(rocks_.film, [&w] { w.toSecondFile(); }, World::KEEP_PALETTE);
    setWay(1);
}

void Rocks::run() {
    if (!stays(*this)) return;
    switch (rocks_.state) {
        case Hang:
            hang();
            break;
        case Fall:
            if (++part_.frame == LAST) rocks_.state = Lie;
            part_.show(world);
            break;
        case Lie:
            lie();
            break;
        case Gone:
            part_.show(world, -1);
            break;
        default:
            break;
    }
}

// ---- things that can be picked up ----

class Loose : public Actor {
  public:
    Loose(World& w, Object& o);
    ~Loose() override {
        world.models.release(body_);
        if (arrow_) world.models.release(arrow_);
    }
    void run() override;

    // In the air
    bool flies = false;
    Vector speed;
    int age = 900;  // pictures since it lies there; after a minute an arrow shows it

  private:
    Object& object_;
    const int item_;
    Instance *body_ = nullptr, *arrow_ = nullptr;

    Instance* hand(const char* name);
    Vector fly();
    Vector lie();
    void showArrow(const Vector& at);
    void offer(Psaph& p);
    void say();
};

// One of the hands; all of them are parts of the same model.
Instance* Loose::hand(const char* name) {
    Instance* i = world.models.take(Models::Hands);
    if (const Node* n = i->part(name)) i->showOnly((int)(n - i->parts.data()));
    return i;
}

Loose::Loose(World& w, Object& o) : Actor(w, PICKUP, 0), object_(o), item_(o.as<Pickup>().item) {
    const Pickup& p = o.as<Pickup>();
    x = p.x;
    z = p.z;
    y = p.y;
    switch (1u << (item_ & 31)) {
        case CARTRIDGE_2: case CARTRIDGE_3: case CARTRIDGE_4: case CARTRIDGE_5: case CARTRIDGE_6:
            body_ = w.models.take(Models::Cartridges);
            break;
        case STAFF_HAND:
            body_ = hand("staff-hand");
            break;
        case SOLDIER_HAND: case ESCORT_HAND:
            body_ = hand("sold-hand");
            break;
        case CENTURIAN_HAND:
            body_ = hand("cent-hand");
            break;
        case LEADER_HAND:
            body_ = hand("bsel-hand");
            break;
        case MASTER_HAND:
            body_ = hand("dakm-hand");
            break;
        default:
            body_ = w.models.take(Models::AudioKey);
            break;
    }
    body_->root.matrix = {};
    body_->root.matrix.setPlace({x, y, z});
    w.models.show(*body_);
}

// Gives back where it is shown.
Vector Loose::fly() {
    Vector v{speed.x, speed.y - 0xb333, speed.z};
    Vector at{add(x, v.x), add(y, v.y), add(z, v.z)};
    const Fix ground = add(world.height(at.x, at.z), fix(8));
    if (at.y < ground) {
        v = {v.x / 2, -ONE - v.y, v.z / 2};
        if (v.y < 0) flies = false;
        soundAt(world, at.x, at.y, at.z, world.program.shortAt(DROP_SOUNDS + (uint32_t)(item_ * 2)),
                world.floorAt(at.x, at.z).surface);
    }
    if (world.floorAt(at.x, at.z).walkable) {
        if (!flies) at.y = ground;
        x = at.x;
        y = at.y;
        z = at.z;
    } else {
        // Back from a wall. For one picture it is shown where its height would be a place on the floor: a slip of the
        // original that can be seen.
        v.x = -v.x;
        v.z = -v.z;
        at.x = x;
        at.z = y;
        y = at.y;
    }
    speed = v;
    object_.as<Pickup>().x = x;
    object_.as<Pickup>().z = z;
    return at;
}

void Loose::showArrow(const Vector& at) {
    if (!arrow_) {
        arrow_ = world.models.take(Models::Arrow);
        world.models.show(*arrow_);
    }
    const Angle turn = (Angle)(age * 1000);
    Matrix& m = arrow_->root.matrix;
    m = {};
    for (int i = 0; i < 3; i++) m.m[i][i] = 0x1999;
    m.turnYLast(turn);
    m.setPlace({at.x, add(at.y, sine(turn) * 20 + fix(50)), at.z});
}

Vector Loose::lie() {
    if (age++ >= 900) showArrow({x, y, z});
    const Angle turn = (Angle)(age * 1000);
    y = add(world.height(x, z), fix(8));
    if (1u << (item_ & 31) == CENTURIAN_HAND && world.secondFile()) {
        y = add(y, sine(turn) * 5);  // floats
    } else {
        const Fix size = mul(cosine(turn), 1u << (item_ & 31) == LEADER_HAND ? 0xccc : 0x666) + ONE;
        Matrix& m = body_->root.matrix;
        m = {};
        for (int i = 0; i < 3; i++) m.m[i][i] = size;
    }
    return {x, y, z};
}

void Loose::say() {
    switch (1u << (item_ & 31)) {
        case AUDIO_KEY:
            world.sound(0x98);
            break;
        case CARTRIDGE_2: case CARTRIDGE_4: case CARTRIDGE_6:
            world.sound(0xb1);
            break;
        case CARTRIDGE_3: case CARTRIDGE_5:
            world.sound(0xb2);
            break;
        case STAFF_HAND:
            world.sound(0x91);
            break;
        case SOLDIER_HAND: case ESCORT_HAND:
            world.sound(0xaa);
            break;
        case CENTURIAN_HAND:
            world.sound(0xab);
            break;
        case LEADER_HAND:
            world.sound(0xac);
            break;
        default:
            break;
    }
}

void Loose::offer(Psaph& p) {
    if (p.canReach()) {
        const Way to = way(p.x, p.z, x, z);
        const int turn = turnBetween(to.yaw, p.yaw);
        const Fix above = add(p.y, -y);
        if (to.distance < fix(40) && above < fix(25) && above > fix(-25) && turn < 0x2666 && turn > -0x2666) p.reach();
    }
    if (!p.takes()) return;
    world.player.items |= 1u << (item_ & 31);
    say();
    object_.kind = Object::FREE;
    world.remove(*this);
}

void Loose::run() {
    if (!stays(*this) || world.paused) return;
    body_->root.matrix.setPlace(flies ? fly() : lie());
    offer(player(world));
}

// ---- a vat ----

class Vat : public Actor {
  public:
    Vat(World& w, Liquid& l) : Actor(w, LIQUID, 0), liquid_(l) {}
    void run() override;

  private:
    enum State { Guarded, Empty, Full };
    static constexpr int ROOM = 16, MIXER = 14;  // MIXER: the room above, where it is filled
    Liquid& liquid_;
    void guardDead(Actor& guard);
};

// He falls into the vat, and his hand lies on its ground.
void Vat::guardDead(Actor& guard) {
    liquid_.state = Empty;
    World& w = world;
    world.playFilms("r16cent.tab", [&w] { w.toSecondFile(); }, World::KEEP_PALETTE);
    world.clearShots();
    world.remove(guard);
    world.room().objects[0].kind = Object::FREE;
    if (world.level.rooms[MIXER]) {
        world.room(MIXER).variant = 1;
        world.room(MIXER).colours[1].walkable = 1;
    }
    for (Object& o : world.room().objects)
        if (o.kind == Object::FREE) {
            o.kind = Object::PICKUP;
            o.is = Pickup{8, 0x7bcccc, 0x1a26666, 0};
            world.add<Loose>(o);
            return;
        }
}

void Vat::run() {
    if (!awake() || room != ROOM) return;
    Colour& ground = world.room().colours[2];
    switch (liquid_.state) {
        case Guarded:
            for (const auto& a : world.actors())
                if (a && a->type == CENTURIAN && a->flags & DEAD) guardDead(*a);
            break;
        case Empty:
            world.files.frame[5] = 0;
            ground.height = fix(100);
            break;
        case Full:
            world.files.frame[5] = 1;
            ground.height = fix(295);
            break;
        default:
            break;
    }
}

// ---- the eight regulators of the reactor ----

class Valve : public Thing {
  public:
    Valve(World& w, Regulator& r);
    ~Valve() override { world.stopSound(sound_); }
    void run() override;
    Target aimedAt() override {
        return {{regulator_.x, regulator_.y, regulator_.z}, 0, regulator_.state == Whole ? &regulator_.life : nullptr,
                false};
    }

  private:
    enum State { Whole, Explodes, Burns };
    static constexpr int LIFT = 40, MINESHAFT = 56, DOOR = 4;  // rooms, and the colour of the door in both
    Regulator& regulator_;
    Part fire_, lamp_;
    World::Sound sound_;

    void explode();
    void burn() {
        world.sound(0x68, nullptr, 0, &sound_, true);
        world.changeReactorSound();
    }
    // After a film.
    static void burnOn(World& w, World::Then then) {
        if (Actor* a = w.find(REGULATOR)) static_cast<Valve*>(a)->burn();
        w.fadeIn(then);
    }
};

Valve::Valve(World& w, Regulator& r) : Thing(w, REGULATOR, 0), regulator_(r) {
    fire_.find(w, 8);
    lamp_.find(w, 6);
    lamp_.frame = lamp_.frames ? 4 : 0;
    if (r.state == Explodes || r.state == Burns) {
        w.sound(0x68, nullptr, 0, &sound_, true);
        fire_.frame = fire_.frames - 1;
        r.state = Burns;
    }
}

void Valve::explode() {
    if (fire_.frame < fire_.frames - 1) {
        fire_.frame++;
        return;
    }
    regulator_.state = Burns;
    World& w = world;
    switch (world.regulatorsDone()) {
        case 1:
            world.playFilms("reactor1.tab", [&w] { burnOn(w, {}); }, World::HOLD_SOUNDS);
            if (world.level.rooms[LIFT]) world.room(LIFT).colours[DOOR].state = 5;
            break;
        case REGULATORS:
            world.playFilms("reactor2.tab", [&w] { burnOn(w, [&w] { w.sound(0xa8); }); }, World::HOLD_SOUNDS);
            break;
        default:
            burn();
            break;
    }
}

void Valve::run() {
    if (!awake()) return;
    if (world.regulatorsDone() == REGULATORS && world.level.rooms[MINESHAFT]) {
        Colour& door = world.room(MINESHAFT).colours[DOOR];
        if (door.state == 5) door.state = 0;
    }
    switch (regulator_.state) {
        case Whole:
            if (flags & HIT) {
                if (regulator_.life < 1) {
                    regulator_.state = Explodes;
                    const Fix floor = world.height(regulator_.x, regulator_.z);
                    soundAt(world, regulator_.x, floor, regulator_.z, 0x69, 0, &sound_);
                } else {
                    flags ^= HIT;
                }
            }
            fire_.frame = 0;
            break;
        case Explodes:
            explode();
            break;
        case Burns:
            fire_.frame = fire_.frames - 1;
            if (lamp_.frames) lamp_.next(lamp_.frames - 1);
            break;
        default:
            break;
    }
    fire_.show(world);
    lamp_.show(world);
}

// ---- a pool of slime that keeps the rays off ----

class Pool : public Actor {
  public:
    Pool(World& w, Slime& s) : Actor(w, SLIME, 0), slime_(s) {}
    void run() override {
        if (!stays(*this) || world.paused || world.player.items & SLIME_COAT) return;
        Psaph& p = player(world);
        if (p.canReach())
            for (const auto& s : slime_.spot)
                if (way(p.x, p.z, s.x, s.z).distance < fix(150)) p.reach();
        if (!p.takes()) return;
        world.player.items |= SLIME_COAT;
        world.playFilms("slimeon.tab", {}, World::NO_FADE_OUT | World::KEEP_PALETTE);
    }

  private:
    Slime& slime_;
};

// ---- alarms ----

class Siren : public Actor {
  public:
    Siren(World& w, Alarm& a);
    ~Siren() override { world.stopSound(sound_); }
    void run() override;

  private:
    static constexpr int GENERATOR = 10, SECURITY = 17;  // rooms where the lamp is not a part of the picture
    Alarm& alarm_;
    Part lamp_;
    bool on_ = false;
    World::Sound sound_;

    bool hasLamp() const { return room != GENERATOR && room != SECURITY; }
    void start() {
        on_ = true;
        world.sound(0x67, nullptr, 0, &sound_, true);
    }
    const DestructBox* box() const;
    static bool works(const DestructBox& b) { return b.state == 0 || b.state == 3; }
};

// The box that switches it off, in another room.
const DestructBox* Siren::box() const {
    if (alarm_.room < 0 || alarm_.room >= Level::ROOMS || !world.level.rooms[(size_t)alarm_.room]) return nullptr;
    for (const Object& o : world.room(alarm_.room).objects)
        if (o.kind == Object::DESTRUCT_BOX) return std::get_if<DestructBox>(&o.is);
    return nullptr;
}

Siren::Siren(World& w, Alarm& a) : Actor(w, ALARM, 0), alarm_(a) {
    if (hasLamp()) lamp_.find(w, 6);
    if (room == GENERATOR) {
        if (w.secondFile()) start();
    } else if (const DestructBox* b = box(); b && works(*b)) {
        start();
    }
}

void Siren::run() {
    if (!awake()) return;
    if (on_) {
        if (++lamp_.frame == lamp_.frames) lamp_.frame = 0;
    } else {
        lamp_.frame = 5;
        if (room == GENERATOR && world.secondFile()) start();
    }
    if (hasLamp()) lamp_.show(world);
    if (room == GENERATOR) return;
    if (const DestructBox* b = box()) {
        on_ = works(*b);
        if (!on_) world.stopSound(sound_);
    }
}

// ---- terminals ----

class TerminalUse : public Actor {
  public:
    TerminalUse(World& w, TerminalSpot& t) : Actor(w, TERMINAL, 0), spot_(t) {}
    void run() override {
        if (!stays(*this) || world.paused) return;
        const Actor* p = world.psaph();
        if (way(spot_.x, spot_.z, p->x, p->z).distance >= add(p->radius, spot_.range)) return;
        if (!world.key(USE) || world.audioKey->on) return;
        World& w = world;
        world.fadeOut([&w] { w.terminal = true; }, false);
        world.paused = true;
    }

  private:
    TerminalSpot& spot_;
};

// Three switches that go out again; all of them have to be lit at the same time.
class Switches : public Actor {
  public:
    Switches(World& w, Object& o) : Actor(w, TIME_TERMINAL, 0), times_(o.as<TimeTerminal>()) {
        static constexpr int KINDS[3] = {0xe, 0xd, 0xf};
        for (size_t i = 0; i < 3; i++) lamps_[i].slot = w.files.slotOfKind(KINDS[i]);
    }
    void run() override;

  private:
    static constexpr int ROOM = 48, TRAIN_ROOM = 56;
    TimeTerminal& times_;
    struct Lamp {
        int slot = -1;
        int left = 0, period = 0;  // pictures; the period gets shorter with each blink
        World::Sound sound;
    } lamps_[3];

    void beep(size_t i) {
        const auto& s = times_.spot[i];
        soundAt(world, s.x, world.height(s.x, s.z), s.z, 0x73, 0, &lamps_[i].sound);
    }
    void press();
    void blink(size_t i);
    void allLit();
};

void Switches::press() {
    const Actor* p = world.psaph();
    for (size_t i = 0; i < 3; i++) {
        const auto& s = times_.spot[i];
        if (way(s.x, s.z, p->x, p->z).distance >= add(p->radius, s.radius) || !world.key(USE)) continue;
        lamps_[i].left = lamps_[i].period = 17;
        beep(i);
    }
}

void Switches::blink(size_t i) {
    Lamp& l = lamps_[i];
    if (l.slot >= 0) world.files.frame[l.slot] = l.left != 0;
    if (l.left) {
        l.left--;
        return;
    }
    if (l.period) {
        l.period--;
        beep(i);
    }
    l.left = l.period;
}

void Switches::allLit() {
    World& w = world;
    world.playFilms("r48exp.tab", [&w] { w.toSecondFile(); }, World::NO_SKIP | World::KEEP_PALETTE);
    if (world.level.rooms[ROOM]) world.room(ROOM).objects[0].kind = Object::FREE;
    if (world.level.rooms[TRAIN_ROOM]) world.room(TRAIN_ROOM).variant = 1;
    world.player.x = times_.afterX;
    world.player.z = times_.afterZ;
    world.player.angle = times_.afterAngle;
    world.player.placed = 1;
    world.remove(*this);
}

void Switches::run() {
    if (!stays(*this) || world.paused) return;
    press();
    for (size_t i = 0; i < 3; i++) blink(i);
    if (lamps_[0].period && lamps_[1].period && lamps_[2].period) allLit();
}

// ---- pods with a globe that heals ----

// What a globe leaves with the player.
class Healing : public Actor {
  public:
    Healing(World& w, Fix all, Fix rate) : Actor(w, HEAL, 0), left_(all), rate_(rate) {}
    void run() override {
        Actor* p = world.psaph();
        if (world.paused || room != world.roomNumber) {
            p->life = add(p->life, left_);
            world.remove(*this);
            return;
        }
        p->life = add(p->life, rate_);
        left_ -= rate_;
        if (left_ < 1) world.remove(*this);
    }

  private:
    Fix left_, rate_;
};

class Globe : public Actor {
  public:
    Globe(World& w, const WallPod& pod) : Actor(w, GLOBE, 0), purple_(pod.kind == 1) {
        x = pod.x;
        z = pod.z;
        y = pod.y;
        yaw = (Angle)pod.angle;
        body_ = w.models.take(purple_ ? Models::PurpleGlobe : Models::GoldGlobe);
        body_->start(0);
        w.models.show(*body_);
    }
    ~Globe() override { world.models.release(body_); }
    void run() override;

  private:
    enum State { Jumps, Rolls, Lies, Sinks };
    const bool purple_;
    Instance* body_;
    State state_ = Jumps;
    Fix speed_ = ONE, rises_ = 0;
    int left_ = 0;

    bool move();
    void go() {
        x = add(x, mul(sine(yaw), speed_));
        z = add(z, -mul(cosine(yaw), speed_));
    }
    void taken(Psaph& p);
};

// False when it is gone.
bool Globe::move() {
    constexpr Fix SLOWER = 0xccc;
    const Fix ground = add(world.height(x, z), fix(4));
    switch (state_) {
        case Jumps:
            if (ground <= y) {
                if (rises_ > fix(-10)) rises_ -= 0x14ccc;
                y = add(y, rises_);
                if (y < ground) {
                    y = ground;
                    rises_ = -0x13333 - rises_;
                    speed_ -= SLOWER;
                    if (rises_ < 1) state_ = Rolls;
                }
            }
            go();
            break;
        case Rolls:
            y = ground;
            speed_ -= SLOWER;
            go();
            if (speed_ < 1) {
                state_ = Lies;
                left_ = 75;
            }
            break;
        case Lies:
            if (left_-- == 0) {
                state_ = Sinks;
                left_ = 30;
            }
            break;
        case Sinks:
            y -= ONE / 2;
            if (left_-- == 0) return false;
            break;
    }
    return true;
}

void Globe::taken(Psaph& p) {
    const size_t place = world.placeOf(*this);
    world.remove(*this);
    world.addFrom<Healing>(place, purple_ ? fix(50) : fix(10), purple_ ? 0x1aaaa : 0x5555);
    Node* light = world.effect(purple_ ? Models::PurpleHeal : Models::GoldHeal, 0);
    if (light) {
        light->matrix.setPlace({0, fix(37.5), 0});  // seen from his feet
        for (Instance* i : world.models.shown())
            if (&i->root == light) {
                world.models.showOn(*i, *p.body);
                break;
            }
    }
    world.sound(0x66, light);
    if (world.random() % 5 == 0) world.sound(0x8f);
}

void Globe::run() {
    if (!awake()) return;
    if (!move()) {
        world.remove(*this);
        return;
    }
    body_->step();
    body_->root.matrix = Matrix::turnedY(0);
    body_->root.matrix.setPlace({x, y, z});
    Psaph& p = player(world);
    if (way(x, z, p.x, p.z).distance < add(p.radius, fix(3))) taken(p);
}

class Pod : public Thing {
  public:
    Pod(World& w, WallPod& p) : Thing(w, WALL_POD, KNOWN), pod_(p), body_(w.models.take(Models::Pod)) {
        body_->start(p.state == Closed ? 1 : p.state == Open ? 2 : 0);
        w.models.show(*body_);
    }
    ~Pod() override { world.models.release(body_); }
    void run() override;
    Target aimedAt() override {
        return {{pod_.x, pod_.y, pod_.z}, fix(2), pod_.state == Closed ? &pod_.life : nullptr, true};
    }

  private:
    enum State { Closed, Open, Opens };
    WallPod& pod_;
    Instance* body_;
    void next();
};

// Only at the end of its animation it feels that it was hit.
void Pod::next() {
    switch (pod_.state) {
        case Closed:
            body_->start(1);
            if (!(flags & HIT)) break;
            if (pod_.life < 1) {
                pod_.state = Opens;
                body_->start(0);
                effectAt(world, Models::Explode, {pod_.x, pod_.y, pod_.z});
                world.addFrom<Globe>(world.placeOf(*this), pod_);
            } else {
                flags ^= HIT;
            }
            break;
        case Open:
            body_->start(2);
            break;
        case Opens:
            body_->start(2);
            pod_.state = Open;
            break;
        default:
            break;
    }
}

void Pod::run() {
    if (!awake()) return;
    if (body_->atEnd()) next();
    body_->step();
    body_->root.matrix = Matrix::turnedY((Angle)~((Angle)pod_.angle + TURN_HALF));
    body_->root.matrix.setPlace({pod_.x, pod_.y, pod_.z});
}

// ---- mines in the floor ----

class Trap : public Actor {
  public:
    Trap(World& w, Object& o)
        : Actor(w, MINE, KNOWN), object_(o), mine_(o.as<FloorMine>()), body_(w.models.take(Models::Mines)) {
        body_->start(mine_.state == 1 ? 1 : 0);
        w.models.show(*body_);
    }
    ~Trap() override { world.models.release(body_); }  // the sound of the explosion goes on
    void run() override;

  private:
    Object& object_;
    FloorMine& mine_;
    Instance* body_;
    World::Sound sound_;
    void explode(Psaph& p);
};

void Trap::explode(Psaph& p) {
    object_.kind = Object::FREE;
    world.sound(0x1e, &body_->root, 0, &sound_);
    effectAt(world, Models::ExplodeTop, {mine_.x, add(world.height(mine_.x, mine_.z), ONE), mine_.z});
    world.remove(*this);
    if (way(mine_.x, mine_.z, p.x, p.z).distance >= mine_.reach) return;
    p.flags |= (uint16_t)(World::sideOf(p.x, p.z, mine_.x, mine_.z, p.yaw) << 4 | HIT);  // THROWN_ from HIT_
    p.life = add(p.life, -mine_.harm);
}

void Trap::run() {
    if (!awake()) return;
    Psaph& p = player(world);
    if (mine_.state == 0 && way(mine_.x, mine_.z, p.x, p.z).distance < mine_.trigger) {
        mine_.state = 1;
        body_->start(1);
    }
    if (mine_.state == 1) {
        mine_.fuse -= ONE;
        if (mine_.fuse < 0) {
            explode(p);
            return;
        }
        if (mine_.fuse % fix(5) == 0 || mine_.fuse < fix(7)) world.sound(0x3a, &body_->root, 0, &sound_);
    }
    if (body_->atEnd() && (mine_.state == 0 || mine_.state == 1)) body_->start(mine_.state);
    body_->step();
    body_->root.matrix = Matrix::turnedY(0);
    body_->root.matrix.setPlace({mine_.x, add(world.height(mine_.x, mine_.z), ONE), mine_.z});
}

}  // namespace

// The film of a drowning, which each of the three rooms has its own of.
void Pane::run() {
    if (!stays(*this) || !(flags & HIT) || window.life >= 1) return;
    const char* film = room == 3 ? "r3drown.tab" : room == 7 ? "r7drown.tab" : room == 10 ? "r10drown.tab" : nullptr;
    if (!film) return;
    World& w = world;
    world.playFilms(film, [&w] { playerDead(w); }, room == 7 ? World::KEEP_PALETTE : 0);
    world.remove(*this);
}

void dropPickup(World& w, int item, const Node& from, Fix x, Fix z) {
    const Vector at = ModelStore::toWorld(from).place();
    Object* object = nullptr;
    for (Object& o : w.room().objects)
        if (!object && o.kind == Object::FREE) object = &o;
    if (!object) return;
    const bool inWall = !w.floorAt(at.x, at.z).walkable;
    const Vector away = inWall ? Vector{add(x, -at.x), 0, add(z, -at.z)} : Vector{add(at.x, -x), 0, add(at.z, -z)};
    object->kind = Object::PICKUP;
    object->is = inWall ? Pickup{item, x, z, at.y} : Pickup{item, at.x, at.z, at.y};
    if (item > 5 && item < 11) effectAt(w, Models::Explode, at);
    Loose* i = w.add<Loose>(*object);

    const Fix distance = length(away.x, away.y, away.z);
    Vector direction{0x7fff, 0, 0};
    if (distance >= 3) {
        const Fix one = divide(ONE, distance);
        direction = {mul(away.x, one), 0, mul(away.z, one)};
    }
    if (item == 9) {
        i->speed = {mul(direction.x, fix(5)), fix(5), mul(direction.z, fix(5))};
        w.sound(0xa1);
    } else {
        i->speed = {mul(direction.x, fix(3)), 0, mul(direction.z, fix(3))};
    }
    i->flies = true;
    i->age = 0;
}

int World::regulatorsDone() const {
    int n = 0;
    for (int i = 0; i < REGULATORS; i++) {
        const int number = program.at(REGULATOR_ROOMS, i);
        if (number < 0 || number >= Level::ROOMS || !level.rooms[(size_t)number]) continue;
        const Regulator* r = std::get_if<Regulator>(&level.rooms[(size_t)number]->objects[0].is);
        if (r && r->state) n++;
    }
    return n;
}

void makeThing(World& w, Object& o) {
    switch (o.kind) {
        case Object::FAN: w.add<Blower>(o); break;
        case Object::SCAN_GUN: makeScanGun(w, o.as<ScanGun>()); break;
        case Object::BEAM_GUN: makeBeamGun(w, o.as<BeamGun>()); break;
        case Object::HURT_BOX: w.add<Hurter>(o.as<HurtBox>()); break;
        case Object::DESTRUCT_BOX: w.add<Destructible>(o.as<DestructBox>()); break;
        case Object::INTRUDER_ALARM: w.add<Siren>(o.as<Alarm>()); break;
        case Object::TERMINAL: w.add<TerminalUse>(o.as<TerminalSpot>()); break;
        case Object::CRYSTAL: w.add<Lens>(o.as<Crystal>()); break;
        case Object::TIME_TERMINAL: w.add<Switches>(o); break;
        case Object::WALL_POD: w.add<Pod>(o.as<WallPod>()); break;
        case Object::PICKUP: w.add<Loose>(o); break;
        case Object::ROCK_FALL: w.add<Rocks>(o.as<RockFall>()); break;
        case Object::LIQUID: w.add<Vat>(o.as<Liquid>()); break;
        case Object::TEMP_REG: w.add<Valve>(o.as<Regulator>()); break;
        case Object::SLIME: w.add<Pool>(o.as<Slime>()); break;
        case Object::MINE: w.add<Trap>(o); break;
        case Object::WINDOW: w.add<Pane>(o.as<Window>()); break;
        default: break;
    }
}

}  // namespace foot
