// The machine the game runs on: window, clock, mouse, keyboard. The sections are written as the original is, as loops
// that put up a picture and wait; Host keeps the window and its menus alive inside showUntil().
#pragma once
#include <SDL3/SDL.h>

#include <array>
#include <bitset>
#include <functional>
#include <string>

#include "audio.h"
#include "picture.h"

struct Quit {};   // thrown when the window closes
struct Leave {};  // thrown when the player goes back to the launcher

struct Input {
    int x = 160, y = 100;  // the pointer, on the 320x200 screen
    bool moved = false;    // since the last look
    bool fire = false, shield = false;
    int across = 0, along = 0;  // the arrow keys: -1, 0 or 1
    bool bankLeft = false, bankRight = false;
    bool escape = false, enter = false;
    std::bitset<128> keys;  // the ones that are down, by the numbers a PC keyboard has for them
};

// Plays the game instead of a person: fills in the input for the next picture.
class Robot {
  public:
    virtual ~Robot() = default;
    virtual void frame(class Host& host, Input& input) = 0;
};

class Host {
  public:
    Host(const GameData& data, Audio& audio) : data(data), audio(audio) {}
    ~Host();
    bool openWindow();
    // No window and no waiting: time passes as fast as the pictures can be made.
    void runHeadless(Robot* robot) { robot_ = robot; }

    const GameData& data;
    Audio& audio;
    Screen scr;

    double now() const { return clock_ - paused_; }  // milliseconds; stands still while paused
    // Shows the screen as it is until the given time.
    void showUntil(double t);
    void show(double ms) { showUntil(now() + ms); }

    // Buttons and keys that went down since the last look count as held, however short.
    Input input();
    void flushInput();

    int random();  // the game's own generator, 0-32767
    void seed(uint32_t s) { rng_ = s; }
    uint32_t seed() const { return rng_; }

    // Interface
    std::function<void()> menus;   // extra menus in the bar
    std::function<void()> panels;  // extra windows
    bool showDebug = false, squarePixels = false;
    bool typing = false;  // a name is being typed: no letter does anything else
    bool running() const { return game_; }
    void drawIdle();  // one interface frame while no game is running
    void reset();     // forget what the game that was left had going on
    int soundVolume = 100, musicVolume = 100;
    void applyVolumes();

    bool savePicture(const std::string& path) const;  // binary PPM

  private:
    SDL_Window* win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    SDL_Texture* tex_ = nullptr;
    Robot* robot_ = nullptr;

    double clock_ = 0, paused_ = 0;
    Input now_, latched_;
    bool pauseKey_ = false, leaving_ = false, quitting_ = false;
    uint32_t rng_ = 1;

    bool windowed_ = false, game_ = false, barShown_ = false;
    float imgX_ = 0, imgY_ = 0, imgW_ = 0, imgH_ = 0, barHeight_ = 0;

    void pump();
    void drawFrame(bool game);
    void waitUntil(double t);
    void placeMouse(float x, float y);
};
