#include "footrobot.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "foot/audiokey.h"
#include "foot/boss.h"
#include "foot/colours.h"
#include "foot/fighters.h"
#include "foot/robots.h"

using namespace foot;

namespace {

constexpr int PC_KEYS[KEYS] = {72, 77, 75, 80, 29, 57, 44, 42, 56, 2, 45, 30};  // for each Key
constexpr double GUN_HEIGHT = 48;
constexpr double FIGHTS = 700;  // from here on
constexpr int REPLAN = 6;  // pictures
constexpr Fix HURT = fix(28);  // of 50: needs to be healed

double units(Fix f) { return f / 65536.0; }
Spot spot(const Actor& a) { return {units(a.x), units(a.z)}; }
Spot spot(Fix x, Fix z) { return {units(x), units(z)}; }
Fix fixed(double v) { return (Fix)std::lround(v * 65536); }

bool isFighter(const Actor& a) {
    switch (a.type) {
        case Actor::STAFF_WORKER: case Actor::LIZARD: case Actor::SOLDIER: case Actor::CENTURIAN: case Actor::BASE_LEADER:
        case Actor::ESCORT: case Actor::DAK_MASTER:
            return true;
        default:
            return false;
    }
}
bool isRobot(const Actor& a) { return a.type == Actor::INCAPACITATOR || a.type == Actor::INCAPGUNNER; }

}  // namespace

// ---- the list ----

std::string FootRobot::words(const Goal& g) const {
    static constexpr const char* NAMES[] = {"go to", "kill all", "take", "shoot", "shoot beam", "terminal", "switches",
                                            "slime", "heal", "last fight"};
    return "room " + std::to_string(w_->roomNumber) + ": " + NAMES[g.what] +
           (g.number ? " " + std::to_string(g.number) : std::string());
}

void FootRobot::next() {
    goal_++;
    goalRoom_ = w_->roomNumber;
    since_ = 0;
    press_ = 0;
    pressed_ = 0;
    presses_ = -1;
    noWay_ = 0;
    lower_ = detour_ = false;
    bad_.clear();
    way_.clear();
    useless_ = 0;
    if (goal_ < goals_.size()) news = words(goals_[goal_]);
}

void FootRobot::press(Key k) { in_->keys.set((size_t)PC_KEYS[k]); }
Spot FootRobot::here() const { return spot(*me_); }

void FootRobot::frame(World& w, Input& input) {
    in_ = &input;
    clock_++;
    if (w_ != &w) {
        w_ = &w;
        goals_ = footGoals(w.level.name == Level::Armoury);
        goal_ = 0;
        news = words(goals_[0]);
    }
    if (w.riding) return truck();
    if (w.terminal) return terminal();
    if (w.paused) {
        if (w.films.on && clock_ % 2) press(USE);  // to skip it
        return;
    }
    me_ = static_cast<Psaph*>(w.psaph());
    if (!me_ || w.player.room != w.roomNumber || me_->flags & (Actor::DEAD | Actor::FALLS)) return;
    if (room_ != w.roomNumber) {
        room_ = w.roomNumber;
        way_.clear();
        bad_.clear();
        healing_ = 0;
        still_ = 0;
    }
    moved_ = apart(last_, here());
    last_ = here();
    if (w.audioKey->on) return playKey();
    if (++since_ % 10 == 0) {
        news = "at " + std::to_string(room_) + ":" + std::to_string((int)here().x) + "," + std::to_string((int)here().z) + " life " +
               std::to_string(me_->life / ONE) + " yaw " + std::to_string(me_->yaw) + " thing " + std::to_string(units((Fix)lastLife_));
        if (const Actor* a = pickEnemy(2000))
            news += " enemy " + std::to_string(a->type) + " at " + std::to_string(a->x / ONE) + "," +
                    std::to_string(a->z / ONE) + " life " + std::to_string(a->life / ONE);
    }
    // The terminal that opens the cage is never left; the last fight follows at once.
    if (w.level.name == Level::Armoury && w.roomNumber == Level::LAST_ROOM)
        while (goal_ + 1 < goals_.size()) next();
    dodge_ = dodge();
    if (goal_ < goals_.size() && pursue(goals_[goal_])) next();
}

bool FootRobot::pursue(const Goal& g) {
    if (!draw()) return false;
    // Whoever sees him is in the way, unless he is nearly dead and something here heals.
    if (!g.hurry && g.what != Goal::Win && me_->life < fix(20) && healHere()) return false;
    if (!g.hurry && g.what != Goal::Win)
        if (const Actor* a = pickEnemy(FIGHTS)) {
            fight(*a);
            return false;
        }
    if (!g.hurry && g.what != Goal::Win && (shootGuns() || healHere())) return false;
    if (g.what != Goal::Go && g.what != Goal::Heal && w_->roomNumber != goalRoom_) {  // he was thrown out, or pushed
        go(goalRoom_);
        return false;
    }
    switch (g.what) {
        case Goal::Go: return go(g.number);
        case Goal::Kill: return kill(g.number);
        case Goal::Take: return take(g.number);
        case Goal::Shoot: return shootThing((Object::Kind)g.number);
        case Goal::ShootBeam: return shootBeam(g.number);
        case Goal::Use: return use(g);
        case Goal::Switches: return switches();
        case Goal::Slime: return slime();
        case Goal::Heal: return heal(g.number);
        case Goal::Win: return fightBoss();
    }
    return false;
}

// ---- goals ----

bool FootRobot::go(int room) {
    if (w_->roomNumber == room) return true;
    uint32_t into = 0;
    const Colour* locked = nullptr;
    for (int i = 0; i < Room::COLOURS; i++) {
        const Colour& c = w_->room().colours[(size_t)i];
        const bool leads = c.kind == Colour::Door || c.kind == Colour::BlastDoor || c.kind == Colour::Lift ||
                           c.kind == Colour::Chasm || c.kind == Colour::FilmDoor || c.kind == Colour::BeamBridgeDoor;
        if (!(room ? leads && c.room == room : c.kind == Colour::Truck)) continue;
        into |= 1u << i;
        // It would shut as soon as he steps into its light.
        if (c.kind == Colour::BlastDoor && c.trigger && !shootBeam(c.trigger)) return false;
        if (c.kind == Colour::Door && c.state == 5) locked = &c;
        if (c.kind == Colour::Lift && me_->standsOn == i && c.state != 2) press(USE);
    }
    if (!into) return false;  // a train takes him there
    AudioKey& key = *w_->audioKey;
    if (locked && locked->code && key.touchedColour == locked && key.touched && !key.held) {
        press(KEY_AUDIO);
        return false;
    }
    bool there = false;
    walkOrRide([into](Spot, int colour) { return into >> colour & 1; }, into, there);
    return false;
}

bool FootRobot::kill(int type) {
    std::vector<const Actor*> alive;
    for (const auto& a : w_->actors())
        if (a && a->type == type && !(a->flags & Actor::DEAD) && a->life > 0) alive.push_back(a.get());
    if (alive.empty()) return true;
    bool there = false;
    walk([&](Spot at, int) {
        return std::ranges::any_of(alive, [&](const Actor* a) {
            const double d = apart(at, spot(*a));
            return d > 60 && d < FIGHTS - 50 && !isBad(at) && w_->sees(fixed(at.x), fixed(at.z), a->x, a->z);
        });
    }, 0, there);
    return noWay_ > 2;  // somebody can be behind a wall
}

bool FootRobot::take(int item) {
    if (w_->player.items >> item & 1) return true;
    for (const Object& o : w_->room().objects) {
        const Pickup* const p = std::get_if<Pickup>(&o.is);
        if (o.kind != Object::PICKUP || !p || p->item != item) continue;
        const Spot s = spot(p->x, p->z);
        bool there = false;
        if (!walkNear(s, 28, there) || !there) return false;
        press(CROUCH);
        turnTo(yawTo(s), 0x800);
        return false;
    }
    return false;
}

bool FootRobot::shootThing(Object::Kind kind) {
    for (const Object& o : w_->room().objects) {
        if (o.kind != kind) continue;
        if (auto* f = std::get_if<Fan>(&o.is)) {
            if (f->life <= 0) return true;
            if (apart(here(), spot(f->x, f->z)) < 160) press(BACK);  // it pulls
            shootAt(spot(f->x, f->z), units(f->y), false, f->life);
            return false;
        } else if (auto* b = std::get_if<DestructBox>(&o.is)) {
            if (b->state != 2) return shootAt(spot(b->x, b->z), units(b->y), true, b->life), false;
        } else if (auto* c = std::get_if<Crystal>(&o.is)) {
            if (!c->broken) return shootAt(spot(c->x, c->z), units(c->y), false, c->life), false;
        } else if (auto* r = std::get_if<RockFall>(&o.is)) {
            if (r->state != 3) return shootAt(spot(r->x, r->z), units(r->y), true, r->life), false;
        } else if (auto* t = std::get_if<foot::Regulator>(&o.is)) {
            if (!t->state) return shootAt(spot(t->x, t->z), units(t->y), false, t->life), false;
        }
    }
    return true;
}

bool FootRobot::shootBeam(int colour) {
    const Colour& c = w_->room().colours[(size_t)colour];
    if (c.kind != Colour::Beam) return true;
    const Spot a = spot(c.x, c.z), b = spot(c.x2, c.z2);
    shootAt(apart(here(), a) < apart(here(), b) ? a : b, units(c.y), false, c.life);
    return false;
}

bool FootRobot::use(const Goal& g) {
    if (press_ > g.presses.size()) return true;
    double nearest = 1e9, range = 0;
    Spot s;
    for (const Object& o : w_->room().objects)
        if (const auto* t = std::get_if<TerminalSpot>(&o.is); t && o.kind == Object::TERMINAL)
            if (const double d = apart(here(), spot(t->x, t->z)); d < nearest) {
                nearest = d;
                s = spot(t->x, t->z);
                range = units(t->range);
            }
    bool there = false;
    walk([&](Spot at, int) {
        for (const Object& o : w_->room().objects)
            if (const auto* t = std::get_if<TerminalSpot>(&o.is); t && o.kind == Object::TERMINAL)
                if (apart(at, spot(t->x, t->z)) < units(t->range) + 7) return true;
        return false;
    }, 0, there);
    if (nearest < range + 9) press(USE);
    return false;
}

bool FootRobot::switches() {
    const TimeTerminal* t = nullptr;
    for (const Object& o : w_->room().objects)
        if (o.kind == Object::TIME_TERMINAL) t = std::get_if<TimeTerminal>(&o.is);
    if (!t) return true;
    if (press_ > 2) press_ = 0;
    // The first one is up on a gallery; from there he can jump down to the others, which has to be quick.
    const auto& s = t->spot[press_];
    bool there = false;
    const Spot at = spot(s.x, s.z);
    walkOrRide([&](Spot b, int) { return apart(b, at) < units(s.radius) + 7; }, 0, there);
    if (lower_) press_ = 0;
    if (apart(here(), spot(s.x, s.z)) < units(s.radius) + 9.5) {
        press(USE);
        news = "switch " + std::to_string(press_);
        press_++;
    }
    return false;
}

// As walk(), but with the lift of this room when there is no other way.
void FootRobot::walkOrRide(const FloorPath::Wanted& wanted, uint32_t into, bool& there) {
    there = false;
    if (ride()) {
        lower_ = false;
        return;
    }
    if (!lower_ && !walk(wanted, into, there) && clock_ + 10 == noWayUntil_ && liftHere() >= 0) {
        lower_ = true;
        noWayUntil_ = 0;
    }
    if (lower_) toLift();
}

// The lift that only goes up and down in this room.
int FootRobot::liftHere() const {
    for (int i = 0; i < Room::COLOURS; i++) {
        const Colour& c = w_->room().colours[(size_t)i];
        if (c.kind == Colour::Lift && !c.room) return i;
    }
    return -1;
}

void FootRobot::toLift() {
    const int lift = liftHere();
    if (lift < 0) return;
    const Colour& c = w_->room().colours[(size_t)lift];
    const int to = units(c.height - me_->y) > 25 ? c.trigger : lift;  // call it down first
    bool there = false;
    walk([to](Spot, int colour) { return colour == to; }, 0, there);
    if (there && me_->standsOn == lift) press(USE);
}

// Whether he is on a lift that moves.
bool FootRobot::ride() const { return me_->standsOn == liftHere() && !w_->room().colours[(size_t)me_->standsOn].walkable; }

bool FootRobot::slime() {
    if (w_->player.items & SLIME_COAT) return true;
    const Slime* t = nullptr;
    for (const Object& o : w_->room().objects)
        if (o.kind == Object::SLIME) t = std::get_if<Slime>(&o.is);
    if (!t) return false;
    bool there = false;
    walk([&](Spot at, int) {
        return std::ranges::any_of(t->spot, [&](const auto& s) { return apart(at, spot(s.x, s.z)) < 120; });
    }, 0, there);
    if (there) press(CROUCH);
    return false;
}

// Goes to a room with pods and back, if he needs that.
bool FootRobot::heal(int room) {
    if (!detour_ && w_->roomNumber == goalRoom_) {
        if (me_->life > HURT) return true;
        detour_ = true;
    }
    if (detour_ && w_->roomNumber == room) detour_ = false;  // healHere() was done with it
    return go(detour_ ? room : goalRoom_) && !detour_;
}

// Shoots a pod open if what is in it is not wasted, and goes for the globe. False when there is nothing to do.
bool FootRobot::healHere() {
    if (healing_ > 500) return false;  // in this room it does not work
    bool there = false;
    if (const Actor* globe = w_->find(Actor::GLOBE); globe && me_->life < fix(45)) {
        healing_++;
        const Spot s = spot(*globe);
        if (!walkNear(s, 9, there)) return false;
        if (there) press(FORWARD), turnTo(yawTo(s));
        return true;
    }
    constexpr int PURPLE = 1;
    const bool works = w_->find(Actor::HEAL) != nullptr;  // the last one still does, so wait before the next
    for (const Object& o : w_->room().objects) {
        const auto* const p = std::get_if<WallPod>(&o.is);
        if (o.kind != Object::WALL_POD || !p || p->state != 0) continue;
        if (me_->life > (p->kind == PURPLE ? HURT : fix(40))) continue;
        healing_++;
        if (works) return true;
        const Spot s = spot(p->x, p->z);
        // The globe does not stay for long, and there can be a door in between that only opens when he comes near.
        if (apart(here(), s) > 200 && walkNear(s, 190, there)) return true;
        noWayUntil_ = 0;
        return shootAt(s, units(p->y), true, p->life);
    }
    return false;
}

// Those that hang on the walls and shoot at him, if he can hit them from here.
bool FootRobot::shootGuns() {
    constexpr int OPEN = 2, BROKEN = 3;  // states, the first of one behind a flap, the other of one that looks around
    constexpr double NEAR = 450, SAFE = 700;  // the second only shoots at who is nearer than its range
    const double level = units(me_->y) + GUN_HEIGHT;  // nobody asks how high they are
    for (const Object& o : w_->room().objects) {
        Spot s;
        Fix life = 0;
        double near = NEAR;
        if (const auto* b = std::get_if<BeamGun>(&o.is); b && o.kind == Object::BEAM_GUN && b->state == OPEN) {
            s = spot(b->x, b->z);
            life = b->life;
        } else if (const auto* g = std::get_if<ScanGun>(&o.is); g && o.kind == Object::SCAN_GUN && g->state != BROKEN) {
            s = spot(g->x, g->z);
            life = g->life;
            near = SAFE;
        }
        if (life > 0 && apart(here(), s) < near && canHit(here(), units(me_->y), s, level, false) && !isBad(here()))
            return shootAt(s, level, false, life);
    }
    return false;
}

bool FootRobot::fightBoss() {
    const Actor* const boss = w_->find(Actor::BOSS);
    if (!boss) return false;
    fight(*boss);
    return false;
}

// ---- walking ----

Angle FootRobot::yawTo(Spot s) const { return way(me_->x, me_->z, fixed(s.x), fixed(s.z)).yaw; }
int FootRobot::off(Angle yaw) const { return (int16_t)(Angle)(yaw - me_->yaw); }

void FootRobot::turnTo(Angle yaw, int near) {
    const int o = off(yaw);
    if (std::abs(o) > near) press(o > 0 ? RIGHT : LEFT);
}

void FootRobot::lookAtFloor(uint32_t into, double radius) {
    floor_.look(*w_, into, radius);
    for (const auto& a : w_->actors()) {
        if (!a || a.get() == me_ || a->flags & Actor::DEAD) continue;
        if (a->radius) floor_.avoid(spot(*a), units(a->radius) + 14, 300);
        else if (isRobot(*a)) floor_.avoid(spot(*a), 40, 60);
    }
    for (const Object& o : w_->room().objects) {
        if (const auto* m = std::get_if<FloorMine>(&o.is); m && o.kind == Object::MINE)
            floor_.avoid(spot(m->x, m->z), units(m->trigger) + 8, 1000);
        if (const auto* g = std::get_if<ScanGun>(&o.is); g && o.kind == Object::SCAN_GUN && g->life > 0)
            floor_.avoid(spot(g->x, g->z), units(g->range), 10);
    }
    for (Spot s : bad_) floor_.avoid(s, 14, 400);
}

bool FootRobot::walk(const FloorPath::Wanted& wanted, uint32_t into, bool& there) {
    there = false;
    if (into != into_) way_.clear();
    into_ = into;
    if (clock_ < noWayUntil_) return false;
    if (way_.empty() || ++pathAge_ >= REPLAN) {
        bool found = false;
        for (double radius : {11.0, 9.0, 6.5, 3.0}) {
            lookAtFloor(into, radius);
            if ((found = floor_.find(here(), wanted, way_))) break;
        }
        pathAge_ = 0;
        noWay_ = found ? 0 : noWay_ + 1;
        if (!found) {
            noWayUntil_ = clock_ + 10;  // looking everywhere takes long
            if (since_ % 100 == 99) news = "no way from " + std::to_string((int)here().x) + "," + std::to_string((int)here().z);
            return false;
        }
    }
    there = way_.empty();
    if (!there) follow();
    return true;
}

bool FootRobot::walkNear(Spot s, double distance, bool& there) {
    return walk([=](Spot at, int) { return apart(at, s) < distance; }, 0, there);
}

void FootRobot::follow() {
    // Nothing moves him: something is there that the map does not show.
    if (clock_ % 30 == 0) {
        still_ = apart(before_, here()) < 4 ? still_ + 1 : 0;
        before_ = here();
        if (still_ >= 2) {
            shake_ = 8 + (int)(dice_() % 12);
            shakeTo_ = (int)(dice_() % 3);
            still_ = 0;
            way_.clear();
        }
    }
    if (shake_ > 0) {
        shake_--;
        press(shakeTo_ == 0 ? BACK : FORWARD);
        if (shakeTo_) press(shakeTo_ == 1 ? LEFT : RIGHT);
        return;
    }
    if (pressWouldHit()) return;
    while (way_.size() > 1 && apart(here(), way_[0]) < 6) way_.erase(way_.begin());
    if (way_.empty()) return;
    if (deadlyNear(100) && !floor_.low(here())) return balance();  // a step that has begun goes on
    size_t to = 0;
    const double far = deadlyNear(30) ? 40 : 200;
    while (to + 1 < way_.size() && apart(here(), way_[to + 1]) < far && (far < 50 || floor_.straight(here(), way_[to + 1]))) to++;
    const Spot s = way_[to];
    const int o = std::abs(off(yawTo(s)));
    turnTo(yawTo(s), 0x480);
    bool low = floor_.low(here());
    for (size_t i = 0; i < way_.size() && apart(here(), way_[i]) < 30; i++) low |= floor_.low(way_[i]);
    if (low) press(CROUCH);
    const double safe = safeAhead();
    if (o < (safe < 45 ? 0x900 : 0x2800)) press(FORWARD);
    if (o < 0x1800 && apart(here(), s) > 40 && !low && !deadlyNear(220)) press(RUN);  // running goes on for long
}

// Close to a place that kills: he only turns by whole steps, so he faces the way ahead as well as they allow, and steps
// to the side until walking straight on keeps him safe.
void FootRobot::balance() {
    constexpr int STEP = 0x800;  // of a turn
    constexpr double AHEAD = 45, SIDE = 4;
    size_t to = 0;
    while (to + 1 < way_.size() && apart(here(), way_[to + 1]) < AHEAD) to++;
    const Angle want = (Angle)((yawTo(way_[to]) + STEP / 2) & ~(STEP - 1));
    if (off(want) != 0) return turnTo(want, 0);
    const double go = std::min(apart(here(), way_[to]), AHEAD);
    if (safeRay(want, 0) >= go) return press(FORWARD);
    const double left = safeRay(want, -SIDE), right = safeRay(want, SIDE);
    if (std::max(left, right) <= safeRay(want, 0)) return press(FORWARD);  // nothing better: slowly on
    press(SIDESTEP);
    press(left > right ? LEFT : RIGHT);
}

// How far straight on along `yaw`, from a place so far to his right (or left, below 0), nothing kills.
double FootRobot::safeRay(Angle yaw, double side) const {
    constexpr double FAR = 100;
    const double dx = units(sine(yaw)), dz = -units(cosine(yaw));
    const double x = here().x - dz * side, z = here().z + dx * side;
    for (double d = 0; d < FAR; d += 2)
        if (w_->floorAt(fixed(x + dx * d), fixed(z + dz * d)).kind == Colour::DeadlyColour) return d;
    return FAR;
}

bool FootRobot::deadlyNear(double distance) const {
    for (double d = 10; d <= distance; d += 10)
        for (int a = 0; a < 16; a++)
            if (w_->floorAt(fixed(here().x + d * units(sine((Angle)(a << 12)))), fixed(here().z + d * units(cosine((Angle)(a << 12))))).kind == Colour::DeadlyColour)
                return true;
    return false;
}

// How far he can go on the way he looks until something kills him.
double FootRobot::safeAhead() const {
    constexpr double FAR = 100;
    const double dx = units(sine(me_->yaw)), dz = -units(cosine(me_->yaw));
    for (double d = 0; d < FAR; d += 6)
        for (double side : {-10.0, 0.0, 10.0})
            if (w_->floorAt(fixed(here().x + dx * d - dz * side), fixed(here().z + dz * d + dx * side)).kind == Colour::DeadlyColour)
                return d;
    return FAR;
}

// On a conveyor that takes him under a press: whether it would come down on him if he walked on now. While he stands he
// gets there later.
bool FootRobot::pressWouldHit() const {
    constexpr double STEP = 13.9;       // walking along with it, in a picture
    constexpr int CYCLE = 24, DOWN = 3;  // pictures; so long it is down
    constexpr double SECOND = 1615;      // from here on it is the other one
    auto kind = [&](double x) { return w_->floorAt(fixed(x), me_->z).kind; };
    const double x = here().x;
    if (kind(x) != Colour::Conveyor || w_->files.frames(5) != CYCLE) return false;
    double from = x;
    while (from < x + 800 && kind(from) == Colour::Conveyor) from += 4;
    if (kind(from) != Colour::Press) return false;
    double to = from;
    while (kind(to) == Colour::Press) to += 4;
    const int down = from < SECOND ? 3 : 8;
    for (int t = (int)((from - x) / STEP) - 2; t <= (int)((to - x) / STEP) + 3; t++)
        if (const int f = (w_->files.frame[5] + t + CYCLE) % CYCLE; f >= down && f < down + DOWN) return true;
    return false;
}

// ---- shooting ----

const Actor* FootRobot::pickEnemy(double far) const {
    const Actor* best = nullptr;
    double nearest = far;
    for (const auto& a : w_->actors()) {
        if (!a || a->flags & Actor::DEAD) continue;
        if (a.get() == leaveAlone_ && clock_ < leaveUntil_) continue;
        const bool robot = isRobot(*a);
        if (!robot && !(isFighter(*a) && a->life > 0)) continue;
        const double d = apart(here(), spot(*a)) * (robot ? 1.8 : 1);
        if (d >= nearest || !w_->sees(me_->x, me_->z, a->x, a->z)) continue;
        best = a.get();
        nearest = d;
    }
    return best;
}

bool FootRobot::draw() {
    if (me_->armed()) return true;
    if (!me_->changesGun()) press(DRAW_GUN);
    return false;
}

// Of all enemies here together.
int64_t FootRobot::livesLeft() const {
    int64_t sum = 0;
    for (const auto& a : w_->actors()) {
        if (a && isFighter(*a)) sum += a->life + static_cast<const Fighter3D&>(*a).shield;
        if (a && a->type == Actor::BOSS) sum += a->life;
    }
    for (const Object& o : w_->room().objects) {
        if (const auto* r = std::get_if<Robot3D>(&o.is)) sum += r->life;
        if (const auto* r = std::get_if<RobotGunner>(&o.is)) sum += r->life;
    }
    return sum;
}

// Where the shots are that come for him: the side to roll to, or 0. A shot takes no turns.
int FootRobot::dodge() {
    constexpr double WIDE = 34;  // so near it hits him
    int side = 0;
    std::vector<Flying> now;
    for (const auto& a : w_->actors()) {
        if (!a || a->type != Actor::SHOT) continue;
        const Spot s = spot(*a);
        now.push_back({a.get(), s});
        const auto was = std::ranges::find(shots_, a.get(), &Flying::shot);
        if (was == shots_.end()) continue;
        const double vx = s.x - was->at.x, vz = s.z - was->at.z, speed = std::hypot(vx, vz);
        if (speed < 5) continue;
        const double dx = here().x - s.x, dz = here().z - s.z, along = (dx * vx + dz * vz) / speed;
        const double across = (dx * vz - dz * vx) / speed;  // over 0: he is to the left of its way, as it flies
        if (along < speed * 2 || along > speed * 14 || std::abs(across) > WIDE) continue;
        side = across > 0 ? 1 : -1;
        // Its left is his right when they face each other.
        const double facing = units(sine(me_->yaw)) * vx - units(cosine(me_->yaw)) * vz;
        if (facing > 0) side = -side;
    }
    shots_ = std::move(now);
    return side;
}

void FootRobot::fight(const Actor& a) {
    if (!draw()) return;
    if (std::getenv("DODGE") && dodge_ && apart(here(), spot(a)) > 120 && !deadlyNear(120)) {
        press(SIDESTEP);
        press(RUN);
        press(dodge_ > 0 ? RIGHT : LEFT);
        return;
    }
    // A wall can be between them that only stops shots: then he goes on and tries it later from somewhere else.
    if (const int64_t left = livesLeft(); &a != enemy_ || left != enemyLife_) {
        enemy_ = &a;
        enemyLife_ = left;
        fighting_ = 0;
    } else if (++fighting_ > 70) {
        leaveAlone_ = &a;
        leaveUntil_ = clock_ + 100;
        enemy_ = nullptr;
        bad_.push_back(here());
    }
    // A step that has begun goes on, so he must not turn in it beside something deadly.
    if (moved_ < 1 || !deadlyNear(80)) turnTo(yawTo(spot(a)));
    press(FIRE);
    way_.clear();
}

// Whether a shot from there goes to a thing: its light must not end before, and things that are not round are only aimed
// at when they are neither too high nor too low, and not around the north.
bool FootRobot::canHit(Spot from, double floor, Spot s, double height, bool round) const {
    const double d = apart(from, s);
    if (d < 30 || !w_->sees(fixed(from.x), fixed(from.z), fixed(s.x), fixed(s.z))) return false;
    if (round) return true;
    const Angle yaw = way(fixed(from.x), fixed(from.z), fixed(s.x), fixed(s.z)).yaw;
    return std::abs(height - floor - GUN_HEIGHT) < d * 0.15 && yaw > 0x500 && yaw < 0xfb00;
}

bool FootRobot::isBad(Spot s) const {
    return std::ranges::any_of(bad_, [&](Spot b) { return apart(s, b) < 25; });
}

bool FootRobot::shootAt(Spot s, double height, bool round, int64_t life) {
    if (life != lastLife_) useless_ = 0;
    lastLife_ = life;
    auto good = [&](Spot at, double floor) {
        return canHit(at, floor, s, height, round) && !isBad(at);
    };
    if (good(here(), units(me_->y))) {
        if (!draw()) return true;
        way_.clear();
        turnTo(yawTo(s), 0x420);
        press(FIRE);
        if (++useless_ > 90) {
            useless_ = 0;
            bad_.push_back(here());
        }
        return true;
    }
    bool there = false;
    return walk([&](Spot at, int colour) { return good(at, units(w_->room().colours[(size_t)colour].height)); }, 0, there);
}

// ---- screens ----

void FootRobot::terminal() {
    if (!w_->terminals || goal_ >= goals_.size()) return;
    Terminals& t = *w_->terminals;
    const Goal& g = goals_[goal_];
    if (presses_ < 0) presses_ = t.presses();
    if (t.presses() != presses_) {  // it was understood
        presses_ = t.presses();
        button_ = false;
        const int times = press_ < g.presses.size() ? g.presses[press_].times : 1;
        if (++pressed_ >= times) {
            pressed_ = 0;
            press_++;
        }
        return;
    }
    if (button_) {  // let go for a picture, in case it was held for too long
        button_ = false;
        return;
    }
    int x, y;
    bool there = false;
    const bool done = g.what != Goal::Use || press_ >= g.presses.size();
    bool found = !done && t.find(g.presses[press_].act, g.presses[press_].value, x, y, there);
    if (done) found = t.find(TerminalAct::LEAVE, -1, x, y, there) || t.find(TerminalAct::BACK_PAGE, -1, x, y, there);
    if (!found) return;
    if (there) {
        in_->fire = button_ = true;
    } else {
        in_->moved = true;
        in_->x = x;
        in_->y = y;
    }
}

void FootRobot::playKey() {
    const int steps = w_->audioKey->stepsToNote();
    if (steps < 0) return;
    press(steps == 0 ? USE : steps > 3 ? LEFT : RIGHT);
}

void FootRobot::truck() {
    if (!w_->targets) {
        if (clock_ % 2) press(USE);
        return;
    }
    in_->fire = true;
    for (const Mask::Shape& s : w_->targets->shapes) {
        int64_t n = 0, x = 0, y = 0;
        for (int j = 0; j < s.h; j++)
            for (int i = 0; i < s.w; i++)
                if (s.has(s.x + i, s.y + j)) n++, x += i, y += j;
        if (!n) continue;
        in_->moved = true;
        in_->x = s.x + (int)(x / n);
        in_->y = s.y + (int)(y / n);
        return;
    }
}
