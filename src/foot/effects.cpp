// Sparks, blood, explosions and the light of a shield: animations that are shown once, where something happened.
#include "weapons.h"

namespace foot {

namespace {

constexpr Fix SHIELD_HEIGHT = fix(35);

class Effect : public Actor {
  public:
    Effect(World& w, Models kind, int animation) : Actor(w, EFFECT, 0), body_(w.models.take(kind)) {
        body_->start(animation);
        body_->step();
        w.models.showEffect(*body_);
    }
    ~Effect() override { world.models.release(body_); }
    void run() override {
        // It goes even while a film is on.
        if (room != world.roomNumber || body_->atEnd()) return world.remove(*this);
        if (!world.paused) body_->step();
    }
    Node& root() { return body_->root; }

  private:
    Instance* body_;
};

class ShieldFlash : public Actor {
  public:
    ShieldFlash(World& w, Fix atX, Fix atZ, Fix atY, Angle turn)
        : Actor(w, SHIELD_FLASH, PUSHED | KNOWN), body_(w.models.take(Models::Shield)) {
        x = atX, z = atZ, y = atY, yaw = turn;
        body_->start(0);
        w.models.show(*body_);
    }
    ~ShieldFlash() override { world.models.release(body_); }
    void run() override {
        if (over_) return world.remove(*this);
        if (!awake()) return;
        const Matrix turned = Matrix::turnedY((Angle)(TURN_HALF - yaw));
        if (body_->atEnd()) {
            over_ = true;
        } else {
            const Step s = body_->step();
            const Vector v = turned.apply({s.x, 0, s.z});
            x = add(x, v.x);
            z = add(z, v.z);
        }
        y = add(world.height(x, z), SHIELD_HEIGHT);
        body_->root.matrix = turned;
        body_->root.matrix.setPlace({x, y, z});
    }

  private:
    Instance* body_;
    bool over_ = false;  // goes in its next turn
};

}  // namespace

Node* World::effect(Models kind, int animation) { return &add<Effect>(kind, animation)->root(); }

void flashShield(World& w, Fix x, Fix z, Fix y, Angle yaw) { w.add<ShieldFlash>(x, z, y, yaw); }

}  // namespace foot
