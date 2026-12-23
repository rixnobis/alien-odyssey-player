#include "forest.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace {

// Where the program keeps its lists.
constexpr uint32_t CRASH_NAMES = 0x63de8, CUT_NAMES = 0x63e58, SEQUENCES = 0x63e80;
constexpr uint32_t ALLY_RIDER = 0x64420, ALLY_BIKE = 0x6442a, ENEMY_RIDER = 0x64430, ENEMY_BIKE = 0x64448;
constexpr uint32_t LOWEST_SIGHT = 0x6449c, SHAKE = 0x64b3c, PULSE_BRIGHTNESS = 0x64b54, PULSE_SHAPES = 0x64b74;
constexpr uint32_t SWEEP_REACH = 0x64be8;

constexpr int PLAYER_CRASH = 0x13;  // cannot be skipped, and neither can those after it, the ally's
constexpr int NEAR = 0x25000;       // a missile this big has arrived

}  // namespace

Forest::Forest(Host& host, const Settings& settings) : Ride(host, settings) { load(); }

void Forest::load() {
    missiles[1].who = Enemy2;
    needProgram(PROGRAM);
    needText("FOREST/DATA/FOREST.TXT");
    needShade("FOREST/DATA/TRANSPAR.BIN");
    needFont(font, "GLOBAL/FONT2.BIN", 22);
    sprites_.resize(SPRITES);
    auto sprites = [&](size_t at, const std::string& name) {
        std::vector<Sprite> s;
        if (!loadSprites(data, "FOREST/DATA/" + name + ".BIN", s)) throw std::runtime_error("Missing: " + name);
        for (size_t i = 0; i < s.size() && at + i < sprites_.size(); i++) sprites_[at + i] = std::move(s[i]);
    };
    sprites(DASH, "BIKEDASH");
    sprites(DASH_FIRING, "BANGDASH");
    sprites(DAMAGE_BAR, "BIKESPR");
    sprites(MISSILE, "GRENSPR");
    for (int i = 0; i < 7; i++) sprites((size_t)(BLAST + i), "EXPLODE" + std::to_string(i + 1));

    static constexpr const char* SOUNDS[NOISES] = {"PLAYER", "MIDAIR", "SPLAT1", "SPLAT2", "SPLAT3",
                                                   "WEAPON", "LAUNCH2", "LAUNCH3", "SHIELD", "HEALTH",
                                                   "DAMAGE1", "DAMAGE2", "CLANK1", "CLANK2", "EXPLO2"};
    for (size_t i = 0; i < NOISES; i++) noises_[i] = needSound(std::string("FOREST/AUDIO/") + SOUNDS[i] + ".WAV");
    static constexpr const char* TUNES[4] = {"INTRO", "FOREST", "ENDLEVEL", "DEATH"};
    for (size_t i = 0; i < 4; i++) tunes_[i] = needFile(std::string("FOREST/AUDIO/") + TUNES[i] + ".XMI");

    loadScript(settings.hard ? "NORMFRST.SCT" : "EASYFRST.SCT");
}

Outcome Forest::run(bool intro) {
    if (intro) {
        playTune(tunes_[0]);
        if (playFilms("FOREST/DATA/INTRO.SCR", {.colours = Colours::FadeIn, .shadedQuestion = false}) == End::Left) return Outcome::Left;
    }
    host.scr.dac = black();
    playTune(tunes_[1]);
    Outcome o = play();
    playing = false;
    host.audio.stopFilm();
    if (o == Outcome::Won) {
        quietSounds();
        playTune(tunes_[2]);
        if (playFilms("FOREST/DATA/OUTRO.SCR", {}) == End::Left) o = Outcome::Left;
    } else if (o == Outcome::Lost) {
        End e = allyDown_ ? playFilms("FOREST/DATA/DEATH.SCR", {.colours = Colours::Keep}) : End::Finished;
        quietSounds();
        stopTune();
        if (e == End::Left) o = Outcome::Left;
        else gameOver(tunes_[3], 75);
    }
    quietSounds();
    stopTune();
    clearScreen();
    host.scr.dac = black();
    return o;
}

// ---- the script ----

// Runs up to the next video there is something to do in, or something to look at.
bool Forest::runScript() {
    sequencesLeft = countSequences();
    for (;;) {
        const Script::Command& c = script_.commands[at_];
        switch (c.op) {
            case Script::End:
                return true;
            case Script::PlayerDamage:
                damageLimit = c.at(0);
                break;
            case Script::Limit:
                limits[c.at(0)] = c.at(1);
                break;
            case Script::Damage:
                partDamage_[c.at(0)] = c.at(1);
                break;
            case Script::Shield:
                setShield(c);
                break;
            case Script::GunHeat:
                setGun(c);
                break;
            case Script::ShotChance:
                shotChance_ = c.at(0);
                break;
            case Script::ShotDamage:
                shotDamage_ = c.at(0);
                break;
            case Script::Crash:
                crash_ = c.at(0) - 1;
                break;
            case Script::AddDamage:
                if (passed_) {
                    hits[Ally] += c.at(0);
                    allyDown_ = hits[Ally] >= limits[Ally] && !cannotLose;
                    if (allyDown_) {
                        startCrash_ = true;
                        killed(Ally, host.random() & 1 ? Rider : Bike);
                    }
                }
                break;
            case Script::Sequence:
            case Script::Random:
                if (c.op == Script::Random || !allyDown_) {
                    sequence = next_;
                    if (next_ >= 0) used_[(size_t)next_] = true;
                    startCrash_ = false;
                    startSequence_ = true;
                    at_++;
                }
                findNext();
                return false;
            case Script::Cut:
                if (!startCrash_) {
                    startCut_ = true;
                    cut_ = nextCut_;
                }
                at_++;
                if (!allyDown_) startCrash_ = false;
                findNext();
                return false;
            default:
                break;
        }
        at_++;
    }
}

// Which video the script comes to next. The original does this early to have it ready, and so it is here that the
// choice is made. Its list of what was already shown counts from 0 in runScript() and from 1 here.
void Forest::findNext() {
    next_ = nextCut_ = -1;
    for (size_t i = at_; i < script_.commands.size(); i++) {
        const Script::Command& c = script_.commands[i];
        if (c.op == Script::Sequence) {
            next_ = c.at(0) - 1;
            return;
        }
        if (c.op == Script::Cut) {
            nextCut_ = c.at(0) - 1;
            return;
        }
        if (c.op == Script::Random && !c.arg.empty()) {
            auto used = [&](int n) -> bool& { return used_[(size_t)std::clamp(n, 0, 64)]; };
            if (std::ranges::all_of(c.arg, [&](int n) { return used(n); })) used_.fill(false);
            int n;
            do n = c.arg[c.arg.size() * (size_t)host.random() >> 15];
            while (used(n));
            used(n) = true;
            next_ = n - 1;
            return;
        }
    }
}

std::string Forest::sequenceName(int n) const { return program.text((uint32_t)program.at(SEQUENCES, n * 9)); }
std::string Forest::cutName(int n) const { return program.text((uint32_t)program.at(CUT_NAMES, n)); }
std::string Forest::crashName(int n) const { return program.text((uint32_t)program.at(CRASH_NAMES, n)); }

Forest::Target Forest::target(int shape) const {
    if (shape < 0 || shape > 3) return {};
    int at = sequence * 9 + 1 + shape * 2;
    int who = program.at(SEQUENCES, at);
    if (who < Enemy1 || who > Ally) return {};
    return {who, program.at(SEQUENCES, at + 1) != Rider ? Bike : Rider};
}

void Forest::killed(int who, int part) {
    if (who == Ally) {
        crash_ = part == Rider ? pickLeastUsed(ALLY_RIDER, 5) : pickLeastUsed(ALLY_BIKE, 3);
        allyDown_ = true;
    } else {
        crash_ = part == Rider ? pickLeastUsed(ENEMY_RIDER, 12) : pickLeastUsed(ENEMY_BIKE, 7);
    }
}

int Forest::pickLeastUsed(uint32_t table, int count) {
    Bytes& uses = crashUses_[table];
    if (uses.empty())
        for (int i = 0; i < count; i++) uses.push_back(program.byteAt(table + (uint32_t)i * 2 + 1));
    size_t n = uses.size(), pick = (size_t)host.random() % n;
    for (size_t j = (pick + 1) % n; j != pick; j = (j + 1) % n) {
        // The counters go round from 255 to 0.
        if (uses[pick] == 255 && uses[j] == 0) continue;
        if (uses[pick] > uses[j] || (uses[pick] == 0 && uses[j] == 255)) {
            pick = j;
            break;
        }
    }
    uses[pick]++;
    return program.byteAt(table + (uint32_t)pick * 2);
}

// ---- the videos ----

void Forest::quietLoops() {
    hush(Alarm);
    hush(ShieldHum);
    alarmed_ = humming_ = false;
    aim_ = -1;
}

Forest::Step Forest::nextStep() {
    for (;;) {
        while (startSequence_ || startCut_ || startCrash_) {
            if (startCut_) {
                if (!runScene(cutName(cut_), true)) return Step::Left;
                startCut_ = false;
                if (runScript()) return Step::Over;
            }
            if (startCrash_) {
                bool over = runScript();
                if (!runScene(crashName(crash_), crash_ < PLAYER_CRASH)) return Step::Left;
                if (allyDown_ || down_) return Step::Lost;
                if (!over) over = runScript();
                if (over) return Step::Over;
            }
            if (startSequence_) {
                if (allyDown_ || down_) return Step::Lost;
                openVideo(sequenceName(sequence));
                for (Missile& m : missiles) m.flying = false;
                for (int who : {Enemy1, Enemy2}) {
                    hits[who] = stunned_[who] = 0;
                    isStunned_[who] = false;
                }
                cursorX = 160;
                cursorY = 90;
                startSequence_ = passed_ = shot_ = guard_ = false;
                shake_ = spark_ = 0;
                dashLevel_ = Shade::SOLID;
                sight_ = SIGHT_ENEMY;
                dash_ = DASH;
            }
        }
        if (nextPicture()) {
            picture.px = film.px;
            return Step::Picture;
        }
        passed_ = true;
        if (runScript()) return Step::Over;
    }
}

Outcome Forest::play() {
    at_ = 0;
    used_.fill(false);
    passed_ = allyDown_ = down_ = startCut_ = startCrash_ = false;
    next_ = nextCut_ = -1;
    findNext();
    runScript();
    sequencesAll = std::max(sequencesLeft, 1);
    startCut_ = startCrash_ = false;
    startSequence_ = true;  // a script starts with one
    first_ = true;
    hits[Ally] = damage = heat = wait_ = shieldWait_ = 0;
    rate_ = coolRate_;
    aim_ = onMissile_ = -1;
    shotMissile_ = false;
    pulse_.fill(0);
    pulseAt_ = 0;
    startMessage();
    clearScreen();
    for (;;) {
        switch (nextStep()) {
            case Step::Over:
                return Outcome::Won;
            case Step::Lost:
                return Outcome::Lost;
            case Step::Left:
                return Outcome::Left;
            case Step::Picture:
                break;
        }
        update();
        draw();
        if (!endPicture()) return Outcome::Left;
        control();
    }
}

// ---- the player ----

void Forest::control() {
    aim_ = onMissile_ >= 0 ? -1 : film.mask.at(cursorX, cursorY);
    const bool fire = input_.fire;
    shotMissile_ = false;
    shot_ = pullTrigger(fire);
    if (shot_) shoot();

    guard_ = input_.shield;
    const int left = guard_ ? shield - shieldDrain_ : -1;
    if (guard_ && shield > 0) {
        if (!humming_) noise(ShieldHum, true);
        humming_ = true;
    }
    if (left < 0) {
        hush(ShieldHum);
        humming_ = false;
    }
    useShield(guard_, fire);

    if (input_.moved) {
        cursorX = input_.x;
        cursorY = input_.y - (Screen::H - H) / 2;
    }
    cursorX = std::clamp(cursorX + input_.across * 8, 12, 308);
    cursorY = std::clamp(cursorY + input_.along * 8, 5, 143 - program.shortAt(LOWEST_SIGHT, cursorX));
}

void Forest::shoot() {
    shotMissile_ = onMissile_ >= 0;
    Target t = target(aim_);
    if (t.who == NOBODY) return;
    if (t.part == Bike) noise(ClankRider);
    else if (t.who == Ally) noise((Noise)(Splat1 + host.random() % 3));
    else noise(ClankFrame);
    hits[t.who] += partDamage_[t.part];
    if (hits[t.who] >= limits[t.who]) {
        if (t.who == Ally && cannotLose) return;
        startCrash_ = true;
        killed(t.who, t.part);
    } else if (t.who != Ally && (stunned_[t.who] += 10) >= 30) {
        stunned_[t.who] = 30;
        isStunned_[t.who] = true;
    }
}

// ---- what moves over the picture ----

// Somebody to shoot from: a rider of theirs, not too close to the edge.
bool Forest::findShooter(int who, int& x, int& y) const {
    for (const Mask::Shape& s : film.mask.shapes) {
        Target t = target(s.kind);
        if (t.who != who || t.part != Rider) continue;
        x = s.x + s.w / 2;
        y = s.y;
        if (x > 30 && x < 290) return true;
    }
    return false;
}

void Forest::moveMissile(Missile& m) {
    const bool shotDown = shotMissile_ && onMissile_ == &m - missiles;
    if (!m.flying) {
        m.sprite = 0;
        int x, y;
        if (isStunned_[m.who]) {
            if (--stunned_[m.who] == 0) isStunned_[m.who] = false;
        } else if (film.frames - film.frame > 30 && findShooter(m.who, x, y) && shotChance_ &&
                   !(shotChance_ & host.random())) {
            m.flying = m.solid = true;
            m.x = x;
            m.y = y;
            m.scale = 0x4000;
            int r = host.random() % 12;
            m.vx = x < 160 ? r : x == 160 ? r - 6 : -r;
            m.vy = -8;
            m.frame = 0;
            noise(host.random() % 2 ? Launch2 : Launch1);
        }
        return;
    }
    if (m.scale < NEAR && m.frame == 0 && !shotDown) {
        m.x += m.vx;
        m.y += m.vy;
        m.vy += 2;
        m.scale += 0x2800;
        m.sprite = MISSILE + missileSprite_;
        missileSprite_ = (missileSprite_ + 1) & 7;
        return;
    }
    if (m.frame == 0) {
        if (shotMissile_) {
            noise(Explosion);
        } else {
            if (int off = std::abs((m.x - 160) / 16); off <= 10) {
                if (dashLevel_ == Shade::SOLID && !cannotLose) damage += (10 - off) * shotDamage_ / 10;
                shake_ = (10 - off) * 6 / 10;
                if (damage >= damageLimit) {
                    down_ = startCrash_ = true;
                    crash_ = PLAYER_CRASH;
                    hush(Alarm);
                }
            }
            if (!down_) noise(PlayerHit);
        }
    }
    m.sprite = BLAST + m.frame++;
    m.solid = false;
    if (m.frame > 6) {
        m.flying = false;
        m.sprite = 0;
    }
}

void Forest::drawMissile(Missile& m, int level) {
    if (m.flying && m.sprite)
        picture.drawScaled(sprites_[(size_t)m.sprite], m.x, m.y, m.scale, shade, level, &m.where);
}

void Forest::update() {
    for (Missile& m : missiles) {
        moveMissile(m);
        drawMissile(m, 0);  // for its place only
    }
    if (spark_) {
        spark_ = spark_ < BLAST + 6 ? spark_ + 2 : 0;
    } else if (shot_ && aim_ >= 0) {
        spark_ = BLAST;
        sparkX_ = cursorX - 4;
        sparkY_ = cursorY - 4;
    }
    onMissile_ = -1;
    for (int i = 0; i < 2; i++)
        if (missiles[i].sprite && missiles[i].solid && missiles[i].where.has(cursorX, cursorY)) onMissile_ = i;
    sight_ = aim_ < 0 ? SIGHT : target(aim_).who == Ally ? SIGHT_ALLY : SIGHT_ENEMY;

    dash_ = shot_ ? DASH_FIRING : DASH;
    if (shot_) noise(Weapon);
    if (guard_ && shield) dashLevel_ = std::max(dashLevel_ - 1, 2);
    else dashLevel_ = std::min(dashLevel_ + 1, (int)Shade::SOLID);
    dashY_ = 100 + program.shortAt(SHAKE, shake_);
    if (shake_) shake_--;
}

void Forest::draw() {
    for (Missile& m : missiles) drawMissile(m, m.scale < 0xc000 ? 2 : m.scale < 0x1a000 ? 3 : 4);
    if (spark_) picture.drawScaled(sprites_[(size_t)spark_], sparkX_, sparkY_, 0x4000, shade, Shade::SOLID);
    picture.drawCentred(sprites_[(size_t)sight_], cursorX, cursorY);
    picture.drawShaded(sprites_[(size_t)dash_], 0, dashY_, shade, dashLevel_);
    drawPulse();
    drawRadar();
    auto bar = [&](int sprite, int x, int y, int length, int height) {
        picture.right = std::min(x + length, W - 1);
        picture.bottom = std::min(y + height, H - 1);
        picture.drawShaded(sprites_[(size_t)sprite], x, y, shade, dashLevel_);
        picture.noClip();
    };
    bar(SHIELD_BAR, 0x9c, dashY_ + 0x19, shield * 23 / std::max(shieldMax, 1) - 1, 4);
    int hurt = damage * 43 / std::max(damageLimit, 1);
    if (hurt > 30 && !alarmed_) {
        noise(Alarm, true);
        alarmed_ = true;
    }
    bar(DAMAGE_BAR, 0x89, dashY_ + 0x14, hurt, 3);
    bar(HEAT_BAR, 0x88, dashY_ + 0x1d, heat * 42 / std::max(heatMax, 1), 0x35);
    drawMessage();
}

// How the ally is doing: a line of 20 columns, drawn anew by a bright spot that runs along it.
void Forest::drawPulse() {
    const int left = 0x5c, middle = dashY_ + 0x21;
    const int state = hits[Ally] * 4 / std::max(limits[Ally], 1) + 1;
    const uint8_t colour = state == 4 ? 0x99 : 0x85;
    auto shape = [&](int i) { return (int8_t)program.byteAt(PULSE_SHAPES + (uint32_t)(state * 20 + i)); };
    for (int i = 0; i < 20; i++) {
        int k = (i + pulseAt_) & 31, after = (i + 1) % 20;
        if (k < 2) {
            pulse_[(size_t)i] = shape(i);
            pulse_[(size_t)after] = shape(after);
        }
        int a = pulse_[(size_t)i], b = pulse_[(size_t)after];
        int level = std::clamp(program.byteAt(PULSE_BRIGHTNESS + (uint32_t)k) - (4 - dashLevel_), 0, 4);
        if (std::abs(a) == 6 && k == 0) noise(Pulse);
        // Going up, the original takes what is under the line from below it, even from below the picture.
        for (int j = 0; j < std::max(std::abs(b - a), 1); j++) {
            int from = middle + a + j, to = b < a ? middle + a - j : from;
            uint8_t under = from < H ? picture.at(left + i, from) : 0;
            if (to < H) picture.at(left + i, to) = shade.at(level, under, colour);
        }
    }
    pulseAt_ = (pulseAt_ + 2) % 32;
}

// The way to the village: it comes closer to the middle with every sequence.
void Forest::drawRadar() {
    picture.drawShaded(sprites_[(size_t)(SWEEP + sweep_)], 0xc4, dashY_ + 0x16, shade, dashLevel_);
    sweep_ = (sweep_ + 1) & 15;
    if (sweep_ == 0) villageSeen_ = selfSeen_ = false;
    const int up = sequencesLeft * 22 / sequencesAll, side = sequencesLeft * 3 / sequencesAll;
    const int reach = program.shortAt(SWEEP_REACH, sweep_);
    picture.top = dashY_ + 0x17;
    picture.bottom = std::min(dashY_ + 0x2d, H - 1);
    auto dot = [&](int& left, bool& seen, int distance, int sprite, int x, int y) {
        if (!left && !seen && reach > distance) {
            left = 7;
            seen = true;
        }
        if (!left) return;
        picture.drawShaded(sprites_[(size_t)sprite], x, y, shade, std::clamp(left / 2 + dashLevel_ - 3, 1, 4));
        left--;
    };
    dot(dotVillage_, villageSeen_, up, DOT_VILLAGE, 0xd4 - side, dashY_ + 0x2c - up);
    dot(dotSelf_, selfSeen_, 0, DOT_SELF, 0xd4, dashY_ + 0x2c);
    picture.noClip();
}

std::string Forest::state() const {
    auto of = [](int a, int b) { return std::to_string(a) + " of " + std::to_string(b); };
    return "damage " + of(damage, damageLimit) + ", ally " + of(hits[Ally], limits[Ally]) + ", enemies " +
           of(hits[Enemy1], limits[Enemy1]) + " and " + of(hits[Enemy2], limits[Enemy2]);
}
