// Sound output: six voices for the game's samples, the sound track of the videos, and the music.
#pragma once
#include <SDL3/SDL.h>

#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "data.h"
#include "music.h"

struct Sample {
    std::vector<int16_t> px;  // interleaved when stereo
    int channels = 1, rate = 22050;
};
using Sound = std::shared_ptr<const Sample>;

class Audio {
  public:
    ~Audio();
    bool openDevice();

    static Sound loadWav(const GameData& d, const std::string& name);

    // As the game does it: a sound that cannot find a free voice is not played. With `once`, neither is one that is
    // playing already, and it goes on until it is stopped.
    void play(const Sound& s, bool once = false);
    void stop(const Sound& s);
    void stopSounds();

    void queueFilm(const std::vector<int16_t>& stereo, int rate);
    void stopFilm();

    Music& music() { return music_; }  // only with lock() held
    std::unique_lock<std::mutex> lock() { return std::unique_lock(lock_); }

    void setVolumes(int sound, int music);  // 0-100
    void pause(bool on);

    void render(int16_t* stereo, int n);  // called by the device, or by a test

  private:
    struct Voice {
        Sound hold;
        double pos = 0;
        bool loop = false;
    };
    struct Block {
        std::vector<int16_t> px;
        double step = 0;
    };
    std::mutex lock_;
    SDL_AudioStream* stream_ = nullptr;
    Voice voices_[6];
    std::deque<Block> film_;  // the first one is playing
    double filmPos_ = 0;
    Music music_;
    int soundVolume_ = 100;
    bool paused_ = false;

    static void feed(void* self, SDL_AudioStream* s, int need, int total);
};
