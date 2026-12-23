// What the computer terminals can change in the rooms, and what they ask about them. Everything is kept in the records of
// the rooms, so it is there when the player comes in, and in saved games.
#pragma once
#include "world.h"

namespace foot {

class Controls {
  public:
    explicit Controls(World& w) : world_(w) {}

    // The comms bunker
    bool fanRuns();             // room 4
    int reactor();              // room 10: 0 whole, 2 destroyed
    bool ventClosed();          // room 10: the state of its low door, 0 for closed
    void switchVent();
    enum Alarm { AlarmOff, AlarmOn, AlarmBroken };
    Alarm alarm();              // room 17
    void switchAlarm();
    bool bridgeOut();           // room 21
    void switchBridge();
    bool maintained();          // room 21 has its second file
    void maintain();
    bool emergencyLocked();     // between rooms 30 and 33
    void switchEmergency();
    bool plantPowered();        // room 40
    void switchPlant();
    bool slaveChannel();        // the terminal of room 41 can do what that of room 60 does
    void switchSlave();
    // The crystal of room 43. Its beam and the cover of its lens hold each other: a switch may do nothing.
    bool beamOff();
    bool coverClosed();
    bool crystalBroken();
    void switchBeam();
    void switchCover();
    bool escaping();            // it was destroyed: the countdown runs
    void escape();

    // The armoury
    bool swingBridgeOut();      // room 21
    void switchSwingBridge();
    int fuel();                 // room 16: 1 when it can be spoilt, 2 when it was
    void spoilFuel();
    bool cellLocked(int cell);  // the four of room 65, in the order the terminal shows them
    void openCell(int cell);
    bool liftReleased();        // room 68
    void switchLift();
    int regulators();           // a bit for each of the eight of the reactor that was destroyed

  private:
    World& world_;
    Room& room(int n) { return world_.room(n); }
    void switchVariant(int n) { room(n).variant = room(n).variant != 1; }
    Crystal& crystal();
    Liquid* liquid();
};

}  // namespace foot
