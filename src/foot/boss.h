// The last enemy, who flies around in a cage.
#pragma once
#include "player.h"
#include "world.h"

namespace foot {

class Boss : public Actor {  // y is the height over the floor
  public:
    explicit Boss(World& w);
    ~Boss() override;
    void run() override;

    static constexpr Fix WIDTH = fix(75);
    bool safe() const { return state_ == Tires || state_ == Rests; }  // shots do nothing to it

  private:
    enum State {
        Circles = 0, Rises = 1, Lands = 2, LaysMine = 3, ShootsAround = 4, ShootsInTurn = 5, ShootsBoth = 6,
        ShootsLeft = 7, ShootsRight = 8, Tires = 9, Dies = 10, Rests = 11
    };
    // Of its body
    enum Posture { Flying = 0, Left = 1, Right = 2, Both = 3, Folded = 4, Sinking = 5, Helpless = 6, Dead = 7 };
    enum Stage { Fresh, Second, Over };

    Instance* body_;
    Node* around_[7];
    Node *left_, *right_;
    World::Sound shotSound_, sound_;

    Fix xs_[4] = {}, zs_[4] = {}, ys_[4] = {};  // it flies between the two in the middle
    int yaws_[4];
    Angle step_ = 0x2000;  // between two points, for each picture
    uint32_t phase_ = 0x10000u - step_;
    int posture_ = Flying, wish_ = Flying, animation_ = 0;
    int state_ = Rises, stage_ = Fresh;
    int count_ = 0;     // shots, rounds of them or pictures that are left in this state
    Fix harmed_ = 0;    // by touching it
    int touching_ = 0;  // pictures until that is forgotten

    void start(int animation);
    void beHit();
    void nextPoint(const Actor& psaph);
    void circle(const Actor& psaph);
    void turnTo(const Actor& psaph);
    Way opposite(const Actor& psaph) const;  // of the middle of the room from the player
    int anyHeight();
    void choose(const Actor& psaph);
    void comeDown(const Actor& psaph);
    void layMine();
    void shootAround();
    void tire();
    void die();
    bool inTheMiddle() const;
    void stay(Fix height);  // over the point where it is
    void touch(Psaph& psaph);
    void finish(const Actor& psaph);
    void shootFrom(const Node* gun);
};

}  // namespace foot
