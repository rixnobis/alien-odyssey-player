#include "terminals.h"

#include <algorithm>

#include "audiokey.h"

namespace foot {

namespace {

// For each terminal: four rooms that have it, the page it starts with, and its files of sprites.
constexpr uint32_t COMMBUNK = 0xc2de3, ARMOURY = 0xc5d9d;
constexpr int COMMBUNK_COUNT = 8, ARMOURY_COUNT = 9;
constexpr uint32_t FILES = 14, FILE_SIZE = 36, NAME_SIZE = 32;
constexpr uint32_t BUTTON_SIZE = 25;
constexpr uint32_t HERE = 0x44323;  // what a button does that shows where the player is: see terminalparts.cpp

constexpr int LETTERS = 0xdf, POINTER = 0x146, WINDOW = 0x145, MAP_SPRITE = 0x157;  // sprites
constexpr int WINDOW_X = 100, WINDOW_Y = 62, FILM_X = 120, FILM_Y = 70;
constexpr int MAP_X = 123, MAP_Y = 71, MAP_W = 123, MAP_H = 70;
constexpr size_t MAP = 7;  // the button that is the map, on its page
constexpr uint8_t HALF = 0x80;  // of the palette, for films
constexpr double PICTURE = 67, FADE_STEP = 4000.0 / 70;
enum Noise { START = 0x73, STOP = 0x74, PRESS = 0x75, MIXED = 0xa0 };
constexpr int SHIFT_LEFT = 0x2a, SHIFT_RIGHT = 0x36;

}  // namespace

void runTerminal(World& w) {
    if (!w.terminals) w.terminals = std::make_unique<Terminals>(w);
    w.terminals->run();
}

Terminals::Terminals(World& w)
    : world_(w), host_(w.host), program_(w.program), controls_(w), writer_{sprites_, w.program, Letters::Terminal} {
    sprites_.load(w.stage.data, "TERMINAL/DATA/SFONT.BIN", LETTERS);
    screen_.resize(Screen::W, Screen::H);
}

Terminals::Page& Terminals::load(uint32_t at) {
    const auto [place, fresh] = pages_.try_emplace(at);
    Page& p = place->second;
    if (!fresh) return p;
    const int count = program_.shortAt(at);
    for (int i = 0; i < count; i++) {
        const uint32_t b = at + 4 + (uint32_t)i * BUTTON_SIZE;
        p.buttons.push_back({program_.byteAt(b), program_.shortAt(b + 1), program_.shortAt(b + 3),
                             program_.shortAt(b + 5), program_.shortAt(b + 7), program_.shortAt(b + 11),
                             (uint32_t)program_.at(b + 13), (uint32_t)program_.at(b + 17),
                             (uint32_t)program_.at(b + 21)});
    }
    return p;
}

// Gives back the first page, or 0 when this room has no terminal.
uint32_t Terminals::openFiles() {
    const bool first = world_.level.name == Level::Commbunk;
    for (int i = 0; i < (first ? COMMBUNK_COUNT : ARMOURY_COUNT); i++) {
        const uint32_t t = (uint32_t)program_.at(first ? COMMBUNK : ARMOURY, i);
        bool here = false;
        for (int k = 0; k < 4; k++) here |= program_.shortAt(t, k) == world_.roomNumber;
        if (!here) continue;
        for (int k = 0; k < program_.shortAt(t + 12); k++) {
            const uint32_t f = t + FILES + (uint32_t)k * FILE_SIZE;
            sprites_.load(world_.stage.data, program_.text(f), program_.at(f + NAME_SIZE));
        }
        return (uint32_t)program_.at(t + 8);
    }
    return 0;
}

// The picture is ready; it stays until the given time.
void Terminals::swap(double until) {
    host_.scr.px = {};
    std::ranges::copy(screen_.px, host_.scr.px.begin());
    host_.showUntil(until);
    world_.readKeys();
}

void Terminals::fade(const Palette& to) {
    if (host_.scr.dac == to) return;
    Fader f;
    f.start(host_.scr.dac, to);
    while (f.step(host_.scr.dac)) {
        host_.show(FADE_STEP);
        world_.readKeys();
    }
}

// ---- the screen ----

void Terminals::run() {
    world_.audioKey->close();
    clearance_ = 0;
    for (unsigned hand : {STAFF_HAND, SOLDIER_HAND, CENTURIAN_HAND, LEADER_HAND, ESCORT_HAND})
        clearance_ += (world_.player.items & hand) != 0;
    page_ = openFiles();
    if (!page_) return;
    load(page_);
    host_.scr.dac = {};
    readLbm(world_.stage.needFile("TERMINAL/DATA/TERMINAL.LBM"), back_, colours_);
    for (size_t i = 0; i < colours8_.size(); i++) colours8_[i] = (uint8_t)(colours_[i] << 2);
    world_.readPointer();
    message_ = 0;
    leaving_ = false;
    world_.sound(START, nullptr, 0, &sound_);
    bool wait = true;
    for (bool first = true; !leaving_; first = false) {
        screen_.px = back_.px;
        findButton();
        draw();
        if (filmOn_ && !filmWaits_) loopFilm();
        if (!cage_) screen_.draw(sprites_.at(POINTER + onButton_), world_.pointerX, world_.pointerY);
        drawMessage();
        world_.drawSubtitle(screen_, colours8_.data());
        swap(filmOn_ && !filmWaits_ && film_.isOpen() ? filmStart_ + film_.nextTime() : host_.now() + PICTURE);
        if (first) fade(colours_);
        if (world_.level.name == Level::Commbunk) world_.sayOnce(2, 0x89);
        if (wait) waitForUse();
        wait = !cage_ && press();
        if (cage_ && --cage_ == 1) break;
    }
    if (!cage_) world_.sound(STOP, nullptr, 0, &sound_);
    film_.close();
    host_.audio.stopFilm();
    fade(Stage::black());
    std::ranges::fill(screen_.px, uint8_t{0});
    swap(host_.now());
    world_.stopSound(sound_);
}

// The game stands still until what brought us here was let go.
void Terminals::waitForUse() {
    while (world_.key(USE)) {
        host_.show(PICTURE / 4);
        world_.readKeys();
    }
    while (world_.readPointer()) {
        host_.show(PICTURE / 4);
        world_.readKeys();
    }
}

void Terminals::draw() {
    Page& p = page();
    for (size_t i = 0; i < p.buttons.size(); i++) {
        Button& b = p.buttons[i];
        look(b, (int)i == p.under);
        if (b.flags & SHOWN) drawButton(b);
    }
}

void Terminals::drawMessage() {
    if (message_ == 0) {
        filmWaits_ = false;
        return;
    }
    message_--;
    if (messageAt_ == OnTop) writer_.write(screen_, messageText_, 160, 25, Put::Middle);
    else writer_.write(screen_, messageText_, 184, 110, Put::Middle);
}

// ---- the pointer ----

void Terminals::findButton() {
    Page& p = page();
    const int x = world_.pointerX + 7, y = world_.pointerY + 1;  // the tip
    int mapX = 0, mapY = 0;
    onButton_ = false;
    p.under = -1;
    const size_t count = mix_ == NotMixed ? p.buttons.size() : std::min<size_t>(p.buttons.size(), 1);
    for (size_t i = 0; i < count; i++) {
        const Button& b = p.buttons[i];
        const Sprite& s = sprites_.at(b.sprite);
        int left = b.x, top = b.y;
        if (!(b.flags & BUTTON)) {
            if (b.sprite == MAP_SPRITE) {
                mapX = MAP_X - b.x;
                mapY = MAP_Y - b.y;
                continue;
            }
            if (!(b.flags & ON_MAP) || x < MAP_X || x >= MAP_X + MAP_W + 1 || y < MAP_Y || y >= MAP_Y + MAP_H + 1)
                continue;
            left += mapX;
            top += mapY;
        }
        if (x < left || x >= left + s.w || y < top || y >= top + s.h) continue;
        onButton_ = true;
        p.under = (int)i;
        return;
    }
}

bool Terminals::find(TerminalAct act, int value, int& x, int& y, bool& there) {
    if (!pages_.contains(page_)) return false;
    int mapX = 0, mapY = 0;
    const Page& p = page();
    for (size_t i = 0; i < p.buttons.size(); i++) {
        const Button& b = p.buttons[i];
        if (b.sprite == MAP_SPRITE) {
            mapX = MAP_X - b.x;
            mapY = MAP_Y - b.y;
        }
        if (b.act != (uint32_t)act || !(b.flags & (BUTTON | ON_MAP))) continue;
        if (b.room >= 0 && !here(b) && act != TerminalAct::REPAIR_PAGE) continue;
        if (value >= 0 && b.value != value) continue;
        const Sprite& s = sprites_.at(b.sprite);
        const bool onMap = !(b.flags & BUTTON);
        x = b.x + (onMap ? mapX : 0) + s.w / 2;
        y = b.y + (onMap ? mapY : 0) + s.h / 2;
        if (onMap) {  // only a part of it may be seen
            x = std::clamp(x, MAP_X, MAP_X + MAP_W);
            y = std::clamp(y, MAP_Y, MAP_Y + MAP_H);
        }
        x -= 7;  // from its tip
        y -= 1;
        there = p.under == (int)i;
        return true;
    }
    return false;
}

// Whether its button is down.
bool Terminals::lookAtInput() {
    const int step = world_.typed(SHIFT_LEFT) || world_.typed(SHIFT_RIGHT) ? 8 : 2;
    int &x = world_.pointerX, &y = world_.pointerY;
    if (world_.key(FORWARD)) y = std::max(y - step, 0);
    if (world_.key(BACK)) y = std::min(y + step, 180);
    if (world_.key(LEFT)) x = std::max(x - step, 0);
    if (world_.key(RIGHT)) x = std::min(x + step, 310);
    return world_.readPointer();
}

// Whether the button has to be let go before anything else.
bool Terminals::press() {
    const bool down = lookAtInput();
    const int under = page().under;
    if ((!world_.key(USE) && !down) || under < 0 || (mix_ != NotMixed && under != 0)) {
        still_ = false;
        return false;
    }
    if (page_ != lastPage_ || under != lastButton_) {
        message_ = 0;
        lastPage_ = page_;
        lastButton_ = under;
        still_ = false;
    }
    if (mix_ != NotMixed) {
        if (mix_ == Mixed) elements_ = 0;
        mix_ = NotMixed;
        mixTime_ = 0;
    }
    presses_++;
    const bool letGo = act(button((size_t)under));
    if (!leaving_) {
        if (!quiet_ && !still_) {
            world_.sound(PRESS);
            still_ = true;
        }
        quiet_ = false;
    }
    if (!filmGoesOn_) {
        if (filmOn_ && film_.isOpen()) {
            film_.close();
            host_.audio.stopFilm();
        }
        filmOn_ = filmNext_;
    }
    filmGoesOn_ = false;
    if (findRoom_) showHere();
    findRoom_ = false;
    return letGo;
}

// Moves the map so that the place where the player is comes to its middle.
void Terminals::showHere() {
    for (const Button& b : page().buttons) {
        if (b.look != HERE || !here(b) || page().buttons.size() <= MAP) continue;
        const Sprite& s = sprites_.at(b.sprite);
        Button& map = button(MAP);
        const Sprite& whole = sprites_.at(map.sprite);
        map.x = std::clamp(b.x - 61 + s.w / 2, 0, std::max(whole.w - MAP_W, 0));
        map.y = std::clamp(b.y - 35 + s.h / 2, 0, std::max(whole.h - MAP_H, 0));
        return;
    }
}

// ---- films ----

void Terminals::openFilm() {
    world_.stage.needFilm(film_, filmName_);
    Palette eight;
    for (size_t i = 0; i < eight.size(); i++) eight[i] = (uint8_t)(colours_[i] << 2);
    film_.follow({}, eight, HALF);
    filmStart_ = host_.now();
}

// Draws the next one in its window. False when it was the last.
bool Terminals::filmPicture() {
    if (!film_.next()) return false;
    host_.audio.queueFilm(film_.sound, film_.rate);
    for (int y = 0; y < film_.h && FILM_Y + y < Screen::H; y++)
        std::copy_n(&film_.px[(size_t)y * (size_t)film_.w], std::min(film_.w, Screen::W - FILM_X),
                    &screen_.at(FILM_X, FILM_Y + y));
    if (film_.newPalette) {
        std::copy(film_.palette.begin() + HALF * 3, film_.palette.end(), colours_.begin() + HALF * 3);
        host_.scr.dac = colours_;
    }
    return film_.frame + 1 < film_.frames;
}

// The last picture of a film is never seen: its first one comes at once.
void Terminals::loopFilm() {
    for (int tries = 0; tries < 2; tries++) {
        if (!film_.isOpen()) openFilm();
        if (mix_ != NotMixed) screen_.draw(sprites_.at(WINDOW), WINDOW_X, WINDOW_Y);
        if (filmPicture()) return;
        film_.close();
        if (mix_ != NotMixed) return mixtureOver();
    }
}

void Terminals::mixtureOver() {
    if (mix_ == Spoilt) {
        goBack();
        findButton();
        draw();
    } else {
        elements_ = 0;
        world_.sound(MIXED);
    }
    mix_ = NotMixed;
    filmOn_ = false;
}

void Terminals::show(uint32_t film) {
    world_.sound(PRESS, nullptr, 0, &sound_);
    quiet_ = true;
    filmName_ = program_.text(film);
    openFilm();
    screen_.px = back_.px;
    for (;;) {
        draw();
        screen_.draw(sprites_.at(WINDOW), WINDOW_X, WINDOW_Y);
        if (!filmPicture()) break;
        swap(filmStart_ + film_.nextTime());
    }
    film_.close();
}

}  // namespace foot
