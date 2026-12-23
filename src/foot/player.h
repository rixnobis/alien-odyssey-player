// Psaph, the player.
#pragma once
#include "world.h"

namespace foot {

class Psaph : public Actor {
  public:
    explicit Psaph(World& w);
    ~Psaph() override;
    void run() override;

    Instance* body = nullptr;
    Fix aimHeight = 0;    // where a shot at him goes
    int standsOn = 0;     // the colour, as of the last time he was on the ground
    int posture = 0, wish = 0, animation = 0;
    uint8_t events = 0;   // of the picture that is shown
    int surface = 0;
    World::Sound& gunSound() { return shotSound_; }  // a blow is heard in its place

    // Picking something up: what lies there tells him to reach for it while he crouches, and is his when he takes it.
    bool canReach() const;
    void reach();
    bool takes() const;

    bool armed() const;    // the gun is in his hand
    bool changesGun() const;  // he draws it or puts it away

  private:
    Node* gun_ = nullptr;   // the flash
    Node* head_ = nullptr;
    Angle lastYaw_ = 0;
    Fix lastLife_ = 0;
    Fix falling_ = 0;       // speed
    uint32_t idle_ = 0;     // where in the program the present line of small movements is, or 0
    int idleLeft_ = 0;
    bool idling_ = false;
    World::Sound shotSound_, stepSound_;

    int entry(int offset) const;  // of the table of animations, for the one that is on
    unsigned traits() const;
    void start(int number);
    void startWished();
    bool passEvents();       // what other actors asked for; false: nothing more in this picture
    void takeEntry();        // he was put somewhere
    void react();            // to a hit
    void choose(bool low);   // what the keys say
    void finish();           // an animation is over
    void idle();
    void die();
    Step move();
    bool pulls(const Colour& c) const;  // takes him to its height
    void land(int colour);
    void fall(int colour);
    void rest();             // endings: a floor that hurts, the picture's place, the saved state
};

// The film for the end of the game, then the player has lost.
void playerDead(World& w);
void levelWon(World& w);
void suitOn(World& w);
void suitOff(World& w);

}  // namespace foot
