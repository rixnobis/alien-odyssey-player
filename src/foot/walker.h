// What all enemies who walk have in common: they go from point to point, turn, see the player, come for him, and fall
// down when they are hit too often. Nothing they do is broken off: a wish waits until the running animation is over.
#pragma once
#include <array>

#include "fighters.h"
#include "player.h"

namespace foot {

class Walker : public Fighter3D {
  public:
    ~Walker() override;
    void run() final;
    bool gone() const override { return false; }

  protected:
    // Falls down backwards, or in a small space on the spot: the wishes for both, by the side he is hit from.
    struct Fall {
        int wide, narrow;
    };
    // What somebody has with him; it lies there when he is dead.
    struct Prize {
        Level::Name level = Level::Commbunk;
        int room = 0, item = 0;
        bool hand = false;  // his own: it is missing on his body
    };
    enum Brag { Never, First, Last };  // when the player has something to say about it

    struct Kind {
        Type type;
        Models model;
        uint32_t next, animations;  // tables in the program, see nextFor() and entry()
        int postures;               // in a line of `next`
        int stands;                 // the animation while he thinks
        int lies;                   // the posture of a dead one
        int down;                   // and his wish, when he is found that way
        unsigned settled;           // a bit for each posture in which a fulfilled wish is forgotten
        Angle step;                 // turns by so much in a picture
        Angle bend;                 // walks on when he is off by less
        int circle;                 // a full turn as he counts it
        Angle facing;               // how the model is turned
        bool oneWay;                // goes on around when he turned too far, and is exact only towards the player
        int turnLeft;               // the wish; the next one is to turn right
        Fix radius;
        Fix close;                  // from here on he strikes
        Fix arrive, depart;         // so near to a point it is the next one's turn; when he walks, and when he stands
        int punch;                  // the wish; the next one is a kick
        Fix harm;                   // of both
        Fall fromFront, fromBack, fromLeft, fromRight;
        Fix space;                  // that a wide fall needs
        Brag brag;
        int stepSound;
        std::array<Prize, 3> prizes;  // item 0: none
    };
    enum Wish { Nothing = 0, WalkOn = 1, Attack = 2 };
    enum State { Think, TurnLeft, TurnRight, Walk, Strike, Shoot };  // from 4 on they can be something else

    // `prize`: the part that drops what he has.
    Walker(World& w, const Kind& kind, Fighter& record, const char* prize);

    virtual void begins() {}          // a picture; what he sees is known
    virtual void act(int state);      // what is not thinking, turning or walking
    virtual void atPoint();           // stands, looks to the next point of his way
    virtual void atPlayer() { state = way_.distance > kind.close ? Shoot : Strike; }
    virtual void turned() {}          // as far as he wanted
    virtual void bumped() {}          // could not go on
    virtual void fall();              // down, dead
    virtual void walked() {}          // for another picture
    // The next animation, after one that ended in `posture` and fulfilled the wish `done`.
    virtual int choose(int done);
    virtual void throws(uint8_t) {}   // before he takes his step
    virtual void shoots(uint8_t) {}   // after it
    virtual unsigned slideFlags() const { return flags; }
    virtual bool twoFeet() const { return false; }  // that sound different

    void strike();
    void hurtPlayer();
    void walk(Fix arrive);
    void rest() { state = Think, wish = Nothing; }
    void forget();                    // where he walks to: the next point
    bool lies() const;                // the fall is over
    bool chance(int in) { return world.random() % in == 0; }
    bool crouches() const { return (player_->flags & LOW) != 0; }  // the player
    bool inSight(int half) const;     // the player, for eyes that see so far to both sides
    int off(Angle to) const { return (Angle)(to - yaw); }
    int nextFor(int w, int p) const { return world.program.byteAt(kind.next + (uint32_t)(w * kind.postures + p)); }
    Node& part(const char* name);
    void fire(Node& muzzle, int turned = 0);

    const Kind& kind;
    Instance* body;
    int state = Think, posture = 0, wish = Nothing, animation;
    World::Sound sound_;
    int surface = 0;

    Psaph* player_ = nullptr;  // in this turn
    Way toPlayer_{};
    bool sees_ = false;        // nothing is between them
    Way way_{};                // to what he is after
    bool toPoint_ = false;     // which is a point of his way, not the player

  private:
    Node& prize_;
    int first_ = 0, last_ = 0;  // points of his way

    int entry(int offset) const;
    void aim();
    Way wayToPoint() const;
    void think();
    void turn(int side);
    void die();
    void finish();
    void move(const Step& s);
    void stepSounds(uint8_t events);
    template <class F>
    void eachPrize(F f);
};

// The direction a part points to, seen from above.
Angle partYaw(const Node& part);
// Whether anything stops the sight within this distance around a place.
bool wallNear(World& w, Fix x, Fix z, Fix distance);

}  // namespace foot
