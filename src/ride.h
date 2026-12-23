// What the two shooting parts have in common: videos one after the other in an order that a script sets, a gun that gets
// hot, a shield that has to charge.
#pragma once
#include "script.h"
#include "stage.h"

class Ride : public Stage {
  public:
    using Stage::Stage;

    // For the debug window and the robot.
    Film film;
    bool playing = false;  // the player has control
    int sequence = 0, sequencesLeft = 0, sequencesAll = 1;
    int cursorX = 160, cursorY = 90;
    int heat = 0, heatMax = 1;
    int shield = 0, shieldMax = 1;
    bool cannotLose = false;  // for tests
    virtual std::string state() const = 0;  // of the player, in words

  protected:
    Script script_;
    size_t at_ = 0;

    double start_ = 0;  // of the video that is on
    Input input_;
    bool first_ = false;  // no picture of a ride was shown yet
    Fader fader_;

    uint8_t white_ = 0;
    int message_ = 0, messageFade_ = 0;

    int coolRate_ = 0, hotRate_ = 0, rate_ = 0, wait_ = 0, heatUp_ = 0, heatDown_ = 0;
    int shieldDrain_ = 0, shieldCharge_ = 0, shieldDelay_ = 0, shieldWait_ = 0;

    void loadScript(const std::string& name);
    int countSequences() const;  // from here to the end of the script

    void openVideo(const std::string& name);
    bool nextPicture();  // of the ride; false at its end
    bool endPicture();   // shows it until its time is over; false when the player leaves
    // A video with nothing to do in it. False when the player leaves.
    bool runScene(const std::string& name, bool canSkip);
    virtual void quietLoops() = 0;  // the sounds that go on until they are stopped
    virtual void duringScene() {}

    void setGun(const Script::Command& c);
    void setShield(const Script::Command& c);
    bool pullTrigger(bool pulled);  // whether there is a shot
    void coolDown();
    void rechargeShield();
    void useShield(bool held, bool firing);

    void startMessage();
    void drawMessage();
    void gameOver(const Bytes& tune, int ticks);
};
