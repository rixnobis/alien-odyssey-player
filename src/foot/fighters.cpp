#include "fighters.h"

#include "makers.h"
#include "walker.h"
#include "weapons.h"

namespace foot {

namespace {

// The original means 283.8 and 74.15, but forgets that its lengths are 16.16, so nobody is ever so near.
constexpr Fix NOWHERE = 283, NOWHERE_TOO = 74;

constexpr int TURN = 0xfff0, SHORT_TURN = 0xff3a;  // full ones, as they are counted

constexpr unsigned bits(std::initializer_list<int> all) {
    unsigned r = 0;
    for (const int i : all) r |= 1u << i;
    return r;
}

// ---- STAFF_WORKER and DAK_ESCORT: a gun in each arm ----

class ArmGunner : public Walker {
  public:
    ArmGunner(World& w, const Kind& kind, Fighter& record, const char* left, const char* right)
        : Walker(w, kind, record, left), left_(part(left)), right_(part(right)) {}

  protected:
    static constexpr Kind escort(Kind staff) {  // the same with other tables
        staff.type = ESCORT;
        staff.model = Models::Escort;
        staff.next = 0xbd900;
        staff.animations = 0xbda2b;
        staff.prizes = {{{Level::Armoury, 61, 0xa, true}, {}, {}}};
        return staff;
    }

    Node &left_, &right_;

    // The arms go up, then salvos of different kinds until the player is gone.
    int choose(int) override {
        if ((posture >= 3 && posture <= 6) || posture == 0xb) {
            wish = toPoint_ ? Nothing : Attack;
            if (!toPoint_) {
                static constexpr int SALVOS[] = {3, 5, 6}, LOW_SALVO = 4;
                posture = crouches() ? LOW_SALVO : SALVOS[world.random() % 3];
            }
        }
        return nextFor(wish, posture);
    }
};

class StaffWorker : public ArmGunner {
  public:
    static constexpr Kind KIND{
        .type = STAFF_WORKER, .model = Models::StaffWorker, .next = 0xbcb50, .animations = 0xbcc7b, .postures = 13,
        .stands = 0x10, .lies = 0xc, .settled = bits({0, 1, 2, 7, 8, 0xc}), .step = 0x5b0, .bend = 0x5b0, .circle = TURN,
        .facing = TURN_HALF, .oneWay = false, .turnLeft = 0x15, .radius = fix(12), .close = 0x56a3d7,
        .arrive = 0x362666, .depart = 0x362666, .punch = 3, .harm = fix(2.5), .fromFront = {10, 15},
        .fromBack = {11, 16}, .fromLeft = {12, 17}, .fromRight = {13, 18}, .space = fix(100), .brag = First,
        .stepSound = 4,
        .prizes = {{{Level::Commbunk, 29, 1}, {Level::Commbunk, 17, 6, true}, {}}}};

    StaffWorker(World& w, Fighter& r) : ArmGunner(w, KIND, r, "sw-larm-l", "sw-larm-r") {}

  private:
    void act(int s) override {
        if (s != Shoot) return Walker::act(s);
        wish = Attack;
        if (toPoint_ || way_.distance <= kind.close) state = Think;
    }

    void shoots(uint8_t events) override {
        if (events & SHOOT_2) fire(left_);
        if (events & SHOOT) fire(right_);
        if (events & (SHOOT | SHOOT_2)) world.sound(0x13, &body->root, surface, &sound_);
    }
};

class Escort : public ArmGunner {
    static constexpr Kind KIND = escort(StaffWorker::KIND);

  public:
    Escort(World& w, Fighter& r) : ArmGunner(w, KIND, r, "ES-larm-l", "ES-larm-r") {}

  private:
    void shoots(uint8_t events) override {
        if (events & SHOOT_2) shot(left_);
        if (events & SHOOT) shot(right_);
    }
    void shot(Node& arm) {
        fire(arm);
        world.sound(0x14, &arm, surface, &sound_);
    }
};

// ---- LIZARD: spits and bites, and goes under low ceilings ----

class Lizard : public Walker {
    static constexpr Kind KIND{
        .type = LIZARD, .model = Models::Lizard, .next = 0xbcd88, .animations = 0xbce64, .postures = 10, .stands = 0x20,
        .lies = 9, .settled = bits({0, 1, 2, 3, 4, 5, 8, 9}), .step = 0xaaa, .bend = 0xaaa, .circle = TURN,
        .facing = 0x8007, .oneWay = false, .turnLeft = 0x13, .radius = fix(6), .close = fix(48), .arrive = fix(24),
        .depart = fix(24), .punch = 3, .harm = fix(2.5), .fromFront = {}, .fromBack = {}, .fromLeft = {},
        .fromRight = {}, .space = 0, .brag = Last, .stepSound = 0, .prizes = {}};
    enum { Run = 4, Fight = 5, Idle = 6 };
    enum { Bite = 3, SpitOut = 4, Rest = 0x15 };

  public:
    Lizard(World& w, Fighter& r) : Walker(w, KIND, r, "LZ-hed"), head_(part("LZ-hed")), pause_(r.shots) {}

  private:
    static constexpr Fix FAR_POINT = fix(36);
    Node& head_;
    int pause_;          // pictures since it spat
    bool idles_ = false;  // next

    void atPoint() override {
        if (idles_) {
            state = Idle;
            wish = Rest;
        } else if (way_.distance > FAR_POINT) {
            state = Run;
            wish = 2;
        } else {
            Walker::atPoint();
        }
    }
    void atPlayer() override { state = Fight; }
    void turned() override { idles_ = chance(3); }
    void bumped() override { idles_ = true; }
    void walked() override {
        if (!chance(50)) return;
        rest();
        idles_ = true;
    }

    void act(int s) override {
        if (s == Run) {
            walk(FAR_POINT);
        } else if (s == Fight) {
            fight();
        } else if (s == Idle && animation == kind.stands) {
            state = Think;
            idles_ = world.random() % 2 != 0;
        }
    }

    void fight() {
        if (way_.distance < kind.close) wish = Bite;
        else if (record.shots < pause_) wish = SpitOut;
        if (body->length() - 2 <= body->frame) {
            const int a = off(way_.yaw);
            if ((a > kind.bend * 2 && a < kind.circle - kind.bend * 2) || toPoint_) rest();
        }
        if (animation != 0 || body->frame != 3) return;
        world.sound(0x19, &body->root, 0, &sound_);
        if (way_.distance < kind.close) hurtPlayer();
    }

    void fall() override {
        // Some of the flags stay wrong afterwards, as in the original, but a dead one is not asked for them.
        if (flags & HIT_FRONT) {
            static constexpr int WAYS[] = {15, 18, 10};
            animation = nextFor(WAYS[world.random() % 3], posture);
            flags ^= HIT_FRONT | THROWN_FRONT;
        }
        if (flags & HIT_BACK) {
            animation = nextFor(11, posture);
            flags ^= HIT_BACK | THROWN_BACK;
        }
        if (flags & HIT_LEFT) {
            animation = nextFor(13, posture);
            flags ^= HIT_LEFT | THROWN_LEFT;
        }
        if (flags & (HIT_RIGHT | THROWN_RIGHT)) {
            animation = nextFor(12, posture);
            flags ^= HIT_RIGHT | THROWN_RIGHT;
        }
    }

    int choose(int) override {
        static constexpr int FIRST_IDLE = 0x10, IDLES = 5;
        const int next = nextFor(wish, posture);
        return next == FIRST_IDLE ? FIRST_IDLE + world.random() % IDLES : next;
    }

    void throws(uint8_t events) override {
        record.state = state;
        if (!(events & SHOOT)) return;
        if (!toPoint_) yaw = way_.yaw;
        spit(world, *this, head_, yaw, divide(way_.distance, fix(7)), fix(5));
        pause_ = 0;
        world.sound(0x1b, &body->root, 0, &sound_);
    }

    void begins() override {
        pause_++;
        alarm = 0;  // it does not know who hit it
    }
    unsigned slideFlags() const override { return flags | LOW; }
    bool twoFeet() const override { return true; }
};

// ---- SOLDIER and CENTURIAN: look around, and shoot on their knees ----

class Gunman : public Walker {
  protected:
    // One of two ways to look around, with two things to look at. All numbers are animations.
    struct Look {
        int begin, middle, end;
        int one[3], other[3];
    };
    struct Habits {
        Look looks[2];
        int firstWish;            // of those that are only fulfilled on his knees
        int up;                   // the animation in which he gets up
        int fan;                  // the first animation of those listed in Fan
        bool lowersGun;           // before he gets up after single shots
        int sides[3], middle[5];  // what can come after a shot of the fan: see Fan
        int sidesCount, middleCount;
    };
    enum Fan { ShootLeft, ShootMiddle, ShootRight, Raise, Lower, LeftToMiddle, MiddleToRight, RightToMiddle,
               MiddleToLeft, Duck, Ducked, LowShot, DuckEnd, DuckedAgain, LowBurst,
               Again = -1, Leave = -2 };

    Gunman(World& w, const Kind& kind, Fighter& record, const char* prize, const char* gun, const Habits& habits)
        : Walker(w, kind, record, prize), gun_(part(gun)), habits_(habits) {}

    Node& gun_;
    const Habits& habits_;

  private:
    enum { LookAround = 7 };    // a state
    enum { AskToLook = 0x15 };  // a wish
    enum Looks { NotAgain = -1, No = 0, Yes = 1 };
    enum { AIM = 0x1d, AIMED_SHOT = 0x1e, BURST = 0x1f, LOWER_GUN = 0x20 };  // animations
    int looks_ = No;
    int shots_ = 0;  // in a row

    void atPoint() override {
        if (chance(2) && looks_ != NotAgain) {
            looks_ = Yes;
            state = LookAround;
            wish = AskToLook;
            return;
        }
        looks_ = No;
        Walker::atPoint();
    }

    int choose(int done) override {
        if (looks_ == Yes) return nextLook(animation);
        return posture == 3 ? nextShot(done - habits_.firstWish) : nextFor(wish, posture);
    }

    int nextLook(int now) {
        if (now == kind.stands) return habits_.looks[world.random() % 2].begin;
        for (const Look& l : habits_.looks) {
            if (now == l.begin) return l.middle;
            if (now == l.middle) {
                const int next[] = {l.middle, l.end, l.one[0], l.other[0]};
                return next[world.random() % 4];
            }
            if (now == l.end) {
                looks_ = chance(2) ? No : NotAgain;
                state = Think;
                return kind.stands;
            }
            for (const auto& at : {l.one, l.other}) {
                if (now == at[0]) return at[1];
                if (now == at[1]) return at[1 + world.random() % 2];
                if (now == at[2]) return l.middle;
            }
        }
        return now;
    }

    int stop() {
        shots_ = 0;
        posture = 0;
        wish = Nothing;
        return habits_.up;
    }

    // `done` tells which animation is over. There are single shots, bursts, a fan of shots into three directions, and low
    // ones for a player who crouches. The count of shots only starts again after the first two kinds.
    int nextShot(int done) {
        if (done < 0 || done > 18 || done == 5) return animation;
        const int fan = habits_.fan;
        const bool more = record.shots > shots_;
        posture = 3;
        wish = Attack;
        switch (done) {
            case 0: {  // is on his knees
                if (crouches()) return fan + Duck;
                const int all[] = {AIM, BURST, fan + Raise};
                return all[world.random() % 3];
            }
            case 1: return AIMED_SHOT;
            case 2:
                if (record.shots > ++shots_) return AIMED_SHOT;
                if (!habits_.lowersGun) return stop();
                shots_ = 0;
                return LOWER_GUN;
            case 3: return habits_.up;
            case 4: return record.shots / 2 > ++shots_ ? (int)BURST : stop();
            case 6:
                shots_++;
                return fan + ShootLeft + world.random() % 3;
            case 7: return fan + inFan(ShootLeft, LeftToMiddle, more);
            case 8: return fan + inFan(ShootMiddle, Leave, more);
            case 9: return fan + inFan(ShootRight, RightToMiddle, more);
            case 11: return fan + ShootLeft;
            case 12: return fan + ShootRight;
            case 14: return fan + Ducked;
            case 15: return fan + (world.random() % 2 ? LowBurst : LowShot);
            case 16: return fan + low(LowBurst, more);
            case 17: return fan + DuckedAgain;
            case 18: return fan + low(LowShot, more);
            default: return fan + ShootMiddle;
        }
    }

    int inFan(int shot, int leave, bool more) {
        if (!more) return Lower;
        const bool middle = shot == ShootMiddle;
        const int next = middle ? habits_.middle[world.random() % habits_.middleCount]
                                : habits_.sides[world.random() % habits_.sidesCount];
        if (next == Leave) return leave;
        if (next != Again) return next;
        shots_++;
        return shot;
    }

    int low(int shot, bool more) {
        if (!more) return DuckEnd;
        shots_++;
        return shot;
    }
};

class Soldier : public Gunman {
    static constexpr Kind KIND{
        .type = SOLDIER, .model = Models::Soldier, .next = 0xbd040, .animations = 0xbd1b1, .postures = 9,
        .stands = 0x10, .lies = 8, .settled = bits({0, 1, 2, 3, 4, 8}), .step = 0x5b0, .bend = 0x71c, .circle = TURN,
        .facing = TURN_HALF, .oneWay = false, .turnLeft = 0x13, .radius = fix(12), .close = 0x5523d7,
        .arrive = 0x2f4ccc, .depart = 0x362666, .punch = 3, .harm = fix(5), .fromFront = {11, 16},
        .fromBack = {10, 15}, .fromLeft = {13, 18}, .fromRight = {12, 17}, .space = fix(100), .brag = First,
        .stepSound = 6,
        .prizes = {{{Level::Commbunk, 51, 7, true}, {Level::Armoury, 24, 3}, {}}}};
    static constexpr Habits HABITS{
        .looks = {{0x2c, 0x2b, 0x33, {0x2d, 0x2e, 0x2f}, {0x32, 0x31, 0x30}},
                  {0x23, 0x22, 0x2a, {0x24, 0x25, 0x26}, {0x29, 0x28, 0x27}}},
        .firstWish = 0x16, .up = 0x21, .fan = 0x35, .lowersGun = true, .sides = {Again, Leave, Leave},
        .middle = {Again, Again, MiddleToLeft, MiddleToRight, MiddleToRight}, .sidesCount = 3, .middleCount = 5};

  public:
    Soldier(World& w, Fighter& r) : Gunman(w, KIND, r, "bottomleft", "rhingearm", HABITS) {}

  private:
    bool shot_ = false;  // in the last picture

    // Low ceilings stop him unless it is the player who crouches. So it is in the original.
    unsigned slideFlags() const override { return player_->flags; }

    void shoots(uint8_t events) override {
        const bool shot = events & SHOOT;
        if (shot) {
            int turned = 0;
            switch (animation) {
                case 0x1e: case 0x1f: case 0x36: turned = -0x38e0; break;
                case 0x35: turned = -0x1554; break;
                case 0x37: turned = -0x4718; break;
                case 0x40: turned = -TURN_QUARTER; break;
                case 0x43: turned = -0x31c4; break;
                default: break;
            }
            fire(gun_, turned);
            if (!shot_) world.sound(0x15, &body->root, 0, &sound_);
        }
        shot_ = shot;
    }
};

class Centurian : public Gunman {
    static constexpr Kind KIND{
        .type = CENTURIAN, .model = Models::Centurian, .next = 0xbd398, .animations = 0xbd57c, .postures = 11,
        .stands = 0x10, .lies = 0xa, .settled = bits({0, 1, 2, 3, 4, 0xa}), .step = 0x888, .bend = 0x888,
        .circle = TURN, .facing = TURN_HALF, .oneWay = true, .turnLeft = 0x13, .radius = fix(15), .close = 0x5523d7,
        .arrive = 0x2f4ccc, .depart = 0x2f4ccc, .punch = 3, .harm = fix(5), .fromFront = {11, 16},
        .fromBack = {10, 15}, .fromLeft = {12, 17}, .fromRight = {13, 18}, .space = fix(100), .brag = Last,
        .stepSound = 8,
        .prizes = {{{Level::Commbunk, 56, 2}, {Level::Armoury, 41, 4}, {Level::Armoury, 60, 5}}}};
    static constexpr Habits HABITS{
        .looks = {{0x28, 0x29, 0x30, {0x2a, 0x2b, 0x2c}, {0x2d, 0x2e, 0x2f}},
                  {0x31, 0x32, 0x39, {0x33, 0x34, 0x35}, {0x36, 0x37, 0x38}}},
        .firstWish = 0x19, .up = 0x20, .fan = 0x3c, .lowersGun = false, .sides = {Again, Leave},
        .middle = {Again, MiddleToLeft, MiddleToRight}, .sidesCount = 2, .middleCount = 3};

  public:
    Centurian(World& w, Fighter& r) : Gunman(w, KIND, r, "ct-btltarm", "ct-gun", HABITS) {}

  private:
    void shoots(uint8_t events) override {
        if (!(events & SHOOT)) return;
        fire(gun_, -TURN_QUARTER);
        world.sound(0x16, &body->root, 0, &sound_);
    }
};

// ---- BASE_LEADER: a gun in his fist, also while he walks, and a rocket ----

class BaseLeader : public Walker {
    static constexpr Kind KIND{
        .type = BASE_LEADER, .model = Models::BaseLeader, .next = 0xbd79c, .animations = 0xbd834, .postures = 8,
        .stands = 7, .lies = 7, .settled = bits({0, 1, 2, 3, 7}), .step = 0x71c, .bend = 0x71c, .circle = SHORT_TURN,
        .facing = TURN_HALF, .oneWay = true, .turnLeft = 0xb, .radius = fix(20), .close = 0x5523d7,
        .arrive = 0x2f4ccc, .depart = 0x2f4ccc, .punch = 4, .harm = 0, .fromFront = {}, .fromBack = {}, .fromLeft = {},
        .fromRight = {}, .space = 0, .brag = First, .stepSound = 0xa,
        .prizes = {{{Level::Armoury, 18, 9, true}, {}, {}}}};
    enum { ShootRocket = 6 };                          // a state
    enum { Rocket = 3, FallDown = 10 };                // wishes
    enum { SHOT = 0x13, SHOTS = 0x16, LOW_SHOTS = 0x17, NEXT_SHOT = 0x19, ROCKET = 0x1c };  // animations
    Node &fist_, &launcher_;
    bool aims_ = false;  // at the player while he walks

  public:
    BaseLeader(World& w, Fighter& r)
        : Walker(w, KIND, r, "BL-arm.bl"), fist_(part("BL-fist")), launcher_(part("BL-fir.tl")) {
        body->step();
    }

  private:
    void begins() override { aims_ = inSight((Angle)record.sight * 2); }

    void atPlayer() override {
        Walker::atPlayer();
        if (state == Shoot && way_.distance > NOWHERE && chance(2)) state = ShootRocket;
    }

    void act(int s) override {
        if (s == ShootRocket) {
            wish = Rocket;
            state = Think;
        } else if (s == Shoot) {
            wish = Attack;
            const int a = off(way_.yaw);
            if ((way_.distance > NOWHERE && chance(3)) || (a > 0xaaa && a < TURN - 0xaaa) || toPoint_ ||
                way_.distance <= kind.close)
                state = Think;
        } else {
            Walker::act(s);
        }
    }

    int choose(int done) override {
        if (posture != 3) return nextFor(wish, posture);
        if (done < 0xd || done > 0x12) return animation;
        if (done == 0xe) {
            posture = 0;
            wish = Nothing;
            return kind.stands;
        }
        wish = Attack;
        if (done == 0xd) return crouches() ? LOW_SHOTS : world.random() % 2 ? SHOTS : SHOT;
        return NEXT_SHOT + world.random() % 3;
    }

    void fall() override {
        // One door of the first level opens when he is dead.
        constexpr int ROOM = 39, DOOR = 4;
        if (world.level.name == Level::Commbunk && world.level.rooms[ROOM]) world.room(ROOM).colours[DOOR].state = 0;
        flags &= (uint16_t)~(HIT_FRONT | HIT_BACK | HIT_LEFT | HIT_RIGHT);
        animation = nextFor(FallDown, posture);
    }

    void shoots(uint8_t events) override {
        if (events & SHOOT) {
            if (animation == ROCKET) {
                launchRocket(world, *this, launcher_, yaw, fix(60));
                world.sound(0x2f, &launcher_, 0, &sound_);
            } else {
                shot(0);
            }
        }
        if (events & SHOOT_2 && aims_)
            shot(animation >= 8 && animation <= 0xa ? 0x2aa8 : animation >= 0xb && animation <= 0xd ? -0x2aa8 : 0);
    }
    void shot(int turned) {
        fire(fist_, turned);
        world.sound(0x16, &fist_, 0, &sound_);
    }
};

// ---- DAK_MASTER: a gun and two rockets; he never strikes ----

class DakMaster : public Walker {
    static constexpr Kind KIND{
        .type = DAK_MASTER, .model = Models::DakMaster, .next = 0xbdb38, .animations = 0xbdbf8, .postures = 12,
        .stands = 2, .lies = 0xb, .settled = bits({0, 1, 2, 0xb}), .step = 0x888, .bend = 0x888, .circle = TURN,
        .facing = TURN_HALF, .oneWay = false, .turnLeft = 9, .radius = fix(18), .close = 0x76a3d7, .arrive = 0x4a2666,
        .depart = 0x4a2666, .punch = 0, .harm = 0, .fromFront = {8, 7}, .fromBack = {8, 7}, .fromLeft = {8, 7},
        .fromRight = {8, 7}, .space = fix(40), .brag = Never, .stepSound = 8, .prizes = {}};
    enum { Shots = 4, Salvos = 5, Rockets = 6 };                    // states
    enum { AskSalvos = 3, AskRockets = 4 };                         // wishes, the last with two more for one rocket
    enum { SHOT = 0xf, SHOTS_END = 0x10, SALVO = 0x12, OTHER_SALVO = 0x13, SALVO_END = 0x14, OTHER_SALVO_END = 0x15,
           BOTH_ROCKETS = 0x16, LEFT_ROCKET = 0x17, RIGHT_ROCKET = 0x18 };  // animations
    Node &gun_, &left_, &right_;
    int shots_ = 0;  // in a row

  public:
    DakMaster(World& w, Fighter& r)
        : Walker(w, KIND, r, "DM-gun"), gun_(part("DM-gun")), left_(part("DM-rck.l")), right_(part("DM-rck.r")) {
        shield = fix(25);
    }

  private:
    void atPlayer() override {
        if (!chance(2) && way_.distance > NOWHERE_TOO) state = Rockets;
        else state = chance(2) ? Shots : Salvos;
    }

    void act(int s) override {
        wish = s == Shots ? (int)Attack : s == Salvos ? (int)AskSalvos : AskRockets + world.random() % 3;
        if (chance(3)) return rest();
        yaw = toPlayer_.yaw;
        if (toPoint_ || way_.distance <= kind.close) rest();
    }

    int choose(int done) override {
        if (posture != 3 && posture != 4) return nextFor(wish, posture);
        switch (done) {
            case 0xb: return goOn(3, Attack, SHOT);
            case 0xc:
                if (shots_ >= 6 && chance(5)) return stop(SHOTS_END);
                shots_++;
                return goOn(3, Attack, SHOT);
            case 0xd: return goOn(4, AskSalvos, SALVO);
            case 0xe: case 0xf:
                if (shots_ >= 3 && chance(2)) return stop(done == 0xe ? SALVO_END : OTHER_SALVO_END);
                shots_++;
                return goOn(4, AskSalvos, done == 0xe ? OTHER_SALVO : SALVO);
            default: return animation;
        }
    }
    int goOn(int p, int w, int next) {
        posture = p;
        wish = w;
        return next;
    }
    int stop(int next) {
        shots_ = 0;
        return goOn(0, Nothing, next);
    }

    void shoots(uint8_t events) override {
        if (events & SHOOT) {
            fire(gun_);
            world.sound(0x16, &body->root, 0, &sound_);
        }
        if (!(events & SHOOT_2)) return;
        if (animation == LEFT_ROCKET || animation == BOTH_ROCKETS) rocket(left_);
        if (animation == RIGHT_ROCKET || animation == BOTH_ROCKETS) rocket(right_);
    }
    void rocket(Node& from) {
        launchRocket(world, *this, from, yaw, fix(90));
        world.sound(0x2f, &from, 0, &sound_);
    }
};

// ---- what a centurian's shield looks like when it is hit ----

class ShieldFlash : public Actor {
  public:
    ShieldFlash(World& w, Fix atX, Fix atZ, Angle a) : Actor(w, SHIELD_FLASH, PUSHED | KNOWN) {
        x = atX;
        z = atZ;
        yaw = a;
        body_ = w.models.take(Models::Shield);
        body_->start(0);
        w.models.show(*body_);
    }
    ~ShieldFlash() override { world.models.release(body_); }

    void run() override {
        if (over_) return world.remove(*this);
        if (!awake()) return;
        if (body_->atEnd()) over_ = true;  // it is still seen in this picture
        else body_->step();
        y = add(world.height(x, z), fix(35));
        body_->root.matrix = Matrix::turnedY((Angle)(TURN_HALF - yaw));
        body_->root.matrix.setPlace({x, y, z});
    }

  private:
    Instance* body_;
    bool over_ = false;
};

}  // namespace

Fix* shieldOf(Actor& a) {
    return a.type == Actor::CENTURIAN || a.type == Actor::DAK_MASTER ? &static_cast<Walker&>(a).shield : nullptr;
}

void shieldFlash(World& w, Fix x, Fix z, Angle yaw) { w.add<ShieldFlash>(x, z, yaw); }

void makeFighter(World& w, Object& o) {
    Fighter& r = o.as<Fighter>();
    switch (o.kind) {
        case Object::STAFF_WORKER: w.add<StaffWorker>(r); break;
        case Object::DAK_ESCORT: w.add<Escort>(r); break;
        case Object::LIZARD: w.add<Lizard>(r); break;
        case Object::SOLDIER: w.add<Soldier>(r); break;
        case Object::CENTURIAN: w.add<Centurian>(r); break;
        case Object::BASE_LEADER: w.add<BaseLeader>(r); break;
        case Object::DAK_MASTER: w.add<DakMaster>(r); break;
        default: break;
    }
}

}  // namespace foot
