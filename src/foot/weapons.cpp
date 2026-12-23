#include "weapons.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "boss.h"
#include "colours.h"
#include "fighters.h"
#include "player.h"
#include "robots.h"
#include "things.h"

namespace foot {

namespace {

// Where the program keeps its lists.
constexpr uint32_t FLASHES = 0xbb1f1, FLASH_MATERIAL = 0xb15da;  // pictures for the flash of each weapon
constexpr uint32_t CRIES = 0xbb48d;                              // sixteen sounds of the player when he is hit

constexpr Fix SHOT_SPEED = fix(45), SHOT_LENGTH = fix(6);
constexpr Fix SHOT_REACH = fix(22.5);   // from the middle of what is hit, besides its own radius
constexpr Fix STRAIGHT = fix(100);      // how far ahead a shot without a target aims
constexpr Fix ROBOT_AIM = fix(2), ROBOT_RADIUS = fix(5);
constexpr Fix SHIELD_AHEAD = fix(60);
constexpr int FLYER_HELP = 0x71c;       // how far beside the way of spit and rockets a thing may be
// The original takes a wrong field for the leader's radius, a number that depends on where his model lies in memory.
// It is always large, so he is easy to hit; this is about what a computer of the time had there.
constexpr Fix LEADER_AIM = fix(96);
constexpr Fix BODY = fix(8);            // the radius all enemies have for spit and rockets
constexpr int CLANG = 0x63, FIZZLE = 0x62, CRACK = 0x65, SHIELD_HIT = 0x2b, BLAST = 0x32, LIZARD_CRY = 0x1a;
constexpr int GLASS_FLAG = 0x16, GLASS_REMARK = 0x9d;

// What becomes of those who walk when a shot hits them.
struct Walker {
    Actor::Type type;
    Fix chest;  // over the floor: there it is hit
    int hurt, death;  // sounds
    int alarm;
};
constexpr Walker WALKERS[] = {
    {Actor::STAFF_WORKER, fix(50), 0x1f, 0x22, 100}, {Actor::LIZARD, fix(20), 0, 0, 0},
    {Actor::SOLDIER, fix(50), 0x23, 0x26, 100},      {Actor::CENTURIAN, fix(50), 0x27, 0x2d, 100},
    {Actor::BASE_LEADER, fix(50), 0x30, 0x31, 100},  {Actor::ESCORT, fix(50), 0x35, 0x36, 100},
    {Actor::DAK_MASTER, fix(50), 0x33, 0x34, 200},
};

Fix minus(Fix a, Fix b) { return (Fix)((uint32_t)a - (uint32_t)b); }

const Walker* walker(const Actor& a) {
    for (const Walker& w : WALKERS)
        if (w.type == a.type) return &w;
    return nullptr;
}

Power powerOf(const World& w, const Actor& shooter) {
    static constexpr Power PLAYER[6] = {{fix(0.5), 1, 0x71c}, {fix(1), 0, 0x71c}, {fix(2), 3, 0x71c},
                                        {fix(3), 2, 0x71c},   {fix(4), 4, 0x71c}, {fix(10), 5, 0x71c}};
    switch (shooter.type) {
        case Actor::PSAPH: return PLAYER[std::clamp(w.player.weapon, 0, 5)];
        case Actor::BEAM_GUN: case Actor::STAFF_WORKER: return {fix(0.5), 1, 0x38e};
        case Actor::SOLDIER: return {fix(2.5), 3, 0x71c};
        case Actor::CENTURIAN: case Actor::DAK_MASTER: return {fix(4), 2, 0x93e};
        case Actor::BASE_LEADER: return {fix(4), 2, 0x4fa};
        case Actor::ESCORT: return {fix(1), 0, 0x71c};
        default: return {fix(1), 0, 0x38e};  // the scan gun and the robot with guns
    }
}

// ---- is it in this direction? ----

bool ahead(World& w, const Vector& from, Fix x, Fix z, Angle yaw, int help) {
    // Not around the north: there nothing is found by this one.
    return std::abs((int)yaw - (int)way(from.x, from.z, x, z).yaw) <= help && w.sees(from.x, from.z, x, z);
}

// The height counts as well: ten degrees up and down.
bool aheadAndLevel(World& w, const Vector& from, const Vector& at, Angle yaw, int help) {
    const Way to = way(from.x, from.z, at.x, at.z);
    if (std::abs((int)yaw - (int)to.yaw) > help) return false;
    const Angle up = way(0, from.y, to.distance, at.y).yaw;
    return up > 0x38e0 && up < 0x4718 && w.sees(from.x, from.z, at.x, at.z);
}

// Between the left and the right end of something round, with `help` on both sides.
bool aheadOfCircle(World& w, const Vector& from, Fix x, Fix z, Fix radius, Angle yaw, int help) {
    const Angle to = way(from.x, from.z, x, z).yaw;
    auto end = [&](int turn) {
        const Angle a = (Angle)(to + turn);
        return way(from.x, from.z, add(x, mul(radius, sine(a))), minus(z, mul(radius, cosine(a)))).yaw;
    };
    const Angle left = (Angle)(end(-TURN_QUARTER) - help), right = (Angle)(end(TURN_QUARTER) + help);
    const bool in = left > right ? yaw > left || yaw < right : yaw > left && yaw < right;
    return in && w.sees(from.x, from.z, x, z);
}

// ---- a target for a shot ----

bool aimAt(World& w, Actor& a, const Vector& from, Angle yaw, int help, Vector& aim) {
    auto round = [&](Fix x, Fix z, Fix radius, const Vector& at) {
        if (!aheadOfCircle(w, from, x, z, radius, yaw, help)) return false;
        aim = at;
        return true;
    };
    auto point = [&](const Vector& at, Fix height) {
        if (!aheadAndLevel(w, from, {at.x, height, at.z}, yaw, help)) return false;
        aim = at;
        return true;
    };
    if (const Walker* const k = walker(a)) {
        const Fighter3D& f = static_cast<const Fighter3D&>(a);
        if (f.flags & Actor::DEAD || f.gone()) return false;
        // They are aimed at where they wanted to go, even if something was in their way.
        const Fix radius = a.type == Actor::BASE_LEADER ? LEADER_AIM : f.radius;
        return round(f.x, f.z, radius, {f.record.x, add(f.y, k->chest), f.record.z});
    }
    switch (a.type) {
        case Actor::PSAPH:
            return round(a.x, a.z, a.radius, {a.x, static_cast<Psaph&>(a).aimHeight, a.z});
        case Actor::INCAPACITATOR: case Actor::INCAPGUNNER:
            return !(a.flags & Actor::DEAD) && round(a.x, a.z, ROBOT_AIM, {a.x, a.y, a.z});
        case Actor::BOSS:
            return !(a.flags & Actor::DEAD) && round(a.x, a.z, a.radius, {a.x, add(a.y, -fix(15)), a.z});
        case Actor::BEAM: {
            const Colour& c = static_cast<Beam&>(a).colour;
            return point({c.x, c.y, c.z}, c.y) || point({c.x2, c.y, c.z2}, c.y);
        }
        case Actor::FAN: case Actor::CRYSTAL: case Actor::SCAN_GUN: case Actor::BEAM_GUN: case Actor::REGULATOR:
        case Actor::DESTRUCT_BOX: case Actor::WALL_POD: case Actor::ROCK_FALL: {
            const Thing::Target t = static_cast<Thing&>(a).aimedAt();
            if (!t.life) return false;
            if (t.round) return round(t.at.x, t.at.z, t.radius, t.at);
            // Of three of them only the direction is asked, not the height.
            const bool height = a.type == Actor::FAN || a.type == Actor::CRYSTAL;
            return point(t.at, height ? t.at.y : from.y);
        }
        default:
            return false;
    }
}

// ---- what is left where something was hit ----

const Node* effectAt(World& w, Models kind, int animation, const Vector& at) {
    Node* const n = w.effect(kind, animation);
    n->matrix.setPlace(at);
    return n;
}

const Node* effectAt(World& w, Models kind, int animation, const Vector& at, Fix scale) {
    Node* const n = w.effect(kind, animation);
    n->matrix = {{{scale, 0, 0}, {0, scale, 0}, {0, 0, scale}, {at.x, at.y, at.z}}};
    return n;
}

const Node* sparksAt(World& w, const Vector& at, Angle yaw) {
    Node* const n = w.effect(Models::Sparks, 0);
    n->matrix = Matrix::turnedY((Angle)(TURN_HALF - yaw));
    n->matrix.setPlace(at);
    return n;
}

// ---- shots ----

class Shot : public Actor {
  public:
    Shot(World& w, Actor& shooter, const Node& muzzle, Angle direction, const Power& power);
    ~Shot() override {
        world.models.release(filled_);
        world.models.release(edges_);
    }
    void run() override;

  private:
    const size_t from_;  // the place of who shot it, who may be gone
    const bool byPsaph_;
    const Fix damage_;
    Vector speed_;
    Instance *edges_, *filled_;
    bool over_ = false;  // goes in its next turn

    // Of this picture:
    Vector at_;
    Vector behind_;  // far back on its way, for the side that is hit

    void direct(const Vector& start, const Vector& aim, int colour);
    bool touches(Fix ax, Fix ay, Fix az, Fix radius) const {
        return length(minus(at_.x, ax), minus(at_.y, ay), minus(at_.z, az)) < add(SHOT_REACH, radius);
    }
    void mark(Actor& a) const {
        a.flags |= (uint16_t)(World::sideOf(a.x, a.z, behind_.x, behind_.z, a.yaw) | HIT);
    }
    bool hits(Actor& a);
    bool hitsPsaph(Psaph& p);
    bool hitsWalker(Fighter3D& f, const Walker& k);
    bool hitsRobot(FloatingRobot& r);
    bool hitsBoss(Boss& b);
    bool hitsBeam(Beam& b);
    bool hitsThing(Thing& t);
    bool hitsGlass(Pane& p);
    bool hitsRocket(Actor& a);
    void hitWall(const Vector& before);
};

Shot::Shot(World& w, Actor& shooter, const Node& muzzle, Angle direction, const Power& power)
    : Actor(w, SHOT, 0), from_(w.placeOf(shooter)), byPsaph_(shooter.type == PSAPH), damage_(power.damage) {
    yaw = direction;
    const Vector start = ModelStore::toWorld(muzzle).place();
    x = start.x, y = start.y, z = start.z;
    Vector aim;
    bool found = false;
    const auto& all = w.actors();
    for (size_t i = 0; i < all.size() && !found; i++)
        if (all[i] && i != from_) found = aimAt(w, *all[i], start, yaw, power.help, aim);
    if (!found) {
        const Angle a = (Angle)(TURN_HALF - yaw);
        aim = {add(x, mul(sine(a), STRAIGHT)), y, add(z, mul(cosine(a), STRAIGHT))};
    }
    direct(start, aim, power.colour);
}

// The light of a shot is one long shape twice: filled, and its edges.
void Shot::direct(const Vector& start, const Vector& aim, int colour) {
    edges_ = world.models.take(Models::Effects);
    filled_ = world.models.take(Models::Effects);
    edges_->root.style = 3;
    filled_->root.style = 0;
    const Vector d{minus(aim.x, start.x), minus(aim.y, start.y), minus(aim.z, start.z)};
    const Fix flat = length(d.x, d.z);
    // Nobody shoots straight: up to two degrees to each side, and up and down.
    auto angle = [&](Fix across, Fix along) {
        constexpr int PER_RADIAN = 0x28be;
        const double a = std::atan2(across / 65536.0, along / 65536.0);
        return (mul((Fix)(a * 65536), PER_RADIAN) & 0xffff) + world.random() % 0x300 - 0x180;
    };
    const Angle turn = (Angle)angle(d.x, d.z);
    const Angle lift = (Angle)-angle(d.y, flat);

    Matrix m;
    m.turnXFirst(lift);
    m.turnYLast(turn);
    speed_ = m.apply({0, 0, flat});
    if (const Fix n = length(speed_.x, speed_.y, speed_.z); n > 2) {
        const Fix part = (Fix)(((int64_t)1 << 32) / n);
        speed_ = {mul(speed_.x, part), mul(speed_.y, part), mul(speed_.z, part)};
    } else {
        speed_ = {0x7fff, 0, 0};
    }
    speed_ = {mul(speed_.x, SHOT_SPEED), mul(speed_.y, SHOT_SPEED), mul(speed_.z, SHOT_SPEED)};

    Matrix shape = Matrix::turnedY(turn);
    shape.turnXFirst(lift);
    shape.scaleFirst(ONE, ONE, SHOT_LENGTH);
    shape.setPlace(aim);
    for (Instance* i : {edges_, filled_}) {
        i->showOnly(colour % 5);
        i->root.material = world.models.material(Models::Effects, colour);
        i->root.matrix = shape;
        world.models.showEffect(*i);
    }
}

void Shot::run() {
    if (over_) return world.remove(*this);
    if (!awake()) return;
    const Vector before{x, y, z};
    at_ = {add(x, speed_.x), add(y, speed_.y), add(z, speed_.z)};
    x = at_.x, y = at_.y, z = at_.z;
    auto back = [](Fix was, Fix is) { return (Fix)((uint32_t)was * 10 - (uint32_t)is * 9); };
    behind_ = {back(before.x, x), back(before.y, y), back(before.z, z)};
    const auto& all = world.actors();
    for (size_t i = 0; i < all.size() && !over_; i++)
        if (all[i] && i != from_) over_ = hits(*all[i]);
    if (!over_) hitWall(before);
    edges_->root.matrix.setPlace(at_);
    filled_->root.matrix.setPlace(at_);
}

bool Shot::hits(Actor& a) {
    if (const Walker* const k = walker(a)) return hitsWalker(static_cast<Fighter3D&>(a), *k);
    switch (a.type) {
        case PSAPH: return hitsPsaph(static_cast<Psaph&>(a));
        case INCAPACITATOR: case INCAPGUNNER: return hitsRobot(static_cast<FloatingRobot&>(a));
        case BOSS: return hitsBoss(static_cast<Boss&>(a));
        case BEAM: return hitsBeam(static_cast<Beam&>(a));
        case WINDOW: return hitsGlass(static_cast<Pane&>(a));
        case ROCKET: return hitsRocket(a);
        case FAN: case SCAN_GUN: case BEAM_GUN: case DESTRUCT_BOX: case CRYSTAL: case WALL_POD: case ROCK_FALL:
        case REGULATOR:
            return hitsThing(static_cast<Thing&>(a));
        default: return false;
    }
}

bool Shot::hitsPsaph(Psaph& p) {
    if (!touches(p.x, p.aimHeight, p.z, p.radius)) return false;
    mark(p);
    p.flags |= BY_SHOT;
    p.life -= damage_;
    const Node* const blood = effectAt(world, Models::Blood, 0, at_);
    world.sound(world.program.shortAt(CRIES + (uint32_t)(world.random() & 15) * 2), blood);
    return true;
}

bool Shot::hitsWalker(Fighter3D& f, const Walker& k) {
    if (f.flags & DEAD || f.gone() || !touches(f.x, add(f.y, k.chest), f.z, f.radius)) return false;
    if (k.type == LIZARD) {
        mark(f);
        f.life -= damage_;
        const Node* const blood = effectAt(world, Models::Blood, 0, at_);
        if (world.random() % 2) world.sound(LIZARD_CRY, blood);
        return true;
    }
    f.alarm = k.alarm;
    if (f.shield > 0) {
        f.shield -= damage_;
        world.sound(SHIELD_HIT, sparksAt(world, at_, yaw));
        flashShield(world, add(f.x, mul(sine(f.yaw), SHIELD_AHEAD)), add(f.z, mul(cosine(f.yaw), -SHIELD_AHEAD)), f.y,
                    f.yaw);
        return true;
    }
    mark(f);
    f.life -= damage_;
    if (f.life < 1) world.sound(k.death, effectAt(world, Models::Explode, 0, at_));
    else world.sound(k.hurt, sparksAt(world, at_, yaw));
    return true;
}

bool Shot::hitsRobot(FloatingRobot& r) {
    if (r.flags & DEAD || !touches(r.x, r.y, r.z, ROBOT_RADIUS)) return false;
    // It goes for the player where he stands, for others only to where it was hit.
    const Actor* const psaph = byPsaph_ ? world.psaph() : nullptr;
    r.hurt(damage_, psaph ? psaph->x : at_.x, psaph ? psaph->z : at_.z);
    if (r.explodes()) effectAt(world, Models::Explode, 0, at_);
    else sparksAt(world, at_, yaw);
    return true;
}

bool Shot::hitsBoss(Boss& b) {
    if (b.flags & DEAD || !touches(b.x, add(b.y, fix(20)), b.z, b.radius)) return false;
    if (!b.safe()) {
        mark(b);
        b.life -= damage_;
    }
    sparksAt(world, at_, yaw);
    return true;
}

bool Shot::hitsBeam(Beam& b) {
    Colour& c = b.colour;
    if (!touches(c.x, c.y, c.z, 0) && !touches(c.x2, c.y, c.z2, 0)) return false;
    b.flags |= HIT;
    c.life -= damage_;
    world.sound(CLANG, effectAt(world, Models::Sparks, 1, at_));
    return true;
}

bool Shot::hitsThing(Thing& t) {
    const Thing::Target target = t.hit();
    if (!target.life || !touches(target.at.x, target.at.y, target.at.z, target.radius)) return false;
    t.flags |= HIT;
    *target.life -= damage_;
    world.sound(CLANG, t.type == WALL_POD ? effectAt(world, Models::Sparks, 1, at_)
                                          : effectAt(world, Models::Explode, 0, at_));
    return true;
}

bool Shot::hitsGlass(Pane& p) {
    constexpr Fix SIDES = fix(1195);  // the panes left and right are only behind this line
    const Window& g = p.window;
    const bool broken[4] = {g.z1 && at_.z < g.z1, g.z2 && at_.z > g.z2, g.x1 && at_.x < g.x1 && at_.z > SIDES,
                            g.x2 && at_.x > g.x2 && at_.z > SIDES};
    bool hit = false;
    for (const bool b : broken) {
        if (!b) continue;
        hit = true;
        p.window.life -= damage_;
        world.sound(CRACK, effectAt(world, Models::Explode, 0, at_));
        world.sayOnce(GLASS_FLAG, GLASS_REMARK);
        p.flags |= HIT;
    }
    return hit;
}

// Feels its way since the last picture. The sparks are at the last place of it, also if the wall came before that.
void Shot::hitWall(const Vector& before) {
    int fromX, fromZ, toX, toZ;
    world.files.cell(before.x, before.z, fromX, fromZ);
    world.files.cell(at_.x, at_.z, toX, toZ);
    const int dx = toX - fromX, dz = toZ - fromZ, n = std::max(std::abs(dx), std::abs(dz));
    int cx = 0, cz = 0;
    for (int i = 0; i < n; i++) {
        cx = fromX + dx * i / n;
        cz = fromZ + dz * i / n;
        if (!world.room().colours[(size_t)world.files.colourOfCell(cx, cz)].open) over_ = true;
    }
    if (!over_) return;
    world.files.placeOfCell(cx, cz, at_.x, at_.z);
    world.sound(FIZZLE, effectAt(world, Models::Sparks, 1, at_));
}

// ---- spit and rockets ----

// What both do to those they meet. They know fewer kinds than a shot, and the dead stop them, too.
class Flyer : public Actor {
  public:
    Flyer(World& w, Type t, unsigned f, const Actor& from, Models kind)
        : Actor(w, t, f), from_(w.placeOf(from)), body_(w.models.take(kind)) {}
    ~Flyer() override { world.models.release(body_); }

  protected:
    struct Blow {
        Fix damage, reach;
        Vector from;   // for the directions and the side that is hit
        Angle yaw;
        Fix height;    // of an effect, where the original forgets to say it
        bool rocket;
    };
    const size_t from_;  // the place of who sent it
    Instance* body_;
    bool over_ = false;  // goes in its next turn

    Vector place() const { return body_->root.matrix.place(); }
    const Node* strike(const Blow& b);  // the first one that is hit; the effect of it, or null

  private:
    const Node* hit(Actor& a, const Blow& b);
};

const Node* Flyer::strike(const Blow& b) {
    const auto& all = world.actors();
    for (size_t i = 0; i < all.size(); i++)
        if (all[i] && i != from_)
            if (const Node* const n = hit(*all[i], b)) return n;
    return nullptr;
}

const Node* Flyer::hit(Actor& a, const Blow& b) {
    auto effect = [&](const Vector& at, Models ofSpit = Models::Explode, int animation = 0, Fix scale = fix(2)) {
        return b.rocket ? effectAt(world, Models::Explode, animation, at, scale) : effectAt(world, ofSpit, animation, at);
    };
    auto near = [&](Fix radius) {
        const Vector at = place();
        return way(a.x, a.z, at.x, at.z).distance < add(radius, b.reach);
    };
    auto mark = [&] { a.flags |= (uint16_t)(World::sideOf(a.x, a.z, b.from.x, b.from.z, a.yaw) | HIT); };
    switch (a.type) {
        case PSAPH:
            if (!near(a.radius)) return nullptr;
            a.life -= b.damage;
            mark();
            a.flags |= BY_SHOT;
            return effect({a.x, place().y, a.z}, Models::Blood, 0, fix(4));
        case STAFF_WORKER: case LIZARD: {
            if (!near(BODY)) return nullptr;
            Fighter3D& f = static_cast<Fighter3D&>(a);
            f.life -= b.damage;
            mark();
            return effect({f.record.x, b.height, f.record.z}, a.type == LIZARD ? Models::Blood : Models::Explode);
        }
        case INCAPACITATOR: case INCAPGUNNER:
            if (!near(BODY)) return nullptr;
            static_cast<FloatingRobot&>(a).hurt(b.damage, b.from.x, b.from.z);
            return effect({a.x, b.height, a.z});
        case BEAM: {
            Colour& c = static_cast<Beam&>(a).colour;
            const bool first = ahead(world, b.from, c.x, c.z, b.yaw, FLYER_HELP);
            if (!first && !ahead(world, b.from, c.x2, c.z2, b.yaw, FLYER_HELP)) return nullptr;
            a.flags |= HIT;
            c.life -= b.damage;
            return effect(first ? Vector{c.x, c.y, c.z} : Vector{c.x2, b.height, c.z2}, Models::Sparks, 1);
        }
        case FAN: case DESTRUCT_BOX: {
            const Thing::Target t = static_cast<Thing&>(a).aimedAt();
            if (!t.life) return nullptr;
            if (a.type == FAN ? !ahead(world, b.from, t.at.x, t.at.z, b.yaw, FLYER_HELP)
                              : !aheadOfCircle(world, b.from, t.at.x, t.at.z, t.radius, b.yaw, FLYER_HELP))
                return nullptr;
            a.flags |= HIT;
            *t.life -= b.damage;
            return effect(t.at);
        }
        default:
            return nullptr;
    }
}

class Spit : public Flyer {
  public:
    Spit(World& w, const Actor& from, const Node& mouth, Angle direction, Fix speed, Fix rise)
        : Flyer(w, SPIT, 0, from, Models::Spit), mouth_(mouth), speed_(speed), rise_(rise) {
        // By way of degrees, which loses a little.
        constexpr Fix TURN = fix(360);
        yaw = (Angle)divide(fix(180) - mul(direction, TURN), TURN);
        Vector at = ModelStore::toWorld(mouth).place();
        at.y = add(at.y, -rise);
        body_->root.material = w.models.material(Models::Spit, 0);
        body_->root.matrix = Matrix::turnedY(yaw);
        body_->root.matrix.setPlace(at);
        w.models.showEffect(*body_);
    }
    void run() override;

  private:
    const Node& mouth_;
    const Fix speed_;
    Fix rise_;
    int age_ = 0;
};

void Spit::run() {
    if (over_) return world.remove(*this);
    if (!awake()) return;
    // Directions and sides are taken from the mouth, where it is now, and with the turn of the model, not the yaw.
    const Vector mouth = ModelStore::toWorld(mouth_).place();
    age_++;
    rise_ -= ONE;
    Matrix& m = body_->root.matrix;
    m.setPlace(m.apply({0, rise_, speed_}));
    if (strike({fix(5), BODY, mouth, yaw, mouth.y, false})) over_ = true;

    const Vector at = place();
    const Colour& c = world.floorAt(at.x, at.z);
    rise_ -= ONE;
    if (add(at.y, rise_) < c.height || (!over_ && !c.open)) {
        over_ = true;
        effectAt(world, Models::Sparks, 1, at);
    }
    if (age_ > 30) over_ = true;
}

class Rocket : public Flyer {
  public:
    Rocket(World& w, const Actor& from, const Node& part, Angle direction, Fix height)
        : Flyer(w, ROCKET, PUSHED | KNOWN, from, Models::Rocket) {
        const Vector at = ModelStore::toWorld(part).place();
        x = at.x;
        z = at.z;
        y = add(height, w.height(x, z));
        yaw = direction;
        life = fix(6);
        body_->start(0);
        w.models.show(*body_);
    }
    void run() override;
    static constexpr Fix RADIUS = fix(12);
    void blowUp() { over_ = true; }

  private:
    Fix speed_ = fix(4), rise_ = 0;
    int age_ = 0;
    bool motor_ = false;

    void fly();
};

void Rocket::fly() {
    if (body_->atEnd()) body_->start(motor_ ? 1 : 0);
    const Step s = body_->step();
    Matrix& m = body_->root.matrix;
    m = Matrix::turnedY((Angle)(TURN_HALF - yaw));
    const Vector v = m.apply({s.x, rise_, add(s.z, speed_)});
    x = add(x, v.x);
    y = add(y, v.y);
    z = add(z, v.z);
    m.setPlace({x, y, z});
    age_++;
    if (!motor_) {
        motor_ = age_ > 7;
        rise_ -= ONE;
    } else {
        rise_ = 0;
        speed_ = (add(speed_, fix(2)) * 19 - 1) / 20;  // a twentieth less, and always rounded down
    }
}

void Rocket::run() {
    if (over_) return world.remove(*this);
    if (!awake()) return;
    const Actor* const psaph = world.psaph();
    if (!psaph) return;
    constexpr int TURN = 0x16c;
    const Angle to = way(x, z, psaph->x, psaph->z).yaw;
    fly();
    yaw += (Angle)(yaw - to) <= TURN_HALF ? -TURN : TURN;

    // The original takes its height for its place from north to south when it looks for things and sides.
    if (const Node* const blast = strike({fix(7.5), RADIUS, {x, y, y}, yaw, y, true})) {
        world.sound(BLAST, blast);
        over_ = true;
    }
    const Vector at = place();
    const Colour& c = world.floorAt(at.x, at.z);
    if (at.y < c.height || (!over_ && (!c.open || !c.walkable))) {
        over_ = true;
        effectAt(world, Models::Explode, 0, at, fix(3));
    }
    if (age_ > 90) over_ = true;
}

bool Shot::hitsRocket(Actor& a) {
    // As if it always was as high as the shot.
    if (a.flags & DEAD || !touches(a.x, at_.y, a.z, Rocket::RADIUS)) return false;
    a.life -= damage_;
    if (a.life < 1) {
        static_cast<Rocket&>(a).blowUp();
        world.sound(BLAST, effectAt(world, Models::Explode, 0, at_, fix(4)));
    }
    return true;
}

}  // namespace

void shoot(World& w, Actor& shooter, const Node& muzzle, Angle yaw) {
    shoot(w, shooter, muzzle, yaw, powerOf(w, shooter));
}

void shoot(World& w, Actor& shooter, const Node& muzzle, Angle yaw, const Power& power) {
    w.addLast<Shot>(shooter, muzzle, yaw, power);
}

void spit(World& w, Actor& from, const Node& mouth, Angle yaw, Fix speed, Fix rise) {
    w.addLast<Spit>(from, mouth, yaw, speed, rise);
}

void launchRocket(World& w, Actor& from, const Node& part, Angle yaw, Fix height) {
    w.add<Rocket>(from, part, yaw, height);
}

void setWeapon(World& w, int number) {
    w.player.weapon = number;
    if (number < 0 || number > 5) return;
    w.models.setTexture(w.program.text(FLASH_MATERIAL).c_str(),
                        w.program.text((uint32_t)w.program.at(FLASHES, (size_t)number)).c_str());
}

}  // namespace foot
