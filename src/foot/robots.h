// The two robots that float through a room on a path.
#pragma once
#include "world.h"

namespace foot {

class FloatingRobot : public Actor {
  public:
    FloatingRobot(World& w, Object& o, Robot3D& r);
    FloatingRobot(World& w, Object& o, RobotGunner& r);
    ~FloatingRobot() override;
    void run() override;

    void hurt(Fix damage, Fix fromX, Fix fromZ);  // it goes for that place, or shoots around
    // Whether a shot that hits it explodes instead of making sparks. It was meant to ask for its life, but looks at the
    // wrong place: across two numbers of the first point of its path.
    bool explodes() const {
        const WayPoint& p = record_.path[0];
        return (int32_t)((uint32_t)p.z >> 16 | (uint32_t)p.y << 16) < 1;
    }

  private:
    enum State { Patrols = 0, Starts = 1, Attacks = 2, Falls = 3 };
    enum Mode { ToAndFro = 0, FroAndTo = 1, Around = 2, AroundBack = 3, Gone = 4 };  // as in the scripts
    struct Record {
        Fix& life;
        int &point, &mode;
        int frames;  // from one point to the next
        Fix range;   // it attacks who is nearer
        const Path& path;
        int* aim;  // where the first gun points, null for the one without guns
    };
    Object& object_;
    Record record_;
    Instance* body_;
    Node* guns_[4] = {};
    World::Sound sound_;

    Fix xs_[4] = {}, zs_[4] = {}, ys_[4] = {};  // it flies between the two in the middle
    uint32_t phase_;
    Angle step_;
    int first_ = 0, last_ = 0;  // points of the path
    int state_ = Starts, wish_ = Patrols, animation_ = 3;
    Fix attackerX_ = 0, attackerZ_ = 0;  // x 0: nobody
    int attackLeft_ = 0;  // points
    Fix harmed_ = 0;      // in one attack

    void begin();
    WayPoint point(int n) const;
    void patrol();
    void nextPoint();
    void start(int animation);
    void look(const Actor& psaph);
    void touch(Actor& psaph);
    void shootAround();
};

}  // namespace foot
