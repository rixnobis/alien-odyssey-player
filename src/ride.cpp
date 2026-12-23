#include "ride.h"

#include <algorithm>
#include <stdexcept>

void Ride::loadScript(const std::string& name) {
    std::string wrong = script_.load(needFile("SCRIPTS/" + name));
    if (!wrong.empty()) throw std::runtime_error(wrong);
}

int Ride::countSequences() const {
    int n = 0;
    for (size_t i = at_; i < script_.commands.size(); i++)
        n += script_.commands[i].op == Script::Sequence || script_.commands[i].op == Script::Random;
    return n;
}

// ---- the videos ----

void Ride::openVideo(const std::string& name) {
    host.audio.stopFilm();
    needFilm(film, name);
    start_ = host.now();
}

bool Ride::nextPicture() {
    playing = film.next();
    if (!playing) return false;
    host.audio.queueFilm(film.sound, film.rate);
    if (first_) {
        first_ = false;
        white_ = nearestColour(film.palette, 63, 63, 63);
        fader_.start(host.scr.dac, film.palette);
    }
    return true;
}

bool Ride::endPicture() {
    put(picture);
    fader_.step(host.scr.dac);
    host.showUntil(start_ + film.nextTime());
    input_ = host.input();
    if (!input_.escape) return true;
    double asked = host.now();
    bool leave = askToLeave(true);
    start_ += host.now() - asked;
    return !leave;
}

bool Ride::runScene(const std::string& name, bool canSkip) {
    playing = false;
    quietLoops();
    openVideo(name);
    if (film.w != W || film.h != H) throw std::runtime_error("Not a video of this part: " + name);
    bool held = input_.fire || input_.shield;
    while (film.next()) {
        host.audio.queueFilm(film.sound, film.rate);
        picture.px = film.px;
        coolDown();
        rechargeShield();
        if (!endPicture()) return false;
        bool down = input_.fire || input_.shield || input_.enter;
        if (canSkip && down && !held) break;
        held = down;
        duringScene();
    }
    host.audio.stopFilm();
    return true;
}

// ---- gun and shield ----

void Ride::setGun(const Script::Command& c) {
    heatMax = c.at(0);
    heatUp_ = c.at(1);
    heatDown_ = c.at(2);
    hotRate_ = c.at(3);
    coolRate_ = c.at(4);
}

void Ride::setShield(const Script::Command& c) {
    shield = shieldMax = c.at(0);
    shieldDrain_ = c.at(1);
    shieldCharge_ = c.at(2);
    shieldDelay_ = c.at(3);
}

void Ride::coolDown() {
    wait_ = 0;
    heat = std::max(heat - heatDown_, 0);
    if (heat < heatMax * 12 >> 4) rate_ = coolRate_;
}

void Ride::rechargeShield() {
    if (shieldWait_) shieldWait_--;
    else shield = std::min(shield + shieldCharge_, shieldMax);
}

bool Ride::pullTrigger(bool pulled) {
    if (!pulled) {
        coolDown();
        rechargeShield();
        return false;
    }
    if (wait_) wait_--;
    if (wait_) return false;
    heat += heatUp_;
    if (heat > heatMax) {
        heat = heatMax;
        rate_ = hotRate_;
    }
    wait_ = rate_;
    return true;
}

void Ride::useShield(bool held, bool firing) {
    if (held) {
        shieldWait_ = shieldDelay_;
        shield = std::max(shield - shieldDrain_, 0);
    } else if (firing) {
        rechargeShield();
    }
}

// ---- words over the picture ----

void Ride::startMessage() {
    message_ = 0x24;
    messageFade_ = Shade::SOLID;
}

void Ride::drawMessage() {
    if (!message_ && !messageFade_) return;
    drawText(picture, font, line(0), 160, 65, Align::Middle, white_, shade, messageFade_);
    if (message_) message_--;
    else messageFade_--;
}

// The last picture, whatever drew it, goes dark; the words come up over it.
void Ride::gameOver(const Bytes& tune, int ticks) {
    Canvas last;
    last.resize(W, H);
    const int top = (Screen::H - H) / 2;
    for (int y = 0; y < H; y++)
        std::copy_n(&host.scr.px[(size_t)(y + top) * Screen::W], W, &last.px[(size_t)y * W]);
    picture.noClip();
    for (int level = 4; level > 1; level--) {
        for (size_t i = 0; i < last.px.size(); i++) picture.px[i] = shade.at(level, 0, last.px[i]);
        put(picture);
        host.show(TICK);
    }
    last.px = picture.px;
    uint8_t white = nearestColour(host.scr.dac, 63, 63, 63);
    for (int level = 1; level <= 4; level++) {
        picture.px = last.px;
        drawText(picture, font, line(1), 160, 65, Align::Middle, white, shade, level);
        put(picture);
        host.show(TICK);
    }
    if (!tune.empty()) playTune(tune);
    bool held = true;
    for (int i = 0; i < ticks; i++) {
        host.show(TICK);
        Input in = host.input();
        bool down = in.fire || in.shield;
        if ((down && !held) || in.escape || in.enter) break;
        held = down;
    }
    if (tune.empty()) fadeTune();
    fadeTo(black());
}
