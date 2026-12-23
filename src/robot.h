// Plays the game instead of a person, without a window or a sound card, and saves what it sees. For tests.
#pragma once
#include <bitset>
#include <cstdio>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "footrobot.h"
#include "forest.h"
#include "host.h"
#include "mine.h"

bool writeWavHeader(FILE* f, uint32_t frames);  // 16-bit stereo at MIX_RATE

// Saves every picture, and the sound that goes with it: 00001.ppm and on, sound.wav, and times.txt with when each
// picture is shown.
class Recorder {
  public:
    ~Recorder();
    bool open(const std::string& folder);
    bool frame(Host& host);
    bool close();  // false when anything could not be written
    int every = 1;  // save only one picture in so many

  private:
    std::string folder_;
    FILE *sound_ = nullptr, *times_ = nullptr;
    int frame_ = 0;
    double last_ = 0;
    uint32_t written_ = 0;
    bool ok_ = true;
};

class AutoRobot : public Robot {
  public:
    AutoRobot(Ride** ride, foot::World** onFoot, Recorder* recorder) : ride_(ride), onFoot_(onFoot), recorder_(recorder) {}
    void frame(Host& host, Input& input) override;
    bool loser = false;    // never fires: the endings of a lost game need testing too
    bool watcher = false;  // sees every video to its end
    bool traitor = false;  // shoots the ally
    bool wild = false;     // moves, fires and hides at random
    int limit = 0;         // stop after so many pictures; 0: never
    int frames = 0;
    std::vector<std::bitset<128>> keys;  // for the parts on foot: what is held in each picture
    struct Mouse {
        int x = -1, y = -1, button = -1;  // -1: as it was
    };
    std::vector<Mouse> mice;  // the same for the mouse
    // A line for each: PC key numbers, or "40 * 72 42" for forty of them; "mX,Y,B" moves the mouse to X, Y with its
    // button B (1 down, 0 up).
    bool loadKeys(const std::string& file);
    std::ofstream saved;   // what was pressed, as loadKeys() reads it
    std::ofstream log;     // for each picture: x, y (-1: the pointer did not move), fire, shield, bank left and right, the random number

  private:
    std::minstd_rand dice_{1};
    bool button_ = false;
    Ride** ride_;
    foot::World** onFoot_;
    FootRobot walker_;
    Recorder* recorder_;
    void save(const Input& input);
    bool savedButton_ = false;
    void forest(const Forest& f, Input& input);
    void mine(const Mine& m, Input& input);
};
