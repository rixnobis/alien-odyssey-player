// The guns on the walls: one that looks to and fro, and one behind a flap that waits for somebody in its light beams.
#include <algorithm>

#include "things.h"
#include "weapons.h"

namespace foot {

namespace {

// Which animation comes next: a table of [wish][posture], and for each animation {posture after it, wish it fulfils}.
constexpr uint32_t NEXT = 0xbcfdc, ANIMATIONS = 0xbd000;
constexpr int POSTURES = 6, ENTRY = 7;
constexpr int FALLS_APART = 7, BROKEN = 8;  // animations
constexpr int TURN = 0x222;                 // for each picture
constexpr int WHOLE_TURN = 0xfff0;

enum Wish { Rest = 0, Close = 1, Look = 2, ShootLeft = 3, ShootRight = 4 };

// What both guns have.
class WallGun : public Thing {
  public:
    WallGun(World& w, Type t, Models model) : Thing(w, t, 0), body_(w.models.take(model)) {}
    ~WallGun() override {
        world.stopSound(sound_);
        world.models.release(body_);
    }

  protected:
    Instance* body_;
    Node *left_ = nullptr, *right_ = nullptr;
    World::Sound sound_;
    int posture_ = 0, wish_ = Rest, animation_ = 0;
    int aim_ = 0;  // may be more than a whole turn

    void begin(int animation) {
        body_->start(animation_ = animation);
        world.models.show(*body_);
        left_ = body_->part("left_muzz");
        right_ = body_->part("right_muzz");
    }
    int entry(int offset) const {
        return world.program.byteAt(ANIMATIONS + (uint32_t)(animation_ * ENTRY + offset));
    }
    void startWished() {
        animation_ = world.program.byteAt(NEXT + (uint32_t)(posture_ + wish_ * POSTURES));
        body_->start(animation_);
    }
    void breakDown() {
        body_->start(FALLS_APART);
        world.stopSound(sound_);
    }
    // Shows the next picture, and shoots if it says so.
    void show(Fix x, Fix y, Fix z) {
        const uint8_t events = body_->step().events;
        if (events & SHOOT && left_) shoot(*left_);
        if (events & SHOOT_2 && right_) shoot(*right_);
        if (events & (SHOOT | SHOOT_2)) world.sound(0x14, &body_->root, 0, &sound_);
        body_->root.matrix = Matrix::turnedY((Angle)~(aim_ + TURN_HALF));
        body_->root.matrix.setPlace({x, y, z});
    }

  private:
    void shoot(const Node& muzzle) { foot::shoot(world, *this, muzzle, (Angle)aim_); }
};

// ---- the one that looks to and fro ----

class Scanner : public WallGun {
  public:
    Scanner(World& w, ScanGun& gun) : WallGun(w, SCAN_GUN, Models::Weapons2), gun_(gun) {
        from_ = (Angle)gun.from;
        to_ = (Angle)gun.to;
        if (to_ < from_) to_ += WHOLE_TURN;
        aim_ = (to_ - from_) / 2 + from_;
        begin(2);
    }
    void run() override;
    Target aimedAt() override {
        return {{gun_.x, gun_.y, gun_.z}, 0, gun_.state == Broken ? nullptr : &gun_.life, false};
    }

  private:
    enum State { TurnsLeft, TurnsRight, Follows, Broken };
    ScanGun& gun_;
    int from_, to_;

    int seen() const;
    void turn(int seen);
    void choose(bool sees);
};

// The direction of the player, or 0 when he is not to be seen. It sees through walls.
int Scanner::seen() const {
    const Actor* p = world.psaph();
    const Way to = way(gun_.x, gun_.z, p->x, p->z);
    if (to.distance >= gun_.range) return 0;
    if (to.yaw < from_) return to.yaw + WHOLE_TURN < to_ ? to.yaw + WHOLE_TURN : 0;
    return to.yaw < to_ ? to.yaw : 0;
}

void Scanner::turn(int seen) {
    switch (gun_.state) {
        case TurnsLeft:
            if (from_ < aim_) {
                aim_ -= TURN;
            } else {
                gun_.state = TurnsRight;
                aim_ += TURN;
            }
            break;
        case TurnsRight:
            if (aim_ < to_) {
                aim_ += TURN;
            } else {
                gun_.state = TurnsLeft;
                aim_ -= TURN;
            }
            break;
        case Follows:
            if (!seen) gun_.state = TurnsRight;
            else if (seen - aim_ >= TURN) aim_ += TURN;
            else if (aim_ - seen >= TURN) aim_ -= TURN;
            return;
        default:
            return;
    }
    if (seen) {
        gun_.state = Follows;
        wish_ = ShootLeft;
    }
}

void Scanner::choose(bool sees) {
    posture_ = entry(0);
    if (entry(1) == wish_ && (wish_ == ShootLeft || wish_ == ShootRight))
        wish_ = !sees ? Rest : wish_ == ShootLeft ? ShootRight : ShootLeft;
    startWished();
}

void Scanner::run() {
    if (!awake()) return;
    if (gun_.state != Broken && flags & HIT) {
        if (gun_.life < 1) {
            gun_.state = Broken;
            breakDown();
        }
        flags ^= HIT;
    }
    const int at = seen();
    turn(at);
    if (body_->atEnd()) {
        if (gun_.state == Broken) body_->start(BROKEN);
        else choose(at != 0);
    }
    show(gun_.x, gun_.y, gun_.z);
}

// ---- the one behind the flap ----

// Of two directions, the smaller one gets a whole turn more if that is the shorter way between them.
void shorterWay(Angle a, Angle b, int& forA, int& forB) {
    if ((Angle)(a - b) <= TURN_HALF) {
        if (a < b) {
            forA += WHOLE_TURN;
            forB = b;
        }
    } else if (b < a) {
        forB += WHOLE_TURN;
        forA = a;
    }
}

class Hidden : public WallGun {
  public:
    Hidden(World& w, BeamGun& gun);
    void run() override;
    Target aimedAt() override {
        return {{gun_.x, gun_.y, gun_.z}, 0, gun_.state == Open ? &gun_.life : nullptr, false};
    }

  private:
    enum State { Opens, Closes, Open, Closed, Broken };
    enum Turning { Still, ToPlayer, Back };
    BeamGun& gun_;
    int slot_, frames_, frame_ = 0;  // the flap
    Turning turning_ = Still;
    int goal_;
    Fix points_[4];              // the turn is a curve through these
    static constexpr uint32_t STEP = 0x5555;
    uint32_t time_ = ONE - STEP;  // between two of them
    int shots_;

    void flap();
    void trip();
    void turn();
    void choose();
    void aimFrom(int angle) {
        for (Fix& p : points_) p = angle;
    }
    const Colour& wire(int n) const { return world.room().colours[(size_t)n % Room::COLOURS]; }
};

Hidden::Hidden(World& w, BeamGun& gun) : WallGun(w, BEAM_GUN, Models::Weapons), gun_(gun), shots_(gun.shots) {
    slot_ = w.files.slotOfKind(gun.part);
    frames_ = w.files.frames(slot_);
    if (gun.state != Broken) {
        gun.state = Closed;
        posture_ = 1;
        wish_ = Close;
        begin(6);
    } else {
        frame_ = frames_ - 1;
        posture_ = 5;
        begin(BROKEN);
    }
    aim_ = goal_ = (Angle)gun.angle;
    aimFrom(aim_);
}

// Somebody is in one of the beams.
void Hidden::trip() {
    const Actor* who = wire(gun_.wire1).standing;
    if (!who) who = wire(gun_.wire2).standing;
    if (!who) {
        frame_ = 0;
        return;
    }
    gun_.state = Opens;
    world.sound(0x40, &body_->root, 0, &sound_);
    if (who->type != PSAPH) return;
    goal_ = way(gun_.x, gun_.z, who->x, who->z).yaw;
    shorterWay((Angle)goal_, (Angle)gun_.angle, goal_, aim_);
    aimFrom(aim_);
}

void Hidden::flap() {
    switch (gun_.state) {
        case Opens:
            if (frame_ == frames_ - 1) {
                gun_.state = Open;
                wish_ = Rest;
                turning_ = ToPlayer;
                world.sound(0x42, &body_->root, 0, &sound_, true);
            } else {
                frame_ = std::min(frame_ + 2, frames_ - 1);
            }
            break;
        case Closes:
            aimFrom((Angle)gun_.angle);
            if (frame_ == 0) gun_.state = Closed;
            else frame_ = std::max(frame_ - 2, 0);
            break;
        case Open:
            frame_ = frames_ - 1;
            break;
        case Closed:
            trip();
            break;
        case Broken:
            if (frame_ != frames_ - 1) frame_++;
            break;
        default:
            break;
    }
    if (slot_ >= 0) world.files.frame[slot_] = frame_;
}

void Hidden::turn() {
    if (turning_ != Still) {
        time_ += STEP;
        if (time_ > 0xffff) {
            time_ &= 0xffff;
            for (int i = 0; i < 3; i++) points_[i] = points_[i + 1];
            points_[3] = goal_;
            if (points_[0] == goal_) {
                wish_ = turning_ == ToPlayer ? ShootLeft : Close;
                if (turning_ == Back) turning_ = Still;
            }
        }
    }
    aim_ = spline((Angle)time_, points_);
}

void Hidden::choose() {
    posture_ = entry(0);
    if (entry(1) == wish_) {
        if (wish_ == Close) {
            gun_.state = Closes;
            world.sound(0x41, &body_->root, 0, &sound_);
        } else if (wish_ >= Look && wish_ <= ShootRight) {
            if (--shots_ == 0) {
                turning_ = Back;
                world.sound(0x42, &body_->root, 0, &sound_, true);
                shots_ = gun_.shots;
                goal_ = (Angle)gun_.angle;
                if (aim_ > WHOLE_TURN) aim_ -= WHOLE_TURN;
                shorterWay((Angle)goal_, (Angle)aim_, goal_, aim_);
                aimFrom(aim_);
                wish_ = Rest;
            } else if (wish_ != Look) {
                wish_ = wish_ == ShootLeft ? ShootRight : ShootLeft;
            }
        }
    }
    startWished();
}

void Hidden::run() {
    if (!awake()) return;
    if (gun_.state != Broken && flags & HIT) {
        if (gun_.life < 1) {
            gun_.state = Broken;
            breakDown();
        }
        flags ^= HIT;
    }
    flap();
    if (gun_.state == Broken) {
        if (body_->atEnd()) body_->start(BROKEN);
    } else {
        turn();
        if (body_->atEnd()) choose();
    }
    show(gun_.x, gun_.y, gun_.z);
}

}  // namespace

void makeScanGun(World& w, ScanGun& gun) { w.add<Scanner>(gun); }
void makeBeamGun(World& w, BeamGun& gun) { w.add<Hidden>(gun); }

}  // namespace foot
