// The forest: a chase on hover bikes, shot over the shoulder of the one who steers. FOREST.EXE.
#pragma once
#include <map>

#include "script.h"
#include "stage.h"

class Forest : public Stage {
  public:
    static constexpr const char* PROGRAM = "FOREST.EXE";

    Forest(Host& host, const Settings& settings);
    Outcome run(bool intro = true);  // with its opening and closing videos

    // What the enemies' shapes in the pictures are. The numbers are those of the game's tables.
    enum Who { Enemy1, Enemy2, Ally, NOBODY = -1 };
    enum Part { Rider, Bike };
    struct Target {
        int who = NOBODY, part = 0;
    };
    Target target(int shape) const;  // in the sequence that is on

    // For the debug window and the robot.
    Film film;
    bool playing = false;     // the player has control
    int sequence = 0, sequencesLeft = 0, sequencesAll = 1;
    int cursorX = 160, cursorY = 90;
    int hits[3] = {}, limits[3] = {};
    int damage = 0, damageLimit = 1;
    int heat = 0, heatMax = 1;
    int shield = 0, shieldMax = 1;
    struct Missile {
        bool flying = false, solid = false;
        int who = 0, sprite = 0, x = 0, y = 0, scale = 0, frame = 0, vx = 0, vy = 0;
        Rect where;
    };
    Missile missiles[2];
    bool cannotLose = false;  // for tests

  private:
    // The sprites, numbered as in the game.
    enum { DASH = 0xdf, DASH_FIRING, DAMAGE_BAR, HEAT_BAR, SIGHT, SIGHT_ENEMY, SIGHT_ALLY, SHIELD_BAR, DOT_VILLAGE,
           DOT_SELF, SWEEP, MISSILE = 0xf9, BLAST = 0x101, SPRITES = 0x108 };
    enum Noise { PlayerHit, MidAir, Splat1, Splat2, Splat3, Weapon, Launch1, Launch2, ShieldHum, Pulse, Damage1, Alarm,
                 ClankFrame, ClankRider, Explosion, NOISES };

    std::vector<Sprite> sprites_;
    Sound noises_[NOISES];
    Bytes tunes_[4];

    Script script_;
    size_t at_ = 0;
    std::array<bool, 65> used_{};
    int next_ = 0, nextCut_ = -1, cut_ = 0, crash_ = 0;
    bool startSequence_ = false, startCut_ = false, startCrash_ = false, passed_ = false;
    int partDamage_[2] = {2, 1};
    int shotChance_ = 0, shotDamage_ = 0;
    bool allyDown_ = false, down_ = false;

    double start_ = 0;  // of the video that is on
    Input input_;
    bool first_ = false;
    Fader fader_;
    uint8_t white_ = 0;
    int message_ = 0, messageFade_ = 0;

    bool guard_ = false;
    int coolRate_ = 0, hotRate_ = 0, rate_ = 0, wait_ = 0, heatUp_ = 0, heatDown_ = 0;
    int shieldDrain_ = 0, shieldCharge_ = 0, shieldDelay_ = 0, shieldWait_ = 0;
    bool humming_ = false, alarmed_ = false;
    int aim_ = -1;  // the shape under the sight
    bool shot_ = false, shotMissile_ = false;
    int onMissile_ = -1;
    int stunned_[3] = {};
    bool isStunned_[3] = {};

    int spark_ = 0, sparkX_ = 0, sparkY_ = 0;
    int sight_ = SIGHT, dash_ = DASH, dashY_ = 100, dashLevel_ = Shade::SOLID, shake_ = 0;
    int missileSprite_ = 0;
    std::array<int8_t, 20> pulse_{};
    int pulseAt_ = 0;
    int sweep_ = 0, dotVillage_ = 0, dotSelf_ = 0;
    bool villageSeen_ = false, selfSeen_ = false;
    std::map<uint32_t, Bytes> crashUses_;  // how often each video of a list was picked

    void load();
    Outcome play();
    enum class Step { Picture, Over, Lost, Left };
    Step nextPicture();
    bool runScript();  // true at the end of the script
    void findNext();
    int countSequences() const;
    std::string sequenceName(int n) const;
    std::string cutName(int n) const;
    std::string crashName(int n) const;
    void openVideo(const std::string& name);
    bool endPicture();  // shows it until its time is over; false when the player leaves
    bool runScene(const std::string& name, bool canSkip);  // false when the player leaves

    void update();
    void draw();
    void drawPulse();
    void drawRadar();
    void moveMissile(Missile& m);
    void drawMissile(Missile& m, int level);
    bool findShooter(int who, int& x, int& y) const;
    void drawMessage();
    void control();
    void shoot();
    void coolDown();
    void rechargeShield();
    void killed(int who, int part);
    int pickLeastUsed(uint32_t table, int count);
    void noise(Noise n, bool once = false) { host.audio.play(noises_[n], once); }
    void hush(Noise n) { host.audio.stop(noises_[n]); }
    void gameOver();
};
