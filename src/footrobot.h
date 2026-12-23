// Plays the two parts on foot from their beginning to their end, only with the keys and the mouse. What it has to do is a
// list of goals for each level; between them it finds its way, opens doors and shoots who is in the way.
#pragma once
#include <functional>
#include <random>
#include <string>
#include <vector>

#include "foot/player.h"
#include "foot/terminals.h"
#include "foot/world.h"
#include "footpath.h"

struct FootGoal {
    enum What {
        Go,        // to another room, by the way that leads there from this one
        Kill,      // everybody of this kind in this room
        Take,      // the thing with this number, as in Player::items
        Shoot,     // the thing of this kind until it is gone
        ShootBeam, // the wall of light with this colour
        Use,       // the terminal: press these buttons
        Switches,  // the three that have to be lit at the same time
        Slime,     // to be covered with it
        Heal,      // if he needs it: in this other room are pods on the wall; then back again
        Win        // the last fight
    };
    struct Press {
        foot::TerminalAct act;
        int value = -1;  // of a digit or an element
        int times = 1;
    };
    What what;
    int number = 0;  // of the room, thing, kind or colour
    std::vector<Press> presses = {};
    bool hurry = false;  // shoot nobody
};
std::vector<FootGoal> footGoals(bool armoury);

class FootRobot {
  public:
    void frame(foot::World& w, Input& input);
    std::string news;  // when the goal has changed: what is next

  private:
    using Goal = FootGoal;
    foot::World* w_ = nullptr;
    Input* in_ = nullptr;
    foot::Psaph* me_ = nullptr;
    std::vector<Goal> goals_;
    size_t goal_ = 0;
    int clock_ = 0, since_ = 0;  // pictures; since the goal began
    int room_ = -1, goalRoom_ = -1;  // the second: where the goal began
    std::minstd_rand dice_{1};

    void press(foot::Key k);
    Spot here() const;
    void next();
    std::string words(const Goal& g) const;

    // Goals. True when it is reached.
    bool pursue(const Goal& g);
    bool go(int room);
    bool kill(int type);  // those who can be reached
    bool take(int item);
    bool shootThing(foot::Object::Kind kind);
    bool shootBeam(int colour);
    bool use(const Goal& g);
    bool switches();
    bool lower_ = false;  // has to go up with it
    int liftHere() const;
    void toLift();
    void walkOrRide(const FloorPath::Wanted& wanted, uint32_t into, bool& there);
    bool ride() const;
    bool slime();
    bool heal(int room);
    bool detour_ = false;  // on the way to be healed
    int healing_ = 0;      // pictures spent on it in this room
    bool healHere();
    bool shootGuns();
    bool fightBoss();

    // Walking
    FloorPath floor_;
    std::vector<Spot> way_;
    int pathAge_ = 0, noWay_ = 0, noWayUntil_ = 0;
    uint32_t into_ = 0;
    std::vector<Spot> bad_;  // where something did not work in this room
    Spot before_;            // some pictures ago
    int still_ = 0, shake_ = 0, shakeTo_ = 0;
    void lookAtFloor(uint32_t into, double radius);
    // One step to the nearest place that is wanted. False when there is no way; `there` when he stands on it.
    bool walk(const FloorPath::Wanted& wanted, uint32_t into, bool& there);
    bool walkNear(Spot s, double distance, bool& there);
    void follow();
    double safeAhead() const;
    void balance();
    double safeRay(foot::Angle yaw, double side) const;
    bool deadlyNear(double distance) const;
    Spot last_;          // in the picture before
    double moved_ = 0;  // since then
    bool pressWouldHit() const;
    void turnTo(foot::Angle yaw, int near = 0x400);
    foot::Angle yawTo(Spot s) const;
    int off(foot::Angle yaw) const;

    // Shooting
    struct Flying {
        const foot::Actor* shot;
        Spot at;
    };
    std::vector<Flying> shots_;  // of the picture before
    int dodge_ = 0;
    int dodge();
    // The one he fights with, how much life all of them had when that changed, and for how long it has not. Only compared:
    // they may be gone.
    const foot::Actor* enemy_ = nullptr;
    int64_t enemyLife_ = 0;
    int fighting_ = 0;
    const foot::Actor* leaveAlone_ = nullptr;
    int leaveUntil_ = 0;
    int64_t livesLeft() const;
    int64_t lastLife_ = 0;
    int useless_ = 0;  // pictures without any effect
    const foot::Actor* pickEnemy(double far) const;
    bool draw();  // the gun; false while he has none in his hand
    void fight(const foot::Actor& a);
    bool isBad(Spot s) const;
    bool shootAt(Spot s, double height, bool round, int64_t life);
    bool canHit(Spot from, double floor, Spot s, double height, bool round) const;

    // Terminals and the audio key
    size_t press_ = 0;
    int pressed_ = 0, presses_ = -1;
    bool button_ = false;
    void terminal();
    void playKey();
    void truck();
};
