#include "robots.h"

#include <algorithm>

#include "makers.h"
#include "weapons.h"

namespace foot {

namespace {

// Which animation comes next: a table of [wish][state], and for each animation {state after it, wish it fulfils}.
constexpr uint32_t NEXT = 0xbcf8c, ANIMATIONS = 0xbcf9c;
constexpr int STATES = 4, ENTRY = 7;
constexpr int ATTACK = 4, BREAK = 8;  // animations
constexpr int SPIN = 0x444, SPIN_OF_GUNS = 0x2d8;  // for each picture
constexpr Fix ATTACK_HEIGHT = fix(36), MOST_HARM = fix(10);
constexpr const char* GUNS[4] = {"gun-muzz1", "gun-muzz2", "gun-muzz3", "gun-muzz4"};
constexpr int HUM = 0x1c, HUM_OF_ATTACK = 0x1d, BREAKS = 0x1e;

void moveOn(Fix (&p)[4]) { std::copy(p + 1, p + 4, p); }

}  // namespace

FloatingRobot::FloatingRobot(World& w, Object& o, Robot3D& r)
    : Actor(w, INCAPACITATOR, PUSHED | KNOWN), object_(o),
      record_{r.life, r.point, r.mode, r.frames, r.range, r.path, nullptr},
      body_(w.models.take(Models::Incapacitator)) {
    radius = fix(5);
    begin();
}

FloatingRobot::FloatingRobot(World& w, Object& o, RobotGunner& r)
    : Actor(w, INCAPGUNNER, PUSHED | KNOWN), object_(o),
      record_{r.life, r.point, r.mode, r.frames, r.range, r.path, &r.angle}, body_(w.models.take(Models::IncapGunner)) {
    begin();
    for (int i = 0; i < 4; i++) guns_[i] = body_->part(GUNS[i]);
}

FloatingRobot::~FloatingRobot() {
    world.stopSound(sound_);
    world.models.release(body_);
}

void FloatingRobot::begin() {
    step_ = (Angle)(0x10000 / std::max(record_.frames, 1));
    phase_ = 0x10000u - step_;
    // Only x says whether a point is used.
    const auto used = [](const WayPoint& p) { return p.x != 0; };
    const Path& path = record_.path;
    const auto first = std::find_if(path.begin(), path.end(), used);
    if (first != path.end()) {
        first_ = (int)(first - path.begin());
        last_ = (int)(path.rend() - std::find_if(path.rbegin(), path.rend(), used)) - 1;
    }
    body_->start(animation_);
    world.models.show(*body_);
    for (int i = 0; i < 3; i++) nextPoint();
}

WayPoint FloatingRobot::point(int n) const {
    return n >= 0 && (size_t)n < record_.path.size() ? record_.path[(size_t)n] : WayPoint{};
}

void FloatingRobot::start(int animation) {
    animation_ = animation;
    body_->start(animation);
}

void FloatingRobot::hurt(Fix damage, Fix fromX, Fix fromZ) {
    record_.life -= damage;
    flags |= HIT;
    attackerX_ = fromX;
    attackerZ_ = fromZ;
}

void FloatingRobot::patrol() {
    int &n = record_.point, &mode = record_.mode;
    n += mode == ToAndFro || mode == Around ? 1 : -1;
    if (const WayPoint p = point(n); (p.x == 0 && p.z == 0) || n < 0) {
        switch (mode) {
            case ToAndFro:
                mode = FroAndTo;
                n -= 2;
                break;
            case FroAndTo:
                mode = ToAndFro;
                n += 2;
                break;
            case Around:
                n = first_;
                break;
            case AroundBack:
                n = last_;
                break;
        }
    }
    const WayPoint p = point(n);
    xs_[3] = p.x;
    zs_[3] = p.z;
    ys_[3] = add(p.y, world.height(p.x, p.z));
}

void FloatingRobot::nextPoint() {
    moveOn(xs_);
    moveOn(zs_);
    moveOn(ys_);
    const bool stays = record_.aim != nullptr;  // on its path, also in an attack
    if (attackerX_) {
        if (!stays) {
            xs_[3] = attackerX_;
            zs_[3] = attackerZ_;
            ys_[3] = add(world.height(attackerX_, attackerZ_), ATTACK_HEIGHT);
        }
        attackerX_ = attackerZ_ = 0;
        if (state_ != Attacks) {
            harmed_ = 0;
            world.sound(HUM_OF_ATTACK, &body_->root, 0, &sound_, true);
            wish_ = state_ = Attacks;
            start(ATTACK);
        }
        attackLeft_ = 2;
    } else if (attackLeft_) {
        attackLeft_--;
        if (!stays) {
            xs_[3] = xs_[2];
            zs_[3] = zs_[2];
            ys_[3] = ys_[2];
        }
    } else {
        if (!sound_.id) world.sound(HUM, nullptr, 0, &sound_, true);
        else if (state_ == Attacks) world.sound(HUM, &body_->root, 0, &sound_, true);
        wish_ = Patrols;
        if (!stays) patrol();
    }
    if (stays) patrol();
    world.moveSound(sound_, {0, 64});
}

void FloatingRobot::look(const Actor& psaph) {
    if (record_.range && way(x, z, psaph.x, psaph.z).distance < record_.range && state_ == Patrols) {
        attackerX_ = psaph.x;
        attackerZ_ = psaph.z;
    }
    phase_ += step_;
    if (phase_ < 0x10000) return;
    phase_ &= 0xffff;
    if (record_.mode != Gone) nextPoint();
}

void FloatingRobot::touch(Actor& psaph) {
    const Fix distance = way(x, z, psaph.x, psaph.z).distance;
    const unsigned side = World::sideOf(psaph.x, psaph.z, x, z, psaph.yaw);
    if (state_ == Patrols && distance < add(psaph.radius, fix(5))) {
        psaph.flags |= side | HIT;
        psaph.life -= fix(2);
    } else if (state_ == Attacks && distance < add(psaph.radius, fix(10))) {
        psaph.flags |= side << 4 | HIT;  // thrown to the ground
        if (harmed_ < MOST_HARM) {
            psaph.life -= fix(3);
            harmed_ += fix(3);
        }
    }
}

void FloatingRobot::shootAround() {
    constexpr int TURNS[4] = {0, TURN_QUARTER, TURN_HALF, -0x400c};
    for (int i = 0; i < 4; i++)
        if (guns_[i]) shoot(world, *this, *guns_[i], (Angle)(*record_.aim + TURNS[i]));
}

void FloatingRobot::run() {
    if (!awake()) return;
    Actor* const psaph = world.psaph();
    if (!psaph) return;
    if (record_.mode != Gone) {
        if (flags & HIT) {
            if (record_.life < 1) {
                flags |= DEAD;
                record_.mode = Gone;
                wish_ = state_ = Falls;
                start(BREAK);
                world.sound(BREAKS, &body_->root, 0, &sound_);
                world.sayGotcha();
            } else {
                flags &= ~HIT;
            }
        }
        // The one with guns moves on once more.
        if (record_.mode != Gone || record_.aim) look(*psaph);
    }
    x = spline((Angle)phase_, xs_);
    z = spline((Angle)phase_, zs_);
    y = spline((Angle)phase_, ys_);
    if (record_.mode != Gone) touch(*psaph);

    if (body_->atEnd()) {
        const uint32_t entry = ANIMATIONS + (uint32_t)(animation_ * ENTRY);
        state_ = world.program.byteAt(entry);
        if (world.program.byteAt(entry + 1) == wish_ && state_ == Falls) {
            object_.kind = Object::FREE;
            return world.remove(*this);
        }
        start(world.program.byteAt(NEXT + (uint32_t)(state_ + wish_ * STATES)));
    }
    const Step s = body_->step();
    if (record_.aim) {
        if (attackLeft_) *record_.aim = (Angle)(*record_.aim + SPIN_OF_GUNS);
        if (s.events & SHOOT) shootAround();
    }
    body_->root.matrix = Matrix::turnedY(record_.aim ? (Angle)*record_.aim : yaw);
    body_->root.matrix.setPlace({x, y, z});
    world.moveSound(sound_, world.hear({x, y, z}));
    yaw += SPIN;
}

void makeRobot(World& w, Object& o) {
    const bool guns = o.kind == Object::INCAPGUNNER;
    if ((guns ? o.as<RobotGunner>().mode : o.as<Robot3D>().mode) == 4) o.kind = Object::FREE;
    else if (guns) w.add<FloatingRobot>(o, o.as<RobotGunner>());
    else w.add<FloatingRobot>(o, o.as<Robot3D>());
}

}  // namespace foot
