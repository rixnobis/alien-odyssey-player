// The mine: a craft on a fixed way through tunnels, seen from its cockpit. One rolls it to fit past bars and through
// narrow places, and shoots. MINE.EXE.
#pragma once
#include "ride.h"

class Mine : public Ride {
  public:
    static constexpr const char* PROGRAM = "MINE.EXE";

    Mine(Host& host, const Settings& settings);
    Outcome run(bool intro = true);

    std::string state() const override;

    // For the debug window and the robot.
    static constexpr int TURN = 1024;  // angles: this many in a full turn
    int roll = 0;
    int hull = 0, core = 0, damageLimit = 1;

    enum Type { Free = -1, Bar = 0, Missile = 0xb, Homing, DroppedMine, StillMine, Ball, Fan = 0x11 };  // 1-10: ships
    enum Motion { Still = -1, Turning = 0, Explosion = 5, Spinning = 7, Gate = 8 };
    struct Point {
        int x = 0, y = 0, z = 0, self = 0, orbit = 0, picture = 0, action = 0;
    };
    struct Object {
        int type = Free, motion = Still;
        int x = 0, y = 0, z = 0;
        int self = 0, orbit = 0, base = 0;  // its own turn, the one around the middle of the tunnel, and where that starts
        int hits = 0, picture = 0, first = 0, texture = -1;  // texture -1: this one is free
        bool aimed = false;
        int burst = 0;  // of an explosion
        // Ships follow a curve through the points of their path; the last four of them, and where the oldest one is.
        Point points[4];
        int t = 0, next = 0, oldest = 0;
        bool leaving = false;
        int left = 0;
        bool isShip() const { return type >= 1 && type <= 10; }
    };
    std::array<Object, 32> objects;
    struct Turn {
        int first, last, angle;
    };
    std::vector<Turn> turns;  // when the tunnel is narrow, and which roll fits
    bool dangerous(int angle) const;
    Object* target() const;  // what a shot would hit
    bool onScreen(const Object& o, int& x, int& y) const;  // the middle of it, on the picture
    const std::vector<Object*>& inSight() const { return drawn_; }  // the nearest first

  private:
    enum { COCKPIT = 0, COCKPIT_LIT, CRAFT = 6, HULL, CORE, HEAT, HEAT_EMPTY, RADAR, SIGHT = 28, SIGHT_ON, DOT_YELLOW, DOT_RED, FLASH,
           SHIELD_EMPTY = 36, SHIELD, LAMP, LAMP_ON, SPRITES };
    enum Noise { Weapon, Alarm, ShieldHum, Burst, Destroyed, Launch, MidAir, Collision, BarHit, OtherHit, FanNoise, Engine, GateOn,
                 NOISES };
    enum Tune { IntroTune, MineTune, DeathTune, OutroTune, TUNES };

    struct Texture {
        int w, h, page, u, v, tw, th;
        bool keyed;
    };
    std::vector<Sprite> sprites_;
    std::vector<Texture> textures_;
    std::vector<Bytes> pages_;
    Bytes shadow_;  // colours in five strengths of darkness, for what is far away
    std::array<int, 1280> sine_{};
    std::vector<uint8_t> cockpit_;  // the first one, on black

    Sound noises_[NOISES];
    Bytes tunes_[TUNES];

    int next_ = -1;  // the sequence that comes next, or -1 when it is something else
    int cut_ = 0;
    bool startSequence_ = false, startCut_ = false, dead_ = false;
    int death_ = 0;
    struct Trigger {
        int frame, kind, x, y, angle, hits;
    };
    std::vector<Trigger> triggers_;
    int missileDamage_[4] = {};
    int ships_ = 0, shipHits_[5] = {}, wave_[10] = {}, shipSpeed_ = 8192, speed_ = 128;
    int fits_ = 0, badly_ = 0, rollDamage_ = 0;  // the angle a bar may be off by, the angle for a full hit, and its damage

    std::vector<Object*> drawn_;  // the nearest first
    std::array<Object*, 8> shipSlots_{};
    int shipPause_ = 0;
    int debrisLeft_ = -128, debrisRight_ = 128;  // how far to the side the other two explosions of a bar are
    int rollSpeed_ = 0, kick_ = 0;
    uint32_t kicks_ = 0;
    int wobbleX_ = 0, wobbleY_ = 0;
    int shieldState_ = 4;  // 4 is off, 2 is up
    bool shieldKey_ = false, shot_ = false;
    bool engineOn_ = false, alarmOn_ = false, shieldOn_ = false, fanOn_ = false;
    int flash_ = 0, flashX_ = 0, flashY_ = 0;
    bool aimedNow_ = false, hitNow_ = false;
    int cockpitNow_ = 0;
    int sweep_ = 0, dotYellow_ = 0, dotRed_ = 0;
    bool yellowSeen_ = false, redSeen_ = false;

    void load();
    Outcome play();
    enum class Step { Picture, Over, Lost, Left };
    Step nextStep();
    bool runScript();  // true at the end of the script
    void quietLoops() override;
    void duringScene() override { steer(); }

    void drawTunnel();
    void drawObjects();
    void drawTexture(int texture, int x, int y, int z, int angle, const uint8_t* shadow);
    void drawTurned(const Texture& t, int x, int y, int z, int angle, const uint8_t* shadow);
    void drawUpright(const Texture& t, int x, int y, int z, const uint8_t* shadow);
    void drawHint();

    Object* freeObject();
    Object* add(int kind, int x, int y, int angle, int hits);
    void release();
    void remove(Object& o);
    void forget(const Object& o);  // takes a ship out of its place
    void explode(Object& o);
    void blast(const Object& o, int damage);
    void spawnShips();
    void miscount(int type);
    void startPath(Object& o);
    void moveShip(Object& o);
    void nextPoint(Object& o);
    Point pathPoint(int type, int n) const;
    int pathLength(int type) const;
    bool shipsLeave(int before) const;
    void shipShoots(const Object& o, int action);
    void moveObjects();
    void animate(Object& o);

    void stepShield();
    void control();
    void bump(int angle, int damage);
    void checkBars();
    void checkTurns();
    void aim();
    void steer();

    void updateCockpit();
    void drawCockpit();
    void noise(Noise n, bool once = false) { host.audio.play(noises_[n], once); }
    void hush(Noise n) { host.audio.stop(noises_[n]); }
};
