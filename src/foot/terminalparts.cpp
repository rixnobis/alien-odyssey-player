// What the buttons and pictures on the pages of the terminals look like.
#include "terminals.h"

namespace foot {

namespace {

// The lists of the pages name a function of the original for each button; these are the ones that need more than a line
// in the tables below.
enum Look : uint32_t {
    PLAYER_IS_HERE = 0x44323, LAMP = 0x484b4, CAMERA = 0x4458c, BEAM_MOVES = 0x458b4, SLAVE_WORKS = 0x4621b,
    TABLE_LIT = 0x46edb, GATE_SWITCH = 0x43db2
};
enum Draw : uint32_t {
    NOTHING = 0x4898a, EXIT = 0x43a7b, MAP = 0x441ee, ON_THE_MAP = 0x44272, BEAM = 0x45905, UPGRADE = 0x45d41,
    MATERIALS = 0x46593, SHELL = 0x4661b, EXCHANGERS = 0x466a3, REACTOR = 0x46892, ALL_DESTROYED = 0x468e3,
    REACTOR_GAUGE = 0x4696c, PIPES_GAUGE = 0x46b50, PIPES = 0x46c4d, TABLE_BUTTON = 0x46eff, MIXTURE = 0x46f68,
    ELEMENT = 0x4708b, ELEMENTS = 0x47560, CODE = 0x47945, FAN_STATE = 0x482b1, REACTOR_STATE = 0x483be
};

struct Plain {  // one sprite, and another one when the pointer is on it
    uint32_t look;
    int sprite, under;
};
constexpr Plain PLAIN[] = {
    {0x48412, 0x13d, 0x13e}, {0x48448, 0x13f, 0x140}, {0x4847e, 0x142, 0x143}, {0x4850d, 0x14f, 0x150},
    {0x48543, 0x151, 0x152}, {0x48579, 0x153, 0x154}, {0x485af, 0x155, 0x156}, {0x447c8, 0x168, 0x169},
    {0x452dd, 0x183, 0x184}, {0x45ea9, 0x194, 0x195}, {0x477cb, 0x21e, 0x21f}, {0x47801, 0x20a, 0x20d},
    {0x47837, 0x210, 0x213}, {0x4786d, 0x20b, 0x20e}, {0x478a3, 0x211, 0x214}, {0x478d9, 0x20c, 0x20f},
    {0x4790f, 0x212, 0x215},
};
struct Switch {  // four sprites: two for each state
    uint32_t look;
    int first;
};
constexpr Switch SWITCHES[] = {
    {0x44676, 0x163}, {0x44963, 0x16e}, {0x44baf, 0x174}, {0x44e23, 0x179}, {0x4547f, 0x186},
    {0x46123, 0x198}, {0x4635a, 0x1a4}, {0x46e6a, 0x1bf}, {0x47e2d, 0x223}, {0x48091, 0x22a},
};

struct Caption {  // a button with a word on it
    uint32_t draw, text;
};
constexpr Caption CAPTIONS[] = {
    {0x43b31, 0xb2208}, {0x43be4, 0xb220d}, {0x43c71, 0xb221a}, {0x43ee8, 0xb2256}, {0x443f3, 0xb2260},
    {0x448a1, 0xb22b5}, {0x44aed, 0xb22f5}, {0x44d61, 0xb2319}, {0x44f86, 0xb235f}, {0x4505f, 0xb2385},
    {0x45138, 0xb23ab}, {0x453bd, 0xb2408}, {0x456c3, 0xb244a}, {0x4597f, 0xb24a3}, {0x45fd2, 0xb24bc},
    {0x460db, 0xb24c9}, {0x46312, 0xb24f9}, {0x4654b, 0xb253d}, {0x4684a, 0xb2583}, {0x46b08, 0xb25a9},
    {0x46e22, 0xb25b6}, {0x47518, 0xb25ec}, {0x47783, 0xb25fa}, {0x47d6e, 0xb2608}, {0x47fcf, 0xb2630},
    {0x48269, 0xb263d}, {0x48376, 0xb2648},
};
struct State {  // a switch with its state in words beside it
    uint32_t draw;
    int first, word, otherWord, x, y;
};
constexpr State STATES[] = {
    {0x445fc, 0x165, 5, 6, -40, 10}, {0x448e9, 0x16e, 0, 1, -47, 10}, {0x44b35, 0x174, 7, 1, -47, 10},
    {0x44da9, 0x179, 10, 5, -40, 10}, {0x45405, 0x186, 6, 5, -40, 10}, {0x47db6, 0x223, 10, 5, 0, -38},
    {0x48017, 0x22a, 10, 5, -40, 10},
};
constexpr uint32_t GATE = 0x43d3b;  // the same with its words to the right

constexpr uint32_t WORDS = 0xc5e25;  // a list of texts
constexpr int ON = 8, OFF = 9;
constexpr uint32_t EXIT_TEXT = 0xb21fd, MATERIALS_TEXT = 0xb254c, SHELL_TEXT = 0xb2556, EXCHANGERS_TEXT = 0xb255c,
                   NORMAL_TEXT = 0xb2592, DANGER_TEXT = 0xb2599, CRITICAL_TEXT = 0xb25a0;
constexpr uint32_t ELEMENT_TEXTS[6] = {0xb25da, 0xb25dd, 0xb25e0, 0xb25e3, 0xb25e6, 0xb25e9};
constexpr uint32_t PIPE_AT = 0xbddcc;  // two i16 for each

constexpr int WINDOW_LEFT = 123, WINDOW_TOP = 71, WINDOW_RIGHT = 246, WINDOW_BOTTOM = 141;
constexpr size_t MAP_BUTTON = 7, SLUG_BUTTON = 6, SLAVE_SWITCH = 4;

int counted(int bits) {
    int n = 0;
    for (; bits; bits &= bits - 1) n++;
    return n;
}

}  // namespace

// ---- before it is drawn ----

void Terminals::look(Button& b, bool under) {
    for (const Plain& p : PLAIN)
        if (p.look == b.look) b.sprite = under ? p.under : p.sprite;
    for (const Switch& s : SWITCHES)
        if (s.look == b.look) b.sprite = s.first + (b.sprite - s.first >= 2 ? 2 : 0) + under;
    switch (b.look) {
        case GATE_SWITCH:
            b.sprite = (b.sprite == 0x14a || b.sprite == 0x14d ? 0x14a : 0x149) + (under ? 3 : 0);
            break;
        case PLAYER_IS_HERE: {
            if (!here(b)) {
                b.flags |= SHOWN;
                break;
            }
            // This room has three such places, which share one clock.
            const bool many = world_.level.name != Level::Commbunk && world_.roomNumber == 21;
            here_--;
            if (here_ < (many ? 3 : 1)) b.flags ^= SHOWN;
            if (here_ == 0) here_ = many ? 24 : 8;
            break;
        }
        case LAMP:
            if (--blink_ == -1) {
                blink_ = 5;
                b.flags ^= SHOWN;
            }
            break;
        case CAMERA:
            if (controls_.alarm() == Controls::AlarmBroken) {
                b.sprite = 0x15e;
            } else if (--camera_ == 0) {
                camera_ = 2;
                if (++b.sprite > 0x162) b.sprite = 0x15e;
            }
            break;
        case BEAM_MOVES:
            if (!controls_.crystalBroken() && !controls_.beamOff() && ++b.sprite > 0x192) b.sprite = 0x18e;
            break;
        case SLAVE_WORKS: {
            const int s = button(SLAVE_SWITCH).sprite;
            if ((s == 0x198 || s == 0x199) && ++b.sprite > 0x1a1) b.sprite = 0x19c;
            break;
        }
        case TABLE_LIT:
            tableLit_ = under;
            break;
        default:
            break;
    }
}

// ---- drawing ----

void Terminals::drawButton(Button& b) {
    Canvas& c = canvas();
    const Sprite& s = sprites_.at(b.sprite);
    auto word = [&](int n) { return (uint32_t)program_.at(WORDS, n); };
    for (const Caption& k : CAPTIONS)
        if (k.draw == b.draw) {
            c.draw(s, b.x, b.y);
            return write(k.text, b.x + 83, b.y + 4, Put::Centre);
        }
    for (const State& k : STATES)
        if (k.draw == b.draw) {
            c.draw(s, b.x, b.y);
            word_ = b.sprite == k.first || b.sprite == k.first + 1 ? k.word : k.otherWord;
            return write(word(word_), b.x + k.x, b.y + k.y, Put::Centre);
        }
    switch (b.draw) {
        case NOTHING:
            break;
        case EXIT:
            c.draw(s, b.x, b.y);
            write(EXIT_TEXT, b.x + 11, b.y + 14, Put::Centre);
            break;
        case GATE:
            c.draw(s, b.x, b.y);
            word_ = b.sprite == 0x149 || b.sprite == 0x14c ? 5 : 6;
            write(word(word_), b.x + 60, b.y + 10, Put::Left);
            break;
        case MAP:
            drawOnMap(b.sprite, WINDOW_LEFT - b.x, WINDOW_TOP - b.y);
            break;
        case ON_THE_MAP: {
            const Button& map = button(MAP_BUTTON);
            drawOnMap(b.sprite, WINDOW_LEFT - map.x + b.x, WINDOW_TOP - map.y + b.y);
            break;
        }
        case BEAM:
            c.draw(s, b.x, b.y);
            word_ = controls_.beamOff() ? OFF : ON;
            write(word(word_), b.x + 95, b.y + 60, Put::Centre);
            break;
        case UPGRADE:
            drawUpgrade(b);
            break;
        case MATERIALS:
            drawFurnace(b, 0);
            break;
        case SHELL:
            drawFurnace(b, 1);
            break;
        case EXCHANGERS: {
            Button& slug = button(SLUG_BUTTON);
            slug.flags = furnace_[2] ? slug.flags | BUTTON | SHOWN : slug.flags & ~(BUTTON | SHOWN);
            drawFurnace(b, 2);
            break;
        }
        case REACTOR:
            c.draw(s, b.x, b.y);
            if (++b.sprite > 0x1b1) b.sprite = 0x1ad;
            break;
        case ALL_DESTROYED:
            if (counted(regulators_) != 8) break;
            if (pipes_ & 8) c.draw(s, b.x, b.y);
            if (--pipes_ < 0) pipes_ = 15;
            break;
        case REACTOR_GAUGE:
            gauge(b, 109, Put::Left);
            break;
        case PIPES_GAUGE:
            gauge(b, 186, Put::Centre);
            break;
        case PIPES:
            for (int i = 0; i < 8; i++)
                if (!(regulators_ >> i & 1) || pipes_ & 8)
                    c.draw(sprites_.at(0x1b6 + i), program_.shortAt(PIPE_AT, i * 2), program_.shortAt(PIPE_AT, i * 2 + 1));
            if (--pipes_ < 0) pipes_ = 15;
            break;
        case TABLE_BUTTON:
            c.draw(s, b.x, b.y);
            if (tableLit_) c.draw(sprites_.at(0x1c3), b.x, b.y);
            if (++b.sprite > 0x1d3) b.sprite = 0x1c4;
            break;
        case MIXTURE:
            drawMix(b);
            break;
        case ELEMENT:
            drawElement(b);
            break;
        case ELEMENTS:
            c.draw(s, b.x, b.y);
            if (++b.sprite > 0x208) b.sprite = 0x1f9;
            for (int i = 0; i < 6; i++) write(ELEMENT_TEXTS[i], b.x - 55, b.y + 1 + i * 15, Put::Centre);
            break;
        case CODE:
            for (int i = 0; i < 3; i++) c.drawCentred(sprites_.at(0xee + code_[(size_t)i]), 158 + i * 26, 112);
            break;
        case FAN_STATE:
            c.draw(s, b.x, b.y);
            write(word(word_), b.x + 88, b.y + 76, Put::Centre);
            break;
        case REACTOR_STATE:
            c.draw(s, b.x, b.y);
            write(word(word_), b.x + 85, b.y + 78, Put::Centre);
            break;
        default:
            if (b.sprite) c.draw(s, b.x, b.y);
            break;
    }
}

void Terminals::drawOnMap(int sprite, int x, int y) {
    if (!sprite) return;
    Canvas& c = canvas();
    c.left = WINDOW_LEFT;
    c.right = WINDOW_RIGHT;
    c.top = WINDOW_TOP;
    c.bottom = WINDOW_BOTTOM;
    c.draw(sprites_.at(sprite), x, y);
    c.noClip();
}

// How many of the eight regulators are gone.
void Terminals::gauge(const Button& b, int textX, Put put) {
    const int n = counted(regulators_);
    canvas().left = b.x;
    canvas().right = b.x + n * 92 / 8;
    canvas().draw(sprites_.at(b.sprite), b.x, b.y);
    canvas().noClip();
    write(n < 3 ? NORMAL_TEXT : n < 8 ? DANGER_TEXT : CRITICAL_TEXT, textX, 140, put);
}

// A column that grows from below, and what is said when it has done so.
void Terminals::drawUpgrade(const Button& b) {
    const Sprite& s = sprites_.at(b.sprite);
    const bool grows = upgradeShown_ / 12 < upgrade_;
    const int high = grows ? s.h * upgradeShown_ / 48 : upgrade_ * s.h / 4;
    upgradeShown_ += grows;
    canvas().bottom = b.y + s.h - 1;
    canvas().top = canvas().bottom - high;
    canvas().draw(s, b.x, b.y);
    canvas().noClip();
    if (upgradeShown_ / 12 != upgrade_ || upgrade_ == upgradeSaid_) return;
    const int room = world_.roomNumber;
    const int line = room == 19 ? 0x93 : room == 22 ? 0xa2 : room == 50 ? 0x9c : room == 75 ? 0x9e : 0;
    if (!line) return;
    upgradeSaid_ = upgrade_;
    world_.sound(line);
}

// Its three parts blink one after the other.
void Terminals::drawFurnace(const Button& b, size_t phase) {
    constexpr uint32_t TEXTS[3] = {MATERIALS_TEXT, SHELL_TEXT, EXCHANGERS_TEXT};
    int& left = furnace_[phase];
    int& next = furnace_[(phase + 1) % 3];
    if (left == 0) return;
    if (left == 64) {
        left = 63;
        return;
    }
    if (!(left & 8)) canvas().draw(sprites_.at(b.sprite), b.x, b.y);
    if (--left == 0 && next == 0) next = phase == 2 ? 63 : 64;
    write(TEXTS[phase], 106, 138, Put::Left);
}

void Terminals::drawElement(Button& b) {
    constexpr int PICTURES = 5, FIRST = 0x1d9;
    constexpr int TEXT_X[6] = {-16, -16, -16, 40, 45, 50};
    const int n = (b.sprite - FIRST) / PICTURES;
    if (n < 0 || n >= 6) return;
    if (elements_ >> n & 1) {
        canvas().draw(sprites_.at(b.sprite), b.x, b.y);
        if (++b.sprite == FIRST + (n + 1) * PICTURES) b.sprite -= PICTURES;
    }
    write(ELEMENT_TEXTS[n], b.x + TEXT_X[n], b.y - 3, Put::Centre);
}

}  // namespace foot
