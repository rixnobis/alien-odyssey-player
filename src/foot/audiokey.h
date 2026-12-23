// The audio key: locked doors hum a tune, and the player has to play it back.
#pragma once
#include <array>

#include "world.h"

namespace foot {

class AudioKey {
  public:
    explicit AudioKey(World& w);
    bool on = false;    // it is on the screen; the player stands still
    bool held = false;  // the key that opened it was not let go yet
    Actor* touched = nullptr;    // the locked door the player stands at
    Colour* touchedColour = nullptr;

    void hum();   // a door with a code plays it when the player comes to it
    void open();
    void close();  // without having played anything
    void draw(Canvas& c);  // and what happens on it

    // For a robot: how often it has to go to the right for the next note of the tune (0: play it), or -1 while there is
    // nothing to press.
    int stepsToNote() const;

  private:
    static constexpr int NOTES = 6, LONGEST = 4;
    enum Result { Open, Right, Wrong };
    World& world_;
    bool started_ = false;
    int code_ = 0;               // of the door; 0 without one: the player may play what he likes
    Colour* door_ = nullptr;
    std::array<int, LONGEST> tune_{}, played_{};
    int length_ = 1, notes_ = 0;  // of the tune, and how many the player has played
    int time_ = 0, end_ = 0, heard_ = -1;  // while the door plays it
    int selected_ = 0;
    int right_ = 0;               // how many notes were
    Result result_ = Open;
    int judge_ = 0, leave_ = 0;   // pictures until then
    int heldKey_ = USE;    // nothing happens before it was let go; the first time that is asked of this one
    bool heldButton_ = false;

    Actor* hummer_ = nullptr;     // the door that hums or has done so
    int humming_ = 0, pause_ = 0;  // the notes to come, and pictures until the next one

    void start();
    void part(Canvas& c, int sprite, uint32_t places, int i);
    void drawKey(Canvas& c);
    void drawTune(Canvas& c);
    void play();
    void judge();
};

}  // namespace foot
