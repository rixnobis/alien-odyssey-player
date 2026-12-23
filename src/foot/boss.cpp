#include "boss.h"

#include <algorithm>

#include "makers.h"
#include "player.h"
#include "weapons.h"

namespace foot {

namespace {

// Which animation comes next: a table of [wish][posture], and for each animation {posture after it, wish it fulfils}.
constexpr uint32_t NEXT = 0xbdca8, ANIMATIONS = 0xbdce8;
constexpr int POSTURES = 8, ENTRY = 7;
constexpr int DEATH = 0x12;  // the animation

constexpr Fix REACH = fix(600);  // from the middle of the room
constexpr Fix HIGH = fix(80), LOWEST = fix(35), DOWN = -fix(80);
constexpr Fix MOST_HARM = fix(10);
constexpr const char* AROUND[7] = {"barrel01", "barrel02", "barrel03", "barrel04", "barrel05", "barrel06", "barrel07"};
constexpr int AROUND_YAWS[7] = {0x7ff8, -0x5b6b, -0x36f3, -0x1256, 0x1257, 0x36f4, 0x5b5b};
constexpr Power AROUND_POWER{fix(4), 2, 0x71c}, GUN_POWER{fix(5), 4, 0x71c};
constexpr int WINGS = 0x43, FALL_SOUND = 0x44, HURT = 0x45, SHOTS_AROUND = 0x16, SHOT_SOUND = 0x17;

template <class T>
void moveOn(T (&p)[4]) {
    std::copy(p + 1, p + 4, p);
}
template <class T>
bool all(const T (&p)[4], T v) {
    return std::all_of(p, p + 4, [v](T a) { return a == v; });
}

}  // namespace

Boss::Boss(World& w) : Actor(w, BOSS, KNOWN), body_(w.models.take(Models::Boss)) {
    w.level.beforeLastFight = w.player;
    life = w.stage.settings.hard ? fix(150) : fix(100);
    radius = WIDTH;
    yaw = 0xbff4;
    std::ranges::fill(yaws_, yaw);
    body_->start(animation_);
    w.models.show(*body_);
    for (int i = 0; i < 7; i++) around_[i] = body_->part(AROUND[i]);
    left_ = body_->part("BL-for.b01");
    right_ = body_->part("BL-for.br");
}

Boss::~Boss() {
    world.stopSound(shotSound_);
    world.stopSound(sound_);
    world.models.release(body_);
}

void Boss::start(int animation) {
    animation_ = animation;
    body_->start(animation);
}

void Boss::beHit() {
    if (life > 0) {
        flags &= ~HIT;
    } else if (stage_ == Fresh) {
        stage_ = Second;
        state_ = Tires;
        wish_ = Flying;
        life = fix(50);
        flags &= ~HIT;
        world.sound(HURT, &body_->root, 0, &sound_);
    } else {
        flags |= DEAD;
        state_ = Dies;
    }
}

// ---- where it flies to ----

void Boss::stay(Fix height) {
    xs_[3] = xs_[2];
    zs_[3] = zs_[2];
    ys_[3] = height;
    yaws_[3] = yaws_[2];
}

void Boss::turnTo(const Actor& psaph) { yaws_[3] = way(x, z, psaph.x, psaph.z).yaw; }

Way Boss::opposite(const Actor& psaph) const {
    const Way w = way(0, 0, psaph.x, psaph.z);
    return {(Angle)-w.yaw, REACH - w.distance};
}

int Boss::anyHeight() { return (world.random() % 100 - 50) * ONE + HIGH; }

void Boss::circle(const Actor& psaph) {
    const Way to = opposite(psaph);
    xs_[3] = mul(sine(to.yaw), to.distance);
    zs_[3] = mul(cosine(to.yaw), to.distance);
    ys_[3] = anyHeight();
    turnTo(psaph);
    if (count_ == 0) state_ = Circles;
}

void Boss::choose(const Actor& psaph) {
    const Way to = opposite(psaph);
    xs_[3] = add(mul(sine(to.yaw), to.distance), (world.random() % 100 - 50) * ONE);
    zs_[3] = add(mul(cosine(to.yaw), to.distance), (world.random() % 100 - 50) * ONE);
    ys_[3] = anyHeight();
    switch (world.random() % 20) {
        case 1: case 14:
            comeDown(psaph);
            break;
        case 2:
            wish_ = Folded;
            state_ = ShootsAround;
            xs_[3] = xs_[2];
            zs_[3] = zs_[2];
            ys_[3] = 0;
            count_ = 4;
            break;
        case 3:
            state_ = ShootsInTurn;
            count_ = world.random() % 4 + 4;
            wish_ = Left;
            break;
        case 4: case 5:
            state_ = ShootsBoth;
            count_ = world.random() % 4 * 2 + 8;
            wish_ = Both;
            break;
        case 6:
            state_ = ShootsLeft;
            count_ = world.random() % 4 + 4;
            wish_ = Left;
            break;
        case 7:
            state_ = ShootsRight;
            count_ = world.random() % 4 + 4;
            wish_ = Right;
            break;
        default:
            turnTo(psaph);
            break;
    }
}

void Boss::comeDown(const Actor& psaph) {
    wish_ = Folded;
    state_ = LaysMine;
    xs_[3] = add(psaph.x, (world.random() % 200 - 100) * ONE);
    zs_[3] = add(psaph.z, (world.random() % 200 - 100) * ONE);
    ys_[3] = HIGH;
    const Way to = way(0, 0, xs_[3], zs_[3]);
    if (to.distance <= REACH) return;
    const Angle a = (Angle)(TURN_HALF - to.yaw);
    xs_[3] = mul(sine(a), REACH);
    zs_[3] = mul(cosine(a), REACH);
}

void Boss::layMine() {
    if (xs_[0] != xs_[1] || xs_[0] != xs_[2]) return stay(HIGH);
    if (all(ys_, 0)) {
        wish_ = Flying;
        auto& objects = world.room().objects;
        const auto place = std::ranges::find(objects, Object::FREE, &Object::kind);
        if (place != objects.end()) {
            place->kind = Object::MINE;
            place->is = FloorMine{x, z, 0, fix(100), fix(25), fix(100), fix(10)};
            makeThing(world, *place);
            state_ = Rises;
        }
    }
    stay(0);
}

void Boss::shootAround() {
    if (!all(ys_, 0)) return stay(0);
    if (--count_ == 0) {
        state_ = Rises;
        wish_ = Flying;
    }
    for (int i = 0; i < 7; i++)
        if (around_[i]) shoot(world, *this, *around_[i], (Angle)(yaw + AROUND_YAWS[i]), AROUND_POWER);
    stay(0);
    yaws_[3] = yaws_[2] + TURN_QUARTER;
    world.sound(SHOTS_AROUND, &body_->root, 0, &shotSound_);
}

bool Boss::inTheMiddle() const { return all(xs_, 0) && all(zs_, 0); }

void Boss::tire() {
    const bool there = inTheMiddle();
    xs_[3] = zs_[3] = 0;
    yaws_[3] = yaws_[2];
    ys_[3] = there ? DOWN : HIGH;
    if (!there) return;
    wish_ = Sinking;
    if (y != LOWEST) return;
    wish_ = Helpless;
    std::ranges::fill(ys_, 0);
    state_ = Rests;
}

void Boss::die() {
    if (y != LOWEST) return stay(DOWN);
    std::fill(xs_ + 1, xs_ + 4, xs_[0]);
    std::fill(zs_ + 1, zs_ + 4, zs_[0]);
    posture_ = wish_ = Dead;
    start(DEATH);
    world.sound(FALL_SOUND, nullptr, 0, &sound_);
    world.moveSound(sound_, {126, 64});
    step_ = 0;
}

void Boss::nextPoint(const Actor& psaph) {
    moveOn(xs_);
    moveOn(zs_);
    moveOn(ys_);
    moveOn(yaws_);
    switch (state_) {
        case Circles:
            choose(psaph);
            break;
        case Rises:
            if (all(ys_, HIGH)) {
                state_ = Circles;
                anyHeight();  // not used, but it takes a number
            }
            stay(HIGH);
            break;
        case Lands:
            if (all(ys_, 0)) state_ = Rises;
            stay(0);
            break;
        case LaysMine:
            layMine();
            break;
        case ShootsAround:
            shootAround();
            break;
        case ShootsInTurn: case ShootsBoth: case ShootsLeft: case ShootsRight:
            circle(psaph);
            break;
        case Tires:
            tire();
            break;
        case Dies:
            die();
            break;
        case Rests:
            stay(ys_[2]);
            break;
    }
}

// ---- its turn ----

void Boss::touch(Psaph& psaph) {
    if (way(x, z, psaph.x, psaph.z).distance >= add(psaph.radius, WIDTH)) return;
    const Node* head = psaph.body->part("m-head");
    if (!head || add(world.height(x, z), y) >= ModelStore::toWorld(*head).m[3][1]) return;
    psaph.flags |= World::sideOf(psaph.x, psaph.z, x, z, psaph.yaw) << 4 | HIT;  // thrown to the ground
    if (harmed_ < MOST_HARM) {
        psaph.life -= fix(3);
        harmed_ += fix(3);
    }
    touching_ = 15;
}

// An animation is over.
void Boss::finish(const Actor& psaph) {
    const uint32_t entry = ANIMATIONS + (uint32_t)(animation_ * ENTRY);
    posture_ = world.program.byteAt(entry);
    if (world.program.byteAt(entry + 1) == wish_) {
        switch (posture_) {
            case Left:
                if (count_ == 0) wish_ = Flying;
                else if (state_ != ShootsLeft) wish_ = Right;
                break;
            case Right:
                if (count_ == 0) wish_ = Flying;
                else if (state_ != ShootsRight) wish_ = Left;
                break;
            case Both:
                if (count_ == 0) wish_ = Flying;
                break;
            case Sinking:
                count_ = 150;
                break;
            case Helpless:
                if (count_-- == 0) {
                    wish_ = Folded;
                    state_ = ShootsAround;
                    count_ = 4;
                    world.sound(WINGS, &body_->root, 0, &sound_, true);
                }
                break;
            case Dead:
                if (!(psaph.flags & DEAD) && stage_ != Over) {
                    stage_ = Over;
                    world.fadeOut([&w = world] { levelWon(w); }, true);
                }
                break;
        }
    }
    start(world.program.byteAt(NEXT + (uint32_t)(posture_ + wish_ * POSTURES)));
}

void Boss::shootFrom(const Node* gun) {
    if (gun) shoot(world, *this, *gun, yaw, GUN_POWER);
    count_--;
    world.sound(SHOT_SOUND, gun, 0, &shotSound_);
}

void Boss::run() {
    if (!awake()) return;
    Psaph* const psaph = static_cast<Psaph*>(world.psaph());
    if (!psaph) return;
    if (stage_ == Fresh) {  // the weaker the faster
        const Fix part = world.stage.settings.hard ? fix(30) : fix(20);
        static constexpr Angle STEPS[4] = {0x4000, 0x3333, 0x2aaa, 0x2492};
        for (int i = 4; i > 0; i--)
            if (life < part * i) step_ = STEPS[i - 1];
    }
    if (state_ != Dies && state_ != Rests && flags & HIT) beHit();
    phase_ += step_;
    if (phase_ > 0xffff) {
        phase_ &= 0xffff;
        nextPoint(*psaph);
    }
    if (state_ == Rests) {
        x = xs_[0];
        z = zs_[0];
        y = add(ys_[0], LOWEST);
        yaw = (Angle)yaws_[0];
    } else {
        const Angle t = (Angle)phase_;
        x = spline(t, xs_);
        z = spline(t, zs_);
        y = add(spline(t, ys_), LOWEST);
        yaw = (Angle)spline(t, yaws_);
    }
    if (y < LOWEST) {
        y = LOWEST;
        if (state_ == Tires && inTheMiddle()) wish_ = Helpless;
    }
    if (touching_ == 0) harmed_ = 0;
    else touching_--;
    if (state_ != Dies && state_ != Rests) touch(*psaph);

    if (body_->atEnd()) finish(*psaph);
    const Step s = body_->step();
    if (!sound_.id) world.sound(WINGS, &body_->root, 0, &sound_, true);
    Hearing h = world.hear(body_->root.matrix.place());
    h.volume = std::min(h.volume * 3 / 2, 126);
    world.moveSound(sound_, h);
    if (s.events & SHOOT) shootFrom(left_);
    if (s.events & SHOOT_2) shootFrom(right_);
    body_->root.matrix = Matrix::turnedY((Angle)(TURN_HALF - yaw));
    body_->root.matrix.setPlace({x, add(world.height(x, z), y), z});
}

void makeBoss(World& w) { w.add<Boss>(); }

}  // namespace foot
