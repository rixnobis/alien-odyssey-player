#include "mine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace {

// Where the program keeps its lists.
constexpr uint32_t CUT_NAMES = 0x73844, DEATH_NAMES = 0x7383c, SEQUENCES = 0x73860;
constexpr uint32_t SIGHT_MARGIN = 0x73b74, RADAR_REACH = 0x74004, KINDS = 0x74290;
constexpr uint32_t KICKS_RIGHT = 0x74aae, KICKS_LEFT = 0x74ac0, WOBBLE = 0x74ae0;
constexpr uint32_t WINDOW_LEFT = 0x7a0be, WINDOW_RIGHT = 0x7a2ee, SINE_STEP = 0x70fd0;
constexpr struct {
    uint32_t at;
    int length;
} PATHS[10] = {{0x742fc, 8}, {0x7435c, 8}, {0x743bc, 7},   {0x74410, 10}, {0x74488, 10},
               {0x74500, 44}, {0x74710, 8}, {0x74770, 16}, {0x74830, 44}, {0x74a40, 9}};

constexpr int FAR = 0x1000;  // where things come into sight
constexpr int BEAM = 20, MARK_GOOD = 23, MARK_BAD = 24, MISSILES = 25, MINES = 31, BALLS = 37, BURSTS = 43;
// The window of the cockpit that things are drawn in; right and bottom are the first ones outside.
constexpr int LEFT = 42, RIGHT = 274, BOTTOM = 140, MIDDLE_X = 160, MIDDLE_Y = 75, DEPTH = 256;

int16_t low(int v) { return (int16_t)v; }
int around(int angle) { return angle & (Mine::TURN - 1); }

}  // namespace

Mine::Mine(Host& host, const Settings& settings) : Ride(host, settings) { load(); }

void Mine::load() {
    needProgram(PROGRAM);
    needText("MINE/DATA/MINE.TXT");
    needShade("MINE/DATA/TRANSPAR.BIN");
    needFont(font, "GLOBAL/FONT2.BIN", 22);
    for (int i = 1; i <= 7; i++) {
        std::string name = "MINE/DATA/" + (i <= 6 ? "COCKSPR" + std::to_string(i) : std::string("COCKBITS")) + ".BIN";
        if (!loadSprites(data, name, sprites_)) throw std::runtime_error("Missing: " + name);
    }
    if (sprites_.size() < SPRITES) throw std::runtime_error("Not all pictures are there: MINE/DATA");
    Canvas c;
    c.resize(W, H);
    c.draw(sprites_[COCKPIT], 0, 0);
    cockpit_ = c.px;

    // {s16 x, y, z, width, height, angle, u32 page, u8 u, v, width, height, whether colour 0 is transparent}
    Bytes t = needFile("MINE/DATA/TEXTURES.BIN");
    size_t pages = 0;
    for (size_t o = 0; o + 21 <= t.size(); o += 21) {
        textures_.push_back({low((int)u16at(t, o + 6)), low((int)u16at(t, o + 8)), (int)u32at(t, o + 12), t[o + 16],
                             t[o + 17], t[o + 18], t[o + 19], t[o + 20] != 0});
        pages = std::max<size_t>(pages, u32at(t, o + 12) + 1);
    }
    if (textures_.size() < 215 || pages > 100) throw std::runtime_error("Not as expected: MINE/DATA/TEXTURES.BIN");
    for (size_t i = 0; i < pages; i++) {
        std::string n = std::to_string(i);
        pages_.push_back(needFile("MINE/DATA/TEXTUR" + std::string(2 - n.size(), '0') + n + ".BIN"));
        pages_.back().resize(256 * 256);
    }
    shadow_ = needFile("MINE/DATA/MINEQUE.BIN");
    shadow_.resize(5 * 256);
    double step = 0;
    const uint64_t bits = (uint32_t)program.at(SINE_STEP) | (uint64_t)(uint32_t)program.at(SINE_STEP + 4) << 32;
    std::memcpy(&step, &bits, sizeof step);
    for (size_t i = 0; i < sine_.size(); i++) sine_[i] = (int)(std::sin((double)i * step) * 65536);

    static constexpr const char* SOUNDS[NOISES] = {"WEAPON", "DAMAGE2", "SHIELD", "MINEHIT", "DESTROY",
                                                   "LAUNCH2", "MIDAIR", "COLLISI3", "CLUNK3", "CLUNK4",
                                                   "FAN", "PLAYERSH", "PWRBEAM"};
    for (size_t i = 0; i < NOISES; i++) noises_[i] = needSound(std::string("MINE/AUDIO/") + SOUNDS[i] + ".WAV");
    static constexpr const char* NAMES[TUNES] = {"INTRO", "MINE", "DEATH", "OUTRO"};
    for (size_t i = 0; i < TUNES; i++) tunes_[i] = needFile(std::string("MINE/AUDIO/") + NAMES[i] + ".XMI");
    loadScript(settings.hard ? "NORMMINE.SCT" : "EASYMINE.SCT");
}

Outcome Mine::run(bool intro) {
    if (intro) {
        playTune(tunes_[IntroTune]);
        if (playFilms("MINE/DATA/INTRO.SCR", {.shadedQuestion = false}) == End::Left)
            return Outcome::Left;
    }
    host.scr.dac = black();
    playTune(tunes_[MineTune]);
    Outcome o = play();
    playing = false;
    host.audio.stopFilm();
    quietSounds();
    if (o == Outcome::Won) {
        playTune(tunes_[OutroTune]);
        if (playFilms("MINE/DATA/OUTRO.SCR", {}) == End::Left) o = Outcome::Left;
    } else if (o == Outcome::Lost) {
        gameOver({}, 60);
    }
    stopTune();
    clearScreen();
    host.scr.dac = black();
    return o;
}

// ---- the script ----

bool Mine::runScript() {
    sequencesLeft = countSequences();
    for (bool stop = false; !stop; at_++) {
        const Script::Command& c = script_.commands[at_];
        switch (c.op) {
            case Script::End:
                return true;
            case Script::PlayerDamage:
                damageLimit = c.at(0);
                break;
            case Script::Shield:
                setShield(c);
                break;
            case Script::GunHeat:
                setGun(c);
                break;
            case Script::Sequence:
                sequence = c.at(0) - 1;
                startSequence_ = stop = true;
                break;
            case Script::Cut:
                cut_ = c.at(0) - 1;
                startCut_ = stop = true;
                break;
            case Script::Rotate:
                turns.push_back({c.at(0), c.at(1), c.at(2)});
                break;
            case Script::Object:
                triggers_.push_back({c.at(0), c.at(1), c.at(2), c.at(3), c.at(4), c.at(7)});
                break;
            case Script::MissileDamage:
                for (size_t i = 0; i < 4; i++) missileDamage_[i] = c.at(i);
                break;
            case Script::MineShips:
                ships_ = std::min(c.at(0), (int)shipSlots_.size());
                break;
            case Script::ShipDef:
                if (c.at(0) >= 0 && c.at(0) < 5) shipHits_[c.at(0)] = c.at(3);
                break;
            case Script::RotateDamage:
                fits_ = c.at(0);
                badly_ = c.at(1);
                rollDamage_ = c.at(2);
                break;
            case Script::WaveDef:
                for (size_t i = 0; i < 10; i++) wave_[i] = c.at(i);
                break;
            case Script::MineSpeed:
                shipSpeed_ = c.at(0);
                speed_ = c.at(1);
                break;
            default:
                break;
        }
    }
    next_ = -1;
    for (size_t i = at_; i < script_.commands.size(); i++) {
        if (script_.commands[i].op == Script::Cut) break;
        if (script_.commands[i].op != Script::Sequence) continue;
        next_ = script_.commands[i].at(0) - 1;
        break;
    }
    return false;
}

void Mine::quietLoops() {
    for (Noise n : {Alarm, ShieldHum, FanNoise, Engine}) hush(n);
    alarmOn_ = shieldOn_ = fanOn_ = engineOn_ = false;
}

Mine::Step Mine::nextStep() {
    auto name = [&](uint32_t table, int n) { return program.text((uint32_t)program.at(table, n)); };
    for (;;) {
        if (startCut_) {
            if (!runScene(name(CUT_NAMES, cut_), true)) return Step::Left;
            for (Object& o : objects) remove(o);
            turns.clear();
            triggers_.clear();
            startCut_ = false;
            if (runScript()) return Step::Over;
        }
        if (dead_) {
            playTune(tunes_[DeathTune]);
            return runScene(name(DEATH_NAMES, death_), true) ? Step::Lost : Step::Left;
        }
        if (startSequence_) {
            openVideo(name(SEQUENCES, sequence * 9));
            if (film.w != 256 || film.h != 256) throw std::runtime_error("Not a video of the mine");
            startSequence_ = shot_ = shieldKey_ = false;
        }
        if (startCut_) continue;
        if (nextPicture()) return Step::Picture;
        turns.clear();
        triggers_.clear();
        if (runScript()) return Step::Over;
    }
}

Outcome Mine::play() {
    for (Object& o : objects) o = {};
    shipSlots_.fill(nullptr);
    at_ = 0;
    startCut_ = startSequence_ = dead_ = false;
    runScript();
    sequencesAll = std::max(sequencesLeft, 1);
    first_ = true;
    cursorX = 160;
    cursorY = 90;
    roll = rollSpeed_ = hull = core = heat = kick_ = 0;
    kicks_ = KICKS_RIGHT;
    startMessage();
    clearScreen();
    input_ = host.input();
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
        if (!engineOn_) noise(Engine, true);
        engineOn_ = true;
        picture.px = cockpit_;
        drawTunnel();
        for (int* w : {&wobbleX_, &wobbleY_}) {
            if (*w) --*w;
            else if (host.random() % 15 == 0) *w = host.random() % 14;
        }
        release();
        spawnShips();
        moveObjects();
        drawObjects();
        // The original looks at its input before the picture is shown, but asks for it at the same moment as we do: right
        // after the picture before.
        stepShield();
        control();
        if (!settings.hard) drawHint();
        updateCockpit();
        drawCockpit();
        drawMessage();
        if (!endPicture()) return Outcome::Left;
        if (std::ranges::none_of(objects, [](const Object& o) { return o.type == Fan; })) {
            hush(FanNoise);
            fanOn_ = false;
        }
        checkBars();
        aim();
        checkTurns();
        steer();
    }
}

// ---- drawing the tunnel and what is in it ----

// The table of sines is a little off from 1024 on, and the original looks up both of its steps in it. That is why the
// left half of the picture sits a line higher than the right one when the craft is level.
void Mine::drawTunnel() {
    const int s = sine_[(size_t)roll], c = sine_[(size_t)roll + 256];
    const size_t back = (size_t)around(roll - 256);
    const int across = -sine_[back], down = -sine_[back + 256];
    const int cx = 128 + program.shortAt(WOBBLE, wobbleX_), cy = 128 + program.shortAt(WOBBLE, wobbleY_);
    for (int y = 0; y < BOTTOM; y++) {
        const int from = MIDDLE_X - 128 + program.at(WINDOW_LEFT, BOTTOM - 1 - y) / 14;
        const int to = MIDDLE_X + 128 - program.at(WINDOW_RIGHT, BOTTOM - 1 - y) / 14;
        const int dy = y - MIDDLE_Y;
        for (int x = std::max(from, 0); x < std::min(to, (int)W); x++) {
            const int dx = x - MIDDLE_X;
            const int u = (cx << 16) + dx * across + dy * s, v = (cy << 16) + dx * down + dy * c;
            picture.at(x, y) = film.px[(size_t)(v >> 16 & 255) * 256 + (size_t)(u >> 16 & 255)];
        }
    }
}

void Mine::drawObjects() {
    drawn_.clear();
    for (Object& o : objects)
        if (o.texture >= 0) drawn_.push_back(&o);
    // The order of things at the same distance decides what is hit, so this sorts exactly as the original does.
    auto sort = [&](auto& self, int first, int last) -> void {
        auto z = [&](int i) { return drawn_[(size_t)i]->z; };
        Object* const pivot = drawn_[(size_t)first];
        int i = first, middle = first;
        if (pivot->z <= z(last)) {
            while (i < last && z(i) <= z(i + 1)) i++;
            if (i >= last) return;
        }
        for (; i <= last; i++) middle += z(i) < pivot->z;
        if (first < middle) {
            std::swap(drawn_[(size_t)first], drawn_[(size_t)middle]);
            for (int a = first, b = middle; a < middle; a++) {
                if (z(a) < pivot->z) continue;
                do b++;
                while (z(b) >= pivot->z);
                std::swap(drawn_[(size_t)a], drawn_[(size_t)b]);
            }
            if (first < middle - 1) self(self, first, middle - 1);
        }
        if (middle + 1 < last) self(self, middle + 1, last);
    };
    if (drawn_.size() > 1) sort(sort, 0, (int)drawn_.size() - 1);

    for (size_t i = drawn_.size(); i-- > 0;) {
        Object& o = *drawn_[i];
        const size_t a = (size_t)around(roll + o.orbit);
        const int s = sine_[a], c = sine_[(a + 256) & 1023];
        const int x = low((o.x * c >> 16) - (o.y * s >> 16)), y = low((o.y * c >> 16) + (o.x * s >> 16));
        const int light = o.z < 0xc00 ? 4 : o.z < 0xd00 ? 3 : o.z < 0xe00 ? 2 : o.z < 0xf00 ? 1 : 0;
        // What the sight points at is what changes the colour under it.
        const uint8_t before = picture.at(cursorX, cursorY);
        drawTexture(o.texture, x, y, o.z, around(roll + o.self + o.orbit), &shadow_[(size_t)light * 256]);
        o.aimed = picture.at(cursorX, cursorY) != before;
    }
}

Mine::Object* Mine::target() const {
    for (Object* o : drawn_)
        if (o->motion != Explosion && o->hits && o->aimed) return o;
    return nullptr;
}

bool Mine::onScreen(const Object& o, int& x, int& y) const {
    const size_t a = (size_t)around(roll + o.orbit);
    const int s = sine_[a], c = sine_[a + 256], f = (DEPTH << 16) / (DEPTH + std::max(o.z, 0));
    x = MIDDLE_X + (((o.x * c >> 16) - (o.y * s >> 16)) * f >> 16);
    y = MIDDLE_Y + (((o.y * c >> 16) + (o.x * s >> 16)) * f >> 16);
    return o.z >= 0 && x >= LEFT && x < RIGHT && y >= 0 && y < BOTTOM;
}

void Mine::drawTexture(int texture, int x, int y, int z, int angle, const uint8_t* shadow) {
    if (z < 0) return;
    const Texture& t = textures_[(size_t)texture];
    if (angle) drawTurned(t, x, y, z, angle, shadow);
    else drawUpright(t, x, y, z, shadow);
}

void Mine::drawUpright(const Texture& t, int x, int y, int z, const uint8_t* shadow) {
    const int f = (DEPTH << 16) / (DEPTH + z);
    int left = MIDDLE_X + ((x - t.w / 2) * f >> 16), right = MIDDLE_X + ((x - t.w / 2 + t.w) * f >> 16);
    int top = MIDDLE_Y + ((y - t.h / 2) * f >> 16), bottom = MIDDLE_Y + ((y - t.h / 2 + t.h) * f >> 16);
    int u0 = t.u << 16, v0 = t.v << 16, u1 = (t.u + t.tw) << 16, v1 = (t.v + t.th) << 16;
    if (left > RIGHT || right < LEFT || top > BOTTOM || bottom < 0 || right <= left || bottom <= top) return;
    if (bottom > BOTTOM) {
        v1 = v0 + (BOTTOM - top) * ((v1 - v0) / (bottom - top));
        bottom = BOTTOM;
    }
    if (top < 0) {
        v0 = bottom > 0 ? v1 - bottom * ((v1 - v0) / (bottom - top)) : v1;
        top = 0;
    }
    if (left < LEFT) {
        u0 = u1 - (right - LEFT) * ((u1 - u0) / (right - left));
        left = LEFT;
    }
    if (right > RIGHT && right != left) {
        u1 = u0 + (RIGHT - left) * ((u1 - u0) / (right - left));
        right = RIGHT;
    }
    if (right <= left || bottom <= top) return;
    const int du = (u0 - u1) / (right - left), dv = (v1 - v0) / (bottom - top);
    const Bytes& page = pages_[(size_t)t.page];
    for (int j = top, v = v0; j < bottom; j++, v += dv)
        for (int i = right - 1, u = u1 - 1; i >= left; i--, u += du)
            if (uint8_t p = page[(size_t)(v >> 16 & 255) * 256 + (size_t)(u >> 16 & 255)]; p || !t.keyed)
                picture.at(i, j) = shadow ? shadow[p] : p;
}

void Mine::drawTurned(const Texture& t, int x, int y, int z, int angle, const uint8_t* shadow) {
    struct Corner {
        int x, y, u, v;
    };
    const int f = (DEPTH << 16) / (DEPTH + z), s = sine_[(size_t)angle], c = sine_[(size_t)angle + 256];
    const int x0 = -(t.w / 2), y0 = -(t.h / 2), x1 = x0 + t.w, y1 = y0 + t.h;
    const int u0 = t.u << 16, v0 = t.v << 16, u1 = ((t.u + t.tw) << 16) - 1, v1 = ((t.v + t.th) << 16) - 1;
    std::vector<Corner> p{{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x1, y1, u1, v1}, {x0, y1, u0, v1}}, q;
    for (Corner& k : p) {
        const int px = k.x, py = k.y;
        k.x = MIDDLE_X + ((x + ((px * c - py * s) >> 16)) * f >> 16);
        k.y = MIDDLE_Y + ((y + ((py * c + px * s) >> 16)) * f >> 16);
    }
    // Cuts it at one edge of the window: `inside`, and the place of the cut.
    auto cut = [&](int Corner::*axis, int Corner::*other, auto inside, int at) {
        q.clear();
        for (size_t i = 0; i < p.size(); i++) {
            const Corner &a = p[(i + p.size() - 1) % p.size()], &b = p[i];
            if (inside(a.*axis) != inside(b.*axis)) {
                const int all = b.*axis - a.*axis, part = at - a.*axis;
                Corner n;
                n.*axis = at;
                n.*other = a.*other + (part * 0x10000 / all * (b.*other - a.*other) >> 16);
                n.u = a.u + part * ((b.u - a.u) / all);
                n.v = a.v + part * ((b.v - a.v) / all);
                q.push_back(n);
            }
            if (inside(b.*axis)) q.push_back(b);
        }
        p.swap(q);
    };
    cut(&Corner::x, &Corner::y, [](int v) { return v < RIGHT; }, RIGHT - 1);
    cut(&Corner::x, &Corner::y, [](int v) { return v >= LEFT; }, LEFT);
    cut(&Corner::y, &Corner::x, [](int v) { return v >= 0; }, 0);
    cut(&Corner::y, &Corner::x, [](int v) { return v < BOTTOM; }, BOTTOM - 1);
    if (p.empty()) return;

    // From the top corner down both sides; then the lines between them, from right to left.
    const int n = (int)p.size();
    int start = 0, lowest = 0;
    for (int i = 0; i < n; i++) {
        if (p[(size_t)i].y <= p[(size_t)start].y) start = i;
        lowest = std::max(lowest, p[(size_t)i].y);
    }
    const int top = p[(size_t)start].y, height = lowest - top;
    if (height == 0) return;
    struct Side {
        int x, u, v;
    };
    std::array<Side, BOTTOM + 1> sides[2];
    for (int side = 0; side < 2; side++) {
        const int step = side ? 1 : n - 1;
        int at = start;
        auto after = [&](int i) { return (i + step) % n; };
        while (p[(size_t)after(at)].y == p[(size_t)at].y) at = after(at);
        for (int row = 0; row < height; at = after(at)) {
            const Corner &a = p[(size_t)at], &b = p[(size_t)after(at)];
            const int lines = b.y - a.y;
            if (lines <= 0) return;
            const int dx = side ? (b.x - a.x) * 0x10000 / lines : 65536 / lines * (b.x - a.x);
            const int du = (b.u - a.u) / lines, dv = (b.v - a.v) / lines;
            for (int i = 0; i <= lines && row + i <= height; i++)
                sides[side][(size_t)(row + i)] = {((a.x << 16) + i * dx) >> 16, a.u + i * du, a.v + i * dv};
            row += lines;
        }
    }
    const Bytes& page = pages_[(size_t)t.page];
    for (int row = 0; row <= height; row++) {
        const Side &a = sides[0][(size_t)row], &b = sides[1][(size_t)row];
        const int count = b.x - a.x + 1;
        if (count < 1 || count > W) continue;
        const int du = (int)((int64_t)(a.u - b.u) * (65536 / count) >> 16), dv = (int)((int64_t)(a.v - b.v) * (65536 / count) >> 16);
        for (int i = b.x, u = b.u, v = b.v; i >= a.x; i--, u += du, v += dv)
            if (uint8_t k = page[(size_t)(v >> 16 & 255) * 256 + (size_t)(u >> 16 & 255)]; k || !t.keyed)
                picture.at(i, top + row) = shadow ? shadow[k] : k;
    }
}

// On the easy setting two marks show the angle of the next thing to fit past, red when the craft would hit it.
void Mine::drawHint() {
    int mark = -1, angle = 0;
    auto show = [&](int m, int a) {
        mark = m;
        angle = a;
        return m == MARK_BAD;
    };
    for (size_t i = 0; i < turns.size() && mark < 0; i++) {
        if (film.frame >= turns[i].first) continue;
        for (size_t j = i; j < turns.size() && turns[j].first == turns[i].first; j++) {
            const int a = around(roll - turns[j].angle);
            if (show(dangerous(a) ? MARK_BAD : MARK_GOOD, a)) break;
        }
    }
    auto bar = [&](size_t i) { return i < drawn_.size() && drawn_[i]->type == Bar && drawn_[i]->motion != Explosion; };
    for (size_t i = 0; i < drawn_.size(); i++) {
        if (bar(i))
            for (size_t j = i; bar(j) && drawn_[j]->z == drawn_[i]->z; j++) {
                const int a = around(roll + drawn_[j]->orbit);
                if (show(dangerous(a) || std::abs(drawn_[j]->y) < 51 ? MARK_BAD : MARK_GOOD, a)) break;
            }
        if (mark >= 0) break;
    }
    drawTexture(mark < 0 ? MARK_GOOD : mark, 0, 0, 0x400, angle, nullptr);
}

// ---- what flies about ----

Mine::Object* Mine::freeObject() {
    for (Object& o : objects)
        if (o.texture < 0) return &o;
    return nullptr;
}

Mine::Object* Mine::add(int kind, int x, int y, int angle, int hits) {
    Object* o = freeObject();
    if (!o) return nullptr;
    host.random();  // for how long it lives, which nothing asks for
    o->x = x;
    o->y = y;
    o->z = FAR;
    o->self = 0;
    o->orbit = angle;
    o->type = program.shortAt(KINDS, kind * 3);
    o->motion = (int8_t)program.shortAt(KINDS, kind * 3 + 1);
    o->first = (uint8_t)program.shortAt(KINDS, kind * 3 + 2);
    o->picture = 0;
    o->texture = o->first;
    o->hits = hits;
    return o;
}

void Mine::remove(Object& o) {
    o.type = Free;
    o.motion = Still;
    o.texture = -1;
    forget(o);
}

// The original only looks at as many places as there may be ships now. One that goes while there may be fewer keeps its
// place, and there will be a ship less later on.
void Mine::forget(const Object& o) {
    for (int i = 0; i < ships_; i++)
        if (shipSlots_[(size_t)i] == &o) {
            shipSlots_[(size_t)i] = nullptr;
            return;
        }
}

void Mine::explode(Object& o) {
    o.type = Bar;
    o.motion = Explosion;
    o.burst = 15;
    o.texture = BURSTS;
}

void Mine::release() {
    for (const Trigger& t : triggers_)
        if (t.frame == film.frame) add(t.kind, t.x, t.y, t.angle, t.hits);
}

bool Mine::shipsLeave(int before) const { return next_ < 0 && film.frame >= film.frames - before; }

// For a ship that is gone, or whose place something else has now, the original counts in the place of another number.
void Mine::miscount(int type) {
    switch (type) {
        case Free: debrisLeft_++; break;
        case Bar: debrisRight_++; break;
        case Homing: missileDamage_[0]++; break;
        case DroppedMine: missileDamage_[1]++; break;
        case StillMine: missileDamage_[2]++; break;
        case Ball: missileDamage_[3]++; break;
        case Fan: shipSpeed_++; break;
        default: break;
    }
}

void Mine::spawnShips() {
    if (message_) return;
    if (shipPause_) {
        shipPause_--;
        return;
    }
    if (!ships_ || shipsLeave(75)) return;
    int living[10] = {}, all = 0;
    for (int i = 0; i < ships_; i++)
        if (const Object* o = shipSlots_[(size_t)i]) {
            if (o->isShip()) living[o->type - 1]++;
            else miscount(o->type);
            all++;
        }
    if (all >= ships_) return;
    int kind, tries = 0;
    do kind = host.random() % 10;
    while (wave_[kind] <= living[kind] && ++tries < 10000);
    living[kind]++;
    for (int i = 0; i < 3; i++) host.random();  // a place, which its path does not keep
    shipPause_ = 8;
    Object* o = add(kind, 0, 0, 0, shipHits_[kind / 2]);
    if (!o) return;
    startPath(*o);
    // Ships on the same path go side by side, evenly around the tunnel.
    std::vector<int> others;
    if (living[kind] >= 2)
        for (int i = 0; i < ships_; i++)
            if (const Object* s = shipSlots_[(size_t)i]; s && s->type == o->type && std::abs(s->z - o->z) < 0x200)
                others.push_back(s->base);
    if (others.empty()) {
        o->base = around(host.random());
    } else {
        o->base = around(others[0] + TURN / ships_);
        for (size_t i = 1; i < others.size(); i++)
            if (o->base == others[i - 1]) o->base = around(o->base + TURN / ships_);
    }
    *std::ranges::find(shipSlots_, nullptr) = o;
}

Mine::Point Mine::pathPoint(int type, int n) const {
    const uint32_t p = PATHS[type - 1].at + (uint32_t)n * 12;
    return {program.shortAt(p), program.shortAt(p + 2), program.shortAt(p + 4), program.shortAt(p + 6),
            program.shortAt(p + 8), program.byteAt(p + 10), program.byteAt(p + 11)};
}

int Mine::pathLength(int type) const { return PATHS[type - 1].length; }

void Mine::startPath(Object& o) {
    const Point p = pathPoint(o.type, 0);
    o.x = p.x;
    o.y = p.y;
    o.z = p.z;
    o.self = p.self;
    o.orbit = around(o.base + p.orbit);  // with the base of the ship that was here before, as in the original
    o.picture = p.picture;
    for (Point& q : o.points) q = {o.x, o.y, o.z, o.self, o.orbit, o.picture, q.action};
    o.t = 0;
    o.next = 1;
    o.oldest = 0;
    o.leaving = false;
    o.left = 0;
    host.random();  // which way it turns, which nothing asks for
}

void Mine::moveShip(Object& o) {
    const Point* p[4];
    for (int i = 0; i < 4; i++) p[i] = &o.points[(o.oldest + i) & 3];
    // A uniform cubic B-spline.
    const int t = o.t, t2 = (int)((uint32_t)t * (uint32_t)t >> 16), t3 = (int)((uint32_t)t2 * (uint32_t)t >> 16);
    const int b[4] = {(65536 - 3 * t + 3 * t2 - t3) / 6, (3 * t3 - 6 * t2 + 4 * 65536) / 6,
                      (65536 + 3 * t + 3 * t2 - 3 * t3) / 6, t3 / 6};
    auto curve = [&](int Point::*v) {
        int sum = 0;
        for (int i = 0; i < 4; i++) sum += p[i]->*v * b[i];
        return (int)low(sum >> 16);
    };
    o.x = curve(&Point::x);
    o.y = curve(&Point::y);
    o.z = curve(&Point::z);
    auto between = [&](int Point::*v) {
        int d = p[2]->*v - p[1]->*v;
        if (d > 512) d -= 1024;
        if (d < -512) d += 1024;
        return (int)low(p[1]->*v + (t * d >> 16));
    };
    o.self = between(&Point::self);
    o.orbit = between(&Point::orbit);
    int d = p[2]->picture - p[1]->picture;
    if (std::abs(d) != 32) d = t * d >> 16;
    o.picture = p[1]->picture + d;
    o.t += shipSpeed_;
    if (o.t < 0x10000) return;
    o.t &= 0xffff;
    shipShoots(o, p[2]->action);
    nextPoint(o);
}

void Mine::nextPoint(Object& o) {
    Point& p = o.points[o.oldest];
    if (!o.leaving) {
        const int type = o.type;
        if (o.next == pathLength(type)) remove(o);
        p = pathPoint(type, o.next);
        p.orbit = around(o.base + p.orbit);
        o.next++;
        o.leaving = !ships_ || shipsLeave(45);
    }
    if (o.leaving) {
        if (o.left == 0) {
            p.z = FAR;
            p.picture = 16;
        } else {
            p = o.points[(o.oldest - 1) & 3];
        }
        p.action = 0;
        o.left = (o.left + 1) & 3;
        if (o.left == 0) {
            remove(o);
            return;
        }
    }
    o.oldest = (o.oldest + 1) & 3;
}

void Mine::shipShoots(const Object& ship, int action) {
    if (action < 1 || action > 5) return;
    Object* o = freeObject();
    if (!o) return;
    static constexpr struct {
        Type type;
        int texture;
    } SHOTS[5] = {{Missile, MISSILES}, {Homing, MISSILES}, {DroppedMine, MINES}, {Ball, BALLS}, {Bar, BEAM}};
    o->x = ship.x;
    o->y = ship.y;
    o->z = ship.z;
    o->self = ship.self;
    o->orbit = ship.orbit;
    o->type = SHOTS[action - 1].type;
    o->texture = SHOTS[action - 1].texture;
    o->hits = 1;
    if (o->type != Bar) {
        o->motion = Spinning;
        o->first = o->texture;
        o->picture = 0;
    }
    if (action <= 2) noise(Launch);
}

// The shield keeps the core safe, but not the hull.
void Mine::blast(const Object& o, int harm) {
    constexpr int REACH = 110 * 110;
    const int d = o.x * o.x + o.y * o.y;
    if (shieldState_ == 2 || d >= REACH) return;
    if (!cannotLose) core = std::min(core + harm - harm * d / REACH, damageLimit);
    wobbleX_ = wobbleY_ = 13;
}

void Mine::moveObjects() {
    for (Object& o : objects) {
        auto arrives = [&](int step) {
            o.z = low(o.z - step);
            if (o.z >= 1) return false;
            o.z = 0;
            return true;
        };
        auto bursts = [&](int harm) {
            explode(o);
            noise(Burst);
            blast(o, harm);
        };
        auto closer = [](int& v) { v = v > 0 ? std::max(v - 4, 0) : std::min(v + 4, 0); };
        switch (o.type) {
            case Bar:
                if (!arrives(speed_) || o.motion == Explosion) break;
                if (std::abs(o.y) > 50) {
                    remove(o);
                    break;
                }
                explode(o);
                if (!cannotLose) hull += rollDamage_;
                noise(Collision);
                break;
            case Homing:
                closer(o.x);
                closer(o.y);
                [[fallthrough]];
            case Missile:
                if (arrives(speed_ * 3 >> 2)) bursts(missileDamage_[0]);
                break;
            case DroppedMine:
                o.y = low(o.y + 6);
                if (arrives(speed_ / 2)) bursts(missileDamage_[1]);
                break;
            case StillMine:
                if (arrives(speed_)) bursts(missileDamage_[1]);
                break;
            case Ball:
                if (arrives(speed_ * 3 >> 2)) bursts(missileDamage_[2]);
                break;
            case Fan:
                o.orbit = around(o.orbit + 64);
                if (arrives(speed_ + 32)) {
                    explode(o);
                    if (!cannotLose) hull += rollDamage_;
                    hush(FanNoise);
                    fanOn_ = false;
                    noise(Collision);
                } else if (!fanOn_) {
                    noise(FanNoise, true);
                    fanOn_ = true;
                }
                break;
            default:
                if (o.isShip()) moveShip(o);
                break;
        }
        animate(o);
    }
}

void Mine::animate(Object& o) {
    switch (o.motion) {
        case Turning:
            o.texture = o.first + o.picture;
            break;
        case Explosion:
            o.burst = (o.burst + 2) & 15;
            if (o.burst <= 6) o.texture = BURSTS + o.burst;
            else remove(o);
            break;
        case Spinning:
            o.picture = (o.picture + 1) % 6;
            o.texture = o.first + o.picture;
            break;
        case Gate:  // comes on when it is half way here
            o.picture++;
            if (o.picture == 15) noise(GateOn);
            o.texture = o.first + std::max(o.picture - 15, 0);
            if (o.picture == 20) o.picture--;
            break;
        default:
            break;
    }
}

// ---- the player ----

void Mine::stepShield() {
    if (shieldKey_ && shield) {
        if (shieldState_ > 2) shieldState_--;
        if (!shieldOn_) noise(ShieldHum, true);
        shieldOn_ = true;
        return;
    }
    if (shieldState_ < 4) shieldState_++;
    if (shieldState_ == 4) {
        hush(ShieldHum);
        shieldOn_ = false;
    }
}

void Mine::control() {
    Object* const aimed = target();
    shot_ = pullTrigger(input_.fire);
    shieldKey_ = input_.shield;
    aimedNow_ = aimed;
    hitNow_ = shot_ && aimed;
    if (hitNow_) {
        Object& o = *aimed;
        if (--o.hits > 0) {
            noise(o.type == Bar ? BarHit : OtherHit);
        } else {
            noise(MidAir);
            if (o.type == Bar) {
                for (int side : {debrisLeft_, debrisRight_}) {
                    Object* more = freeObject();
                    if (!more) break;
                    more->x = low(o.x + side);
                    more->y = o.y;
                    more->z = o.z;
                    more->self = o.self;
                    more->orbit = o.orbit;
                    more->hits = 0;
                    explode(*more);
                }
            }
            explode(o);
            forget(o);
        }
    }
    useShield(shieldKey_, input_.fire);
}

void Mine::aim() {
    if (input_.moved) {
        cursorX = input_.x;
        cursorY = input_.y - (Screen::H - H) / 2;
    }
    cursorY = std::clamp(cursorY + input_.along * 8, 5, 135);
    const int margin = cursorY >= 25 ? program.shortAt(SIGHT_MARGIN, cursorY - 25) : 0;
    cursorX = std::clamp(cursorX + input_.across * 8, 45 + margin, 275 - margin);
}

void Mine::steer() {
    if (input_.bankLeft && input_.bankRight) {
        rollSpeed_ = 0;  // holds the craft still, even after a collision
        return;
    }
    if (input_.bankRight) rollSpeed_ = std::max(rollSpeed_ - 8, -32);
    else if (input_.bankLeft) rollSpeed_ = std::min(rollSpeed_ + 8, 32);
    else rollSpeed_ -= rollSpeed_ > 0 ? 8 : rollSpeed_ < 0 ? -8 : 0;
    roll = around(roll + rollSpeed_ + program.shortAt(kicks_, kick_));
}

// The craft is wide: it only fits past a bar that lies nearly level to it.
bool Mine::dangerous(int angle) const {
    const int half = angle % 512;
    return half > fits_ && half < 512 - fits_;
}

void Mine::bump(int angle, int harm) {
    const bool full = std::abs(angle % 512 - 256) <= badly_;
    if (!full && angle % 512 == 256) kicks_ = host.random() & 1 ? KICKS_LEFT : KICKS_RIGHT;
    else kicks_ = angle % 512 < 256 ? KICKS_LEFT : KICKS_RIGHT;
    kick_ = full ? 8 : 4;
    if (!cannotLose) hull += full ? harm : harm / 2;
    noise(Collision);
}

void Mine::checkBars() {
    if (kick_) kick_--;
    for (const Object* o : drawn_) {
        if (o->type != Bar || o->motion == Explosion || o->z > 128) continue;
        const int a = around(roll + o->orbit);
        if (!dangerous(a)) continue;
        bump(a, o->texture == BEAM ? missileDamage_[3] : rollDamage_);
        return;
    }
}

void Mine::checkTurns() {
    for (Turn& t : turns) {
        if (film.frame < t.first || film.frame > t.last) continue;
        const int a = around(roll - t.angle);
        if (dangerous(a)) bump(a, rollDamage_);
        t.last = t.first;
        return;
    }
}

// ---- the cockpit ----

void Mine::updateCockpit() {
    if (flash_) {
        flash_ = flash_ < FLASH + 3 ? flash_ + 1 : 0;
    } else if (hitNow_) {
        flash_ = FLASH;
        flashX_ = cursorX - 12;
        flashY_ = cursorY - 9;
    }
    cockpitNow_ = COCKPIT;
    if (shot_) {
        int r = host.random() % 5;
        if (r) r = host.random() % 5;
        cockpitNow_ = COCKPIT_LIT + r;
        noise(Weapon);
    }
    if ((26 * hull / damageLimit > 18 || 11 * core / damageLimit > 7) && !alarmOn_) {
        noise(Alarm, true);
        alarmOn_ = true;
    }
    for (int i : {1, 0})
        if ((i ? hull : core) >= damageLimit) {
            dead_ = true;
            death_ = i;
        }
}

void Mine::drawCockpit() {
    auto clip = [&](int left, int top, int right, int bottom) {
        picture.left = left;
        picture.top = std::max(top, 0);
        picture.right = right;
        picture.bottom = bottom;
    };
    clip(32, 0, 288, H - 1);
    if (flash_) picture.draw(sprites_[(size_t)flash_], flashX_, flashY_);
    picture.drawCentred(sprites_[aimedNow_ ? SIGHT_ON : SIGHT], cursorX, cursorY);
    clip(18, 0, 299, 140);
    picture.draw(sprites_[(size_t)cockpitNow_], 0, 0);
    picture.noClip();

    // Pictures of which only the lower part shows, as high as the value.
    auto column = [&](int sprite, int x, int y, int bottom, int height) {
        clip(0, bottom - height, W - 1, bottom);
        picture.draw(sprites_[(size_t)sprite], x, y);
        picture.noClip();
    };
    picture.draw(sprites_[CRAFT], 17, 114);
    if (hull) column(HULL, 17, 114, 140, 26 * hull / damageLimit);
    if (core) column(CORE, 17, 114, 133, 11 * core / damageLimit);
    picture.draw(sprites_[HEAT_EMPTY], 303, 45);
    column(HEAT, 303, 45, 71, 26 * heat / std::max(heatMax, 1));

    picture.draw(sprites_[(size_t)(RADAR + sweep_)], 269, 3);
    sweep_ = (sweep_ + 1) % 17;
    if (sweep_ == 0) yellowSeen_ = redSeen_ = false;
    const int reach = program.shortAt(RADAR_REACH, sweep_), left = 25 * sequencesLeft / sequencesAll;
    clip(0, 3, W - 1, 28);
    auto dot = [&](int& shows, bool& seen, int distance, int sprite) {
        if (!shows && !seen && reach > distance) {
            shows = 7;
            seen = true;
        }
        if (!shows) return;
        picture.drawShaded(sprites_[(size_t)sprite], 291, 27 - distance, shade, std::min(shows / 2 + 1, 4));
        shows--;
    };
    dot(dotYellow_, yellowSeen_, left, DOT_YELLOW);
    dot(dotRed_, redSeen_, 0, DOT_RED);
    picture.noClip();

    picture.draw(sprites_[SHIELD_EMPTY], 4, 115);
    column(SHIELD, 4, 115, 141, 26 * shield / std::max(shieldMax, 1));
    picture.draw(sprites_[shieldState_ == 2 ? LAMP_ON : LAMP], 127, 137);
}

std::string Mine::state() const {
    return "hull " + std::to_string(hull) + ", core " + std::to_string(core) + " of " + std::to_string(damageLimit);
}
