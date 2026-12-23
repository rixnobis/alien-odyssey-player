#include "player.h"

#include <algorithm>

#include "audiokey.h"
#include "panel.h"
#include "weapons.h"

namespace foot {

namespace {

// Where the program keeps its lists.
constexpr uint32_t NEXT = 0xbbec0, ANIMATIONS = 0xbc334;  // see entry()
constexpr int POSTURES = 0x26, ENTRY = 7;
constexpr uint32_t REACTIONS[8] = {0xbc0fa, 0xbc120, 0xbc146, 0xbc16c, 0xbc192, 0xbc1b8, 0xbc1de, 0xbc204};
constexpr uint32_t IDLE_FIRST = 0xbc9e1, IDLE_FIRST_ARMED = 0xbc9e5, IDLE = 0xbcad9, IDLE_ARMED = 0xbcb15;
constexpr int IDLES = 15, IDLES_ARMED = 14;
constexpr uint32_t SUIT = 0xbb209;  // {material, picture, picture when covered with slime}, six times

constexpr Fix FULL = fix(50);
constexpr int TURN = 0x800;  // for each picture

enum Wish {
    Stand = 0, Walk, Back, RunOn, Crouch, Shoot, Creep, CreepBack, StepLeft, StepRight, Leap, Gun, Take,
    HitFront = 0xf, HitBack, HitLeft, HitRight, ThrownFront, ThrownBack, ThrownLeft, ThrownRight, TurnLeft, TurnRight,
    Fall, Dead, RollLeft, RollRight
};
enum Trait : unsigned { CROUCHED = 1, ARMED = 2, TURNING = 4 };

}  // namespace

Psaph::Psaph(World& w) : Actor(w, PSAPH, PUSHED | KNOWN) {
    const Player& p = w.player;
    x = p.x;
    z = p.z;
    y = p.y ? p.y : w.room(p.room).colours[(size_t)w.colourAt(x, z)].height;
    yaw = lastYaw_ = (Angle)p.angle;
    radius = fix(10);
    animation = p.animation ? (uint8_t)p.animation : 0x7c;
    life = lastLife_ = p.life;
    body = w.models.take(Models::Psaph);
    setWeapon(w, p.weapon);
    body->start(animation);
    w.models.show(*body);
    gun_ = body->part("gunflare");
    head_ = body->part("m-head");
    w.view = p.view;
    w.camera = w.files.cameras[(size_t)std::clamp(p.view, 0, RoomFiles::VIEWS - 1)];
}

Psaph::~Psaph() { world.models.release(body); }

// Seven bytes for each animation: the posture after it, the wish it fulfils, traits, and two sounds.
int Psaph::entry(int offset) const { return world.program.byteAt(ANIMATIONS + (uint32_t)(animation * ENTRY + offset)); }
unsigned Psaph::traits() const { return (unsigned)entry(2); }

bool Psaph::canReach() const { return traits() & CROUCHED; }
void Psaph::reach() { wish = Take; }
bool Psaph::armed() const { return traits() & ARMED; }
bool Psaph::changesGun() const { return entry(1) == Gun; }
bool Psaph::takes() const { return entry(1) == Take && events & TAKE; }

void Psaph::start(int number) {
    animation = number;
    body->start(number);
}

void Psaph::startWished() { start(world.program.byteAt(NEXT + (uint32_t)(posture + wish * POSTURES))); }

// A lift takes him along; the bridge of one room does only while it moves. A quirk of the original: what it looks at
// there is something else in the doors and the lava, but not 0 either, so those have him on their floor at once.
bool Psaph::pulls(const Colour& c) const {
    if (world.level.name != Level::Armoury || world.roomNumber != 21) return c.kind == Colour::Lift;
    if (c.kind == Colour::Lift) return c.state != 0;
    if (c.kind == Colour::Door) return (c.z >> 8 & 0xff) != 0;
    return c.kind == Colour::DeadlyColour && c.film.size() > 10;
}

void Psaph::run() {
    if (world.unhurt || world.healed) life = FULL;
    world.healed = false;
    if (life > 0) {
        if (life > FULL) life = FULL;
        world.panel->life = std::max((int)((int64_t)life * 2 / ONE), 1);
        world.player.life = life;
    } else {
        world.panel->life = 0;
        world.player.life = 0;
    }
    if (world.paused || !passEvents()) return;
    takeEntry();

    const Fix fromX = x, fromZ = z;
    flags &= ~LOW;
    const bool low = world.lowCeiling(x, z, 0);
    if (world.height(x, z) + fix(50) < y) {
        flags |= FALLS;
        wish = Fall;
    }
    if (life < 1 && !(flags & DEAD)) flags |= HIT | THROWN_FRONT;
    if (flags & HIT) react();
    else choose(low);

    if (body->atEnd() || (wish && idling_)) finish();

    const Step s = body->step();
    events = s.events;
    if (traits() & CROUCHED) flags |= LOW;
    auto fire = [&] {
        shoot(world, *this, *gun_, yaw);
        world.sound(world.player.weapon + 0x13, gun_, 0, &shotSound_);
    };
    if (events & SHOOT) fire();
    if (events & SHOOT_2) {
        if (world.key(FIRE)) fire();
        else gun_->shown = false;
    }

    // He turns around the foot that is on the ground.
    auto turned = [](Angle a) { return Matrix::turnedY((Angle)~(a + TURN_HALF)); };
    const Vector foot{-s.aroundX, 0, -s.aroundZ};
    const Vector step = turned(yaw).apply({s.x, 0, s.z}), now = turned(yaw).apply(foot), was = turned(lastYaw_).apply(foot);
    x = add(x, step.x + now.x - was.x + pushX);
    z = add(z, step.z + now.z - was.z + pushZ);
    pushX = pushZ = 0;
    lastYaw_ = yaw;
    const Going g = world.slide(this, fromX, fromZ, y, x, z, radius, flags);
    x = g.x;
    z = g.z;

    const int colour = world.colourAt(x, z);
    Colour& c = world.room().colours[(size_t)colour];
    surface = c.surface;
    if (events & LEFT_FOOT) world.sound(0xc, &body->root, surface, &stepSound_);
    if (events & RIGHT_FOOT) world.sound(0xd, &body->root, surface, &stepSound_);
    if (events & SOUND_A)
        world.sound(world.program.shortAt(ANIMATIONS + (uint32_t)(animation * ENTRY + 3)), &body->root, surface, &stepSound_);
    if (events & SOUND_B)
        world.sound(world.program.shortAt(ANIMATIONS + (uint32_t)(animation * ENTRY + 5)), &body->root, surface, &stepSound_);

    if (pulls(c)) y = c.height;
    if (c.height < y) fall(colour);
    else {
        y = c.height;
        falling_ = 0;
        if (!(events & IN_THE_AIR) || c.kind == Colour::Lift) {
            c.stoodOn = true;
            standsOn = colour;
        }
        if (flags & FALLS && c.kind != Colour::Chasm) land(colour);
    }
    world.lookFrom(world.files.viewsFor(x, z));
    rest();
}

bool Psaph::passEvents() {
    Player& p = world.player;
    if (p.time > 0) p.time--;
    if (p.time == 0) {
        world.paused = true;
        world.fadeOut([&w = world] { playerDead(w); }, true);
        return false;
    }
    if (world.toPrison) {
        world.toPrison = false;
        world.playFilms("prison1.tab", [&w = world] {
            w.playFilms("prison2.tab", [&w] {
                w.player.room = 76;
                w.player.x = (Fix)0xfd926e15;
                w.player.z = 0xc1999;
                w.player.y = 0;
                w.player.angle = TURN_QUARTER;
                w.player.placed = 2;
                w.cameFrom = w.roomNumber;
                w.enterRoom(w.player.room);
                w.paused = false;
            }, 0);
            w.paused = true;
        }, World::NO_FADE_OUT);
        return false;
    }
    if (p.items & SLIME_COAT && !world.blueSuit) suitOn(world);
    if (!(p.items & SLIME_COAT) && world.blueSuit) suitOff(world);
    if (p.room != world.roomNumber) {
        p.placed = 2;
        world.fadeOut([&w = world] {
            w.cameFrom = w.roomNumber;
            w.enterRoom(w.player.room);
            w.paused = false;
        }, true);
        world.paused = true;
        return false;
    }
    return true;
}

void Psaph::takeEntry() {
    Player& p = world.player;
    if (!p.placed) return;
    if (p.x) x = p.x;
    if (p.z) z = p.z;
    y = p.y ? p.y : world.height(x, z);
    if ((Angle)p.angle != 0xffff) yaw = (Angle)p.angle;
    if (p.placed == 1) {
        wish = Crouch;
        posture = traits() & ARMED ? 0xf : 0xe;
        startWished();
    }
    p.placed = 0;
}

void Psaph::react() {
    idling_ = false;
    idle_ = 0;
    bool shows = true;
    if (flags & BY_SHOT) {
        flags &= ~BY_SHOT;
        auto crossed = [&](Fix at) { return life < at && lastLife_ >= at; };
        shows = crossed(fix(12.5)) || crossed(fix(25)) || crossed(fix(37.5)) || crossed(0);
    }
    static constexpr struct {
        unsigned flag;
        int table;
        bool always;
    } HITS[8] = {{THROWN_FRONT, 4, true}, {THROWN_BACK, 5, true}, {THROWN_LEFT, 6, true}, {THROWN_RIGHT, 7, true},
                 {HIT_FRONT, 0, false}, {HIT_BACK, 1, false}, {HIT_LEFT, 2, false}, {HIT_RIGHT, 3, false}};
    for (const auto& h : HITS) {
        if (!(flags & h.flag)) continue;
        if (!(flags & REACTS) && (h.always || shows)) {
            start(world.program.byteAt(REACTIONS[h.table] + (uint32_t)posture));
            flags |= REACTS;
        }
        flags &= (uint16_t)~h.flag;
    }
    flags &= ~HIT;
}

void Psaph::choose(bool low) {
    AudioKey& music = *world.audioKey;
    if (!(flags & (FALLS | DEAD)) && !music.on) {
        if (wish != Take) {
            bool busy = false;
            auto want = [&](int w) {
                wish = w;
                busy = true;
            };
            const bool crouched = world.key(CROUCH) || low;
            wish = crouched ? Crouch : Stand;
            if (world.key(FIRE) && traits() & ARMED) want(Shoot);
            if (world.key(FORWARD)) want(!low && world.key(RUN) ? RunOn : crouched ? Creep : Walk);
            if (world.key(BACK)) want(crouched ? CreepBack : Back);
            if (world.key(DRAW_GUN)) want(Gun);
            if (world.key(JUMP) && !low) want(Leap);
            if (!low && world.key(SIDESTEP)) {
                const bool roll = world.key(RUN);
                if (world.key(LEFT)) want(roll ? RollLeft : StepLeft);
                if (world.key(RIGHT)) want(roll ? RollRight : StepRight);
            } else if (!busy && !low && !(traits() & CROUCHED)) {
                if (world.key(LEFT)) {
                    want(TurnLeft);
                    if (traits() & TURNING) yaw -= TURN;
                }
                if (world.key(RIGHT)) {
                    want(TurnRight);
                    if (traits() & TURNING) yaw += TURN;
                }
            } else {
                if (world.key(LEFT)) yaw -= TURN;
                if (world.key(RIGHT)) yaw += TURN;
            }
        }
        music.hum();
        if (world.player.items & AUDIO_KEY && world.key(KEY_AUDIO) && !music.held) {
            wish = low ? Crouch : Stand;
            music.open();
        } else if (!world.key(KEY_AUDIO)) {
            music.held = false;
        }
    }
    if (flags & FALLS) wish = Fall;
}

void Psaph::die() {
    wish = Dead;
    flags |= DEAD;
    world.fadeOut([&w = world] { playerDead(w); }, true);
}

void Psaph::finish() {
    if (wish && idling_) {
        idling_ = false;
        idle_ = 0;
    }
    posture = entry(0);
    const int done = entry(1);
    if (done >= HitFront && done <= ThrownRight) {
        const bool thrown = done >= ThrownFront;
        // The hits are drawn as seen by the one who shot, so he has to be turned at their end.
        const int turn = done == HitLeft || done == ThrownLeft ? -TURN_QUARTER
                         : done == HitRight || done == ThrownRight ? TURN_QUARTER
                         : done == ThrownBack ? TURN_HALF : 0;
        if (thrown || !(traits() & CROUCHED)) yaw = (Angle)(yaw + turn);
        if (thrown && life < 1) {
            die();
        } else {
            idling_ = false;
            idle_ = 0;
            flags &= ~REACTS;
        }
    }
    if (done == wish) {
        switch (posture) {
            case 0: case 1:
                idling_ = true;
                wish = Stand;
                break;
            case 0xe: case 0xf: case 0x11:
                wish = Crouch;
                idling_ = false;
                break;
            case 0x14: case 0x15:
                wish = world.key(LEFT) ? TurnLeft : Stand;
                idling_ = false;
                break;
            case 0x16: case 0x17:
                wish = world.key(RIGHT) ? TurnRight : Stand;
                idling_ = false;
                break;
            case 0x24: case 0x25:
                wish = Dead;
                posture = traits() & ARMED ? 1 : 0;
                break;
            default:
                if (posture < 0x14) {
                    wish = Stand;
                    idling_ = false;
                }
                break;
        }
    }
    if (posture <= 1 && idling_) idle();
    else startWished();
}

// Small movements while nobody presses a key: lines of {animation, how often}, ended by 0.
void Psaph::idle() {
    const Program& p = world.program;
    const bool armed = traits() & ARMED;
    if (!idle_) {
        idle_ = armed ? IDLE_FIRST_ARMED : IDLE_FIRST;
        idleLeft_ = p.byteAt(idle_ + 1);
    }
    int next = p.byteAt(idle_);
    if (next == 0) {
        const int n = world.random() % (armed ? IDLES_ARMED : IDLES);
        idle_ = (uint32_t)p.at(armed ? IDLE_ARMED : IDLE, n);
        next = p.byteAt(idle_);
        idleLeft_ = p.byteAt(idle_ + 1);
    }
    idleLeft_ = (idleLeft_ - 1) & 0xff;
    if (idleLeft_ == 0) {
        idle_ += 2;
        idleLeft_ = p.byteAt(idle_ + 1);
    }
    start(next);
}

void Psaph::land(int) {
    wish = Crouch;
    flags &= ~FALLS;
    start(traits() & ARMED ? 0xe2 : 0xde);
    events = body->step().events;
}

void Psaph::fall(int colour) {
    if (events & IN_THE_AIR) return;
    falling_ -= ONE;
    y += falling_;
    Colour& c = world.room().colours[(size_t)colour];
    if (y >= c.height) return;
    y = c.height;
    falling_ = 0;
    c.stoodOn = true;
    standsOn = colour;
    if (flags & FALLS && c.kind != Colour::Chasm) land(colour);
}

void Psaph::rest() {
    if (world.floorAt(x, z).kind == Colour::Acid && !(events & IN_THE_AIR)) {
        life -= 0x553f;
        world.sayOnce(6, 0x8d);
    }
    // One room of the armoury makes him ill, unless he is covered with slime.
    if (world.level.name == Level::Armoury && world.roomNumber == 41 && !(world.player.items & SLIME_COAT))
        life -= fix(0.25);
    body->root.matrix = Matrix::turnedY((Angle)~(yaw + TURN_HALF));
    body->root.matrix.setPlace({x, y, z});

    Player& p = world.player;
    p.x = x;
    p.z = z;
    p.y = y;
    p.angle = yaw;
    p.animation = animation;
    aimHeight = y + (Fix)(((int64_t)(ModelStore::toWorld(*head_).m[3][1] - y) << 16) / fix(1.5));
    lastLife_ = life;
}

void playerDead(World& w) {
    w.stopSounds();
    w.fullVolume();
    auto lost = [&w] {
        w.player.result = 1;
        w.stopTune();
    };
    auto over = [&w, lost] {
        w.playFilms("gameover.tab", lost, 0);
        w.paused = true;
    };
    if (w.level.name == Level::Commbunk) {
        if (w.player.time == -1) {
            w.playFilms("gameover.tab", lost, 0);
            w.stopTune();
        } else {
            w.playFilms("commdead.tab", over, 0);
            w.branchTune(-3);
        }
    } else {
        w.playFilms(w.regulatorsDone() == 8 ? "armdead.tab" : "gameover.tab",
                    w.regulatorsDone() == 8 ? World::Then(over) : World::Then(lost), 0);
        w.stopTune();
    }
    w.paused = true;
}

void levelWon(World& w) {
    w.stopSounds();
    w.stopTune();
    w.fullVolume();
    w.playFilms("armout.tab", [&w] { w.player.result = 2; }, World::DROP_LATE);
    w.paused = true;
}

static void suit(World& w, uint32_t offset) {
    for (uint32_t i = 0; i < 6; i++)
        w.models.setTexture(w.program.text((uint32_t)w.program.at(SUIT + i * 12)).c_str(),
                            w.program.text((uint32_t)w.program.at(SUIT + i * 12 + offset)).c_str());
}

void suitOn(World& w) {
    suit(w, 8);
    w.blueSuit = true;
}

void suitOff(World& w) {
    suit(w, 4);
    w.blueSuit = false;
}

}  // namespace foot
