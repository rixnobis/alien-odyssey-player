#include "truck.h"

#include <algorithm>
#include <array>

#include "../film.h"
#include "sprites.h"

namespace foot {

namespace {

constexpr uint32_t WON_FILMS = 0xc62f4, LOST_FILMS = 0xc6310;  // lists of names
constexpr int WON_COUNT = 7, LOST_COUNT = 3;
constexpr int ENOUGH = 24, ENOUGH_HARD = 48;  // hits
constexpr int GUN = 0x22e, SIGHT = 0x238, SIGHT_ON = 0x239, HIT = 0x23a, HIT_END = 0x23d;  // sprites
constexpr int SHOT_SOUND = 0x13;  // of the first weapon
constexpr int STEP = 6;           // of the sight, for each picture that a key is down
constexpr int UNDER_BAR = 25;     // where a film with bars above and below it starts
constexpr uint8_t HALF = 0x80;

class Truck {
  public:
    explicit Truck(World& w) : world_(w), host_(w.host) {}
    bool run();

  private:
    World& world_;
    Host& host_;
    Sprites sprites_;
    Canvas canvas_;
    Film film_;
    Palette colours_{};  // of the films so far
    double start_ = 0;
    uint8_t half_ = 0;
    bool held_ = false;  // the key that skips a film
    bool fadeIn_ = false;  // the colours of the next film come in eight steps
    Fader fader_;

    int x_ = 160, y_ = 100;
    bool firing_ = false, shot_ = false;  // a shot leaves the gun in this picture
    int gun_ = GUN, hit_ = 0, hitX_ = 0, hitY_ = 0;
    int target_ = 0, hits_ = 0;

    void open(const std::string& name);
    bool next(int y);  // false for the last picture, which is never seen
    void show();
    void clear();
    bool film(const std::string& name, int y, bool fadesOut = false);  // false when it was skipped
    bool films(uint32_t list, int count);

    bool shoot();
    void moveHit();
    void moveSight();
    void moveGun();
    void drawHit(Canvas& c) const;
    void lookAtInput();
};

// ---- films ----

void Truck::open(const std::string& name) {
    world_.stage.needFilm(film_, name);
    Palette eight;
    for (size_t i = 0; i < eight.size(); i++) eight[i] = (uint8_t)(colours_[i] << 2);
    film_.follow(film_.h == Screen::H ? canvas_.px : std::vector<uint8_t>(), eight, half_);
    start_ = host_.now();
}

bool Truck::next(int y) {
    if (!film_.next()) return false;
    host_.audio.queueFilm(film_.sound, film_.rate);
    for (int row = 0; row < film_.h && y + row < Screen::H; row++)
        std::copy_n(&film_.px[(size_t)row * (size_t)film_.w], std::min(film_.w, Screen::W), &canvas_.at(0, y + row));
    if (film_.newPalette) {
        colours_ = film_.palette;
        if (fadeIn_) fader_.start(host_.scr.dac, colours_);
        else host_.scr.dac = colours_;
        fadeIn_ = false;
    }
    return film_.frame + 1 < film_.frames;
}

void Truck::show() {
    fader_.step(host_.scr.dac);
    std::ranges::copy(canvas_.px, host_.scr.px.begin());
    host_.showUntil(film_.isOpen() ? start_ + film_.nextTime() : host_.now());
    world_.readKeys();
}

void Truck::clear() {
    std::ranges::fill(canvas_.px, uint8_t{0});
    film_.close();
    show();
}

bool Truck::film(const std::string& name, int y, bool fadesOut) {
    open(name);
    Fader fader;
    bool skipped = false;
    while (!skipped && next(y)) {
        if (fadesOut && film_.frames - film_.frame - 1 == 8) fader.start(host_.scr.dac, Stage::black());
        fader.step(host_.scr.dac);
        show();
        const bool down = world_.key(USE);
        skipped = down && !held_;
        if (!down) held_ = false;
    }
    if (skipped) host_.audio.stopFilm();
    film_.close();
    return !skipped;
}

// Each one takes the other half of the palette.
bool Truck::films(uint32_t list, int count) {
    for (int i = 0; i < count; i++) {
        if (!film(world_.program.text((uint32_t)world_.program.at(list, i)), UNDER_BAR)) return false;
        half_ ^= HALF;
    }
    return true;
}

bool Truck::run() {
    const GameData& d = world_.stage.data;
    for (int i = 0; i < 5; i++)
        sprites_.load(d, "GRAPHICS/COMMBUNK/GUN" + std::to_string(i + 1) + ".BIN", GUN + i * 2);
    canvas_.resize(Screen::W, Screen::H);
    host_.scr.dac = {};
    world_.stopSounds();
    open("GRAPHICS/COMMBUNK/TURN.BRP");
    fadeIn_ = true;
    while (next(0)) show();
    const bool won = shoot();
    world_.targets = nullptr;
    held_ = world_.key(USE);
    world_.branchTune(won ? -4 : -3);
    world_.changeTune();
    if (won) {
        film("GRAPHICS/COMMBUNK/JUMP01.BRP", 0, true);
        clear();
        films(WON_FILMS, WON_COUNT);
        host_.scr.dac = {};
        clear();
    } else {
        if (!world_.mildFilms) film("GRAPHICS/COMMBUNK/JUMP02.BRP", 0);
        clear();
        if (films(LOST_FILMS, LOST_COUNT)) {
            clear();
            half_ = 0;
            film("GRAPHICS/GAMEOVER.BRP", UNDER_BAR);
        }
    }
    world_.changeTune();
    if (host_.scr.dac != Stage::black()) world_.stage.fadeTo(Stage::black());
    clear();
    return won;
}

// ---- shooting ----

bool Truck::shoot() {
    const int enough = world_.stage.settings.hard ? ENOUGH_HARD : ENOUGH;
    open("GRAPHICS/COMMBUNK/TRUCK.BRP");
    world_.targets = &film_.mask;
    Canvas film;
    do {
        if (!next(0)) return false;
        film = canvas_;  // what is drawn over it must not stay
        moveHit();
        moveSight();
        moveGun();
        drawHit(canvas_);
        canvas_.drawCentred(sprites_.at(target_ ? SIGHT_ON : SIGHT), x_, y_);
        canvas_.draw(sprites_.at(gun_), (x_ - 160) / 4 + 90, 122);
        show();
        canvas_ = film;
        lookAtInput();
    } while (hits_ < enough);
    host_.audio.stopFilm();
    return true;
}

void Truck::lookAtInput() {
    const Input& in = world_.input();
    if (in.moved) {
        x_ = std::clamp(in.x, 10, 300);
        y_ = std::clamp(in.y, 5, 180);
    }
    if (world_.key(FORWARD)) y_ = std::max(y_ - STEP, 5);
    if (world_.key(BACK)) y_ = std::min(y_ + STEP, 180);
    if (world_.key(LEFT)) x_ = std::max(x_ - STEP, 10);
    if (world_.key(RIGHT)) x_ = std::min(x_ + STEP, 300);
    firing_ = in.fire || world_.key(FIRE);
}

// Where the last shot that hit has exploded.
void Truck::moveHit() {
    if (hit_) {
        hit_ = hit_ == HIT_END ? 0 : hit_ + 1;
    } else if (shot_ && target_) {
        hit_ = HIT;
        hitX_ = x_;
        hitY_ = y_;
    }
}

void Truck::moveSight() {
    target_ = film_.mask.at(x_, y_) + 1;
    if (!shot_) return;
    world_.sound(SHOT_SOUND + world_.player.weapon);
    if (target_) hits_++;
}

// Eight pictures of firing, then two in which it comes to rest. A shot leaves with every second one.
void Truck::moveGun() {
    const int at = gun_ - GUN;
    if (at == 0 && !firing_) return;
    shot_ = false;
    if (at == 9) {
        gun_ = GUN;
    } else if (at == 8) {
        gun_ = GUN + (firing_ ? 1 : 9);
        shot_ = firing_;
    } else if (at % 2 == 0) {
        gun_++;
        shot_ = true;
    } else {
        gun_ = firing_ || at == 7 ? gun_ + 1 : GUN + 8;
    }
}

// The way ahead gets shorter, so explosions grow.
void Truck::drawHit(Canvas& c) const {
    if (!hit_) return;
    const Sprite& s = sprites_.at(hit_);
    const int scale = film_.frame * 0x1f800 / film_.frames + 0x800, step = (int)(0x100000000 / scale);
    const int w = (int)((int64_t)s.w * scale >> 16), h = (int)((int64_t)s.h * scale >> 16);
    if (w == 0 || h == 0) return;
    const int left = hitX_ - w / 2, top = hitY_ - h / 2;
    for (int y = std::max(top, 0); y < std::min(top + h, c.h); y++) {
        const uint8_t* const row = &s.px[(size_t)(((y - top) * step) >> 16) * (size_t)s.w];
        for (int x = std::max(left, 0); x < std::min(left + w, c.w); x++)
            if (const uint8_t v = row[((x - left) * step) >> 16]) c.at(x, y) = v;
    }
}

}  // namespace

bool rideTruck(World& w) { return Truck(w).run(); }

}  // namespace foot
