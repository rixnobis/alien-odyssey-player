#include "walker.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "things.h"
#include "weapons.h"

namespace foot {

namespace {
constexpr int ENTRY = 7;         // bytes for each animation, see entry()
constexpr Fix REACH = fix(20);   // of an arm that is not stretched out
constexpr int GOT_HIT = 0x3e;    // a sound
constexpr int LAST_POINT = (int)std::tuple_size_v<Path> - 1;
}  // namespace

Angle partYaw(const Node& part) {
    const Matrix m = ModelStore::toWorld(part);
    const Vector tip = m.apply({0, 0, fix(100)}), end = m.apply({});
    return way(tip.x, tip.z, end.x, end.z).yaw;
}

bool wallNear(World& w, Fix x, Fix z, Fix distance) {
    for (int degrees = 0; degrees < 359; degrees += 10) {
        const double a = degrees / 57.29;
        const Fix toX = add(x, mul(distance, (Fix)(std::sin(a) * ONE)));
        const Fix toZ = add(z, mul(distance, (Fix)(std::cos(a) * ONE)));
        if (!w.sees(x, z, toX, toZ)) return true;
    }
    return false;
}

Walker::Walker(World& w, const Kind& k, Fighter& r, const char* prize)
    : Fighter3D(w, k.type, r), kind(k), body(w.models.take(k.model)), animation(k.stands),
      prize_(part(prize)) {
    x = r.x;
    z = r.z;
    yaw = (Angle)r.angle;
    radius = k.radius;
    life = r.life;
    shield = r.shield;
    // A point at exactly 0 is overlooked, as in the original.
    auto used = [&](int i) { return r.path[(size_t)i].x != 0; };
    for (int i = LAST_POINT; i >= 0; i--)
        if (used(i)) first_ = i;
    for (int i = 0; i <= LAST_POINT; i++)
        if (used(i)) last_ = i;
    int from = 0;
    if (life <= 0) {
        flags |= DEAD;
        posture = k.lies;
        wish = k.down;
        animation = (uint8_t)r.animation;
        from = r.frame;
    }
    body->start(animation, from);
    w.models.show(*body);
}

Walker::~Walker() { world.models.release(body); }

Node& Walker::part(const char* name) {
    if (Node* n = body->part(name)) return *n;
    throw std::runtime_error(std::string("A model has no part ") + name);
}

// Seven bytes for each animation: the posture after it, the wish it fulfils, traits, and two sounds.
int Walker::entry(int offset) const {
    return world.program.byteAt(kind.animations + (uint32_t)(animation * ENTRY + offset));
}

bool Walker::lies() const { return entry(0) == kind.lies && body->atEnd(); }

template <class F>
void Walker::eachPrize(F f) {
    for (const Prize& p : kind.prizes)
        if (p.item && p.level == world.level.name && p.room == world.roomNumber) f(p);
}

void Walker::run() {
    record.life = life;
    record.shield = shield;
    if (world.paused) return;
    if (room != world.roomNumber) {
        record.x = x;
        record.z = z;
        record.angle = yaw;
        world.remove(*this);
        return;
    }
    if (lies() && life <= 0) {
        record.animation = animation;
        record.frame = body->length() - 1;
        return;
    }
    player_ = static_cast<Psaph*>(world.psaph());
    if (!player_) return;
    toPlayer_ = way(x, z, player_->x, player_->z);
    sees_ = world.sees(x, z, player_->x, player_->z);
    alarm--;
    begins();
    if (!(flags & DEAD) && flags & HIT && life <= 0) die();
    if (life > 0) {
        aim();
        switch (state) {
            case Think: think(); break;
            case TurnLeft: turn(-1); break;
            case TurnRight: turn(1); break;
            case Walk: walk(kind.arrive); break;
            default: act(state); break;
        }
    }
    if (body->atEnd()) finish();
    const Step s = body->step();
    if (flags & DEAD)
        eachPrize([&](const Prize& p) {
            if (p.hand) prize_.shown = false;
        });
    throws(s.events);
    stepSounds(s.events);
    move(s);
    shoots(s.events);
    record.animation = animation;
    record.frame = body->length() - 1;
}

// ---- what he is after ----

bool Walker::inSight(int half) const {
    const int a = (Angle)(yaw - toPlayer_.yaw);
    return sees_ && toPlayer_.distance < record.far && (a < half || a > kind.circle - half);
}

Way Walker::wayToPoint() const {
    const WayPoint& p = record.path[(size_t)std::clamp(record.point, 0, LAST_POINT)];
    return way(x, z, p.x, p.z);
}

// The player: when he was hit by him just now, or he is near, or in sight. If not, the next point of his way.
void Walker::aim() {
    toPoint_ = !(alarm > 0 || (sees_ && toPlayer_.distance < mul(record.near, ONE - world.room().quiet)) ||
                 inSight((Angle)record.sight));
    way_ = toPoint_ ? wayToPoint() : toPlayer_;
    if (record.point == last_ + 1) record.point = first_;
}

void Walker::forget() {
    if (++record.point == last_ + 1) record.point = first_;
}

// ---- thinking, turning, walking ----

void Walker::think() {
    if (toPoint_ && way_.distance <= kind.arrive) {
        forget();
        way_ = wayToPoint();
    }
    wish = Nothing;
    if (animation != kind.stands) return;
    const int a = off(way_.yaw);
    if (a <= TURN_HALF && a > kind.step) {
        state = TurnRight;
        wish = kind.turnLeft + 1;
    } else if (a > TURN_HALF && a < kind.circle - kind.step) {
        state = TurnLeft;
        wish = kind.turnLeft;
    } else if (toPoint_) {
        atPoint();
    } else {
        atPlayer();
    }
}

void Walker::atPoint() {
    if (way_.distance > kind.depart) {
        state = Walk;
        wish = WalkOn;
    } else {
        forget();
    }
}

void Walker::turn(int side) {
    wish = side < 0 ? kind.turnLeft : kind.turnLeft + 1;
    const int a = kind.oneWay && side < 0 ? (Angle)(yaw - way_.yaw) : off(way_.yaw);
    if (a > kind.step && (kind.oneWay || a < kind.circle - kind.step)) {
        yaw = (Angle)(yaw + side * kind.step);
        return;
    }
    if (toPoint_ != kind.oneWay) yaw = way_.yaw;
    rest();
    turned();
}

void Walker::walk(Fix arrive) {
    wish = WalkOn;
    if (way_.distance <= arrive) rest();
    const int a = off(way_.yaw);
    if (a < kind.bend || a > kind.circle - kind.bend) yaw = way_.yaw;
    else rest();
    if (!toPoint_) rest();
    walked();
}

// ---- fighting ----

void Walker::act(int s) {
    if (s == Strike) return strike();
    if (s != Shoot) return;
    wish = Attack;
    yaw = toPlayer_.yaw;
    if (toPoint_ || way_.distance <= kind.close) rest();
}

// With a fist or a foot. The arm comes out in a few pictures, and in each of them the player can be hit again.
void Walker::strike() {
    if (way_.distance > kind.close) return rest();
    wish = way_.distance * 2 < kind.close ? kind.punch + 1 : kind.punch;
    if (body->length() - 2 <= body->frame) {
        const int a = off(way_.yaw);
        if ((a > kind.bend * 2 && a < kind.circle - kind.bend * 2) || toPoint_) rest();
    }
    const int n = body->frame;
    const int out = animation == 0 && n >= 5 && n <= 8 ? n - 4 : animation == 1 && n >= 6 && n <= 10 ? n - 5 : 0;
    if (!out || way_.distance - out * fix(10) >= REACH) return;
    hurtPlayer();
    world.sound(GOT_HIT, &player_->body->root, player_->surface, &player_->gunSound());
}

void Walker::hurtPlayer() {
    player_->flags |= (uint16_t)(HIT | World::sideOf(player_->x, player_->z, x, z, player_->yaw));
    player_->life -= kind.harm;
}

void Walker::fire(Node& muzzle, int turned) { shoot(world, *this, muzzle, (Angle)(partYaw(muzzle) + turned)); }

// ---- dying ----

void Walker::die() {
    eachPrize([&](const Prize& p) { dropPickup(world, p.item, prize_, x, z); });
    if (kind.brag == First) world.sayGotcha();
    flags |= DEAD;
    fall();
    body->start(animation);
    if (kind.brag == Last) world.sayGotcha();
    flags = (uint16_t)((flags & ~HIT) | REACTS);
}

void Walker::fall() {
    const struct {
        unsigned side;
        Fall fall;
    } SIDES[] = {{HIT_FRONT, kind.fromFront}, {HIT_BACK, kind.fromBack}, {HIT_LEFT, kind.fromLeft},
                 {HIT_RIGHT, kind.fromRight}};
    for (const auto& s : SIDES) {
        if (!(flags & s.side)) continue;
        const bool narrow = world.random() % 2 == 0 || wallNear(world, x, z, kind.space);
        animation = nextFor(narrow ? s.fall.narrow : s.fall.wide, posture);
        flags &= (uint16_t)~(s.side | s.side << 4);
    }
}

// ---- every picture ----

void Walker::finish() {
    posture = entry(0);
    const int done = entry(1);
    if (done == wish && kind.settled >> posture & 1) wish = Nothing;
    animation = choose(done);
    body->start(animation);
}

int Walker::choose(int) { return nextFor(wish, posture); }

void Walker::stepSounds(uint8_t events) {
    surface = world.floorAt(x, z).surface;
    auto sound = [&](int n) { world.sound(n, &body->root, surface, &sound_); };
    if (twoFeet()) {
        if (events & LEFT_FOOT) sound(kind.stepSound);
        if (events & RIGHT_FOOT) sound(kind.stepSound + 1);
    } else if (events & (LEFT_FOOT | RIGHT_FOOT)) {
        sound(kind.stepSound);
    }
    const uint32_t at = kind.animations + (uint32_t)(animation * ENTRY);
    if (events & SOUND_A) sound(world.program.shortAt(at + 3));
    if (events & SOUND_B) sound(world.program.shortAt(at + 5));
}

void Walker::move(const Step& s) {
    const Fix fromX = x, fromZ = z;
    Matrix turned = Matrix::turnedY((Angle)(kind.facing - yaw));
    const Vector step = turned.apply({s.x, 0, s.z});
    x = add(x, step.x);
    z = add(z, step.z);
    // What is kept for a saved game is where he wants to go, even if there is a wall.
    record.x = x;
    record.z = z;
    y = world.height(x, z);
    record.angle = yaw;
    const Going g = world.slide(this, fromX, fromZ, y, x, z, radius, slideFlags());
    x = g.x;
    z = g.z;
    if (g.stuck && life > 0 && toPoint_) {
        forget();
        state = Think;
        bumped();
    }
    turned.setPlace({x, y, z});
    body->root.matrix = turned;
}

}  // namespace foot
