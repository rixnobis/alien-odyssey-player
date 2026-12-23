// The words that the makers of the game typed to test it, and the clock. Both run even while everything else is paused.
#include <algorithm>
#include <array>
#include <string>

#include "makers.h"
#include "player.h"
#include "weapons.h"
#include "world.h"

namespace foot {

namespace {

// The words are only in the program, with their letters mixed up: for each word eight bytes say which of the last eight
// letters is to be compared with which of its own.
constexpr uint32_t FIRST_WORD = 0xb15d1, WORDS = 0xbb156, ORDERS = 0xbb1a1, LETTERS = 0xbb17e;
constexpr int FIRST_KEY = 0x10, KEYBOARD = 0x23, WORD_COUNT = 9, LONG = 8;
constexpr int SOUND = 0x66;
constexpr int BEST_WEAPON = 5;

class Cheats : public Actor {
  public:
    explicit Cheats(World& w) : Actor(w, CHEATS, 0) {}
    void run() override;

  private:
    std::array<bool, KEYBOARD> down_{};
    std::array<uint8_t, LONG> last_{};  // the letters that were typed last
    void listen();
    int word() const;  // that was just finished, or -1
    void done(int word);
    void understood() {
        world.sound(SOUND);
        last_[0] = 0;
    }
};

void Cheats::listen() {
    for (int i = 0; i < KEYBOARD; i++) {
        const bool now = world.typed(FIRST_KEY + i);
        const uint8_t letter = world.program.byteAt(LETTERS + (uint32_t)i);
        if (now && !down_[(size_t)i] && letter > 0 && letter < 0xfd) {
            std::shift_left(last_.begin(), last_.end(), 1);
            last_.back() = letter;
        }
        down_[(size_t)i] = now;
    }
}

int Cheats::word() const {
    const Program& p = world.program;
    for (int n = 0; n < WORD_COUNT; n++) {
        std::string typed;
        for (int i = 0; i < LONG; i++)
            typed += (char)last_[p.byteAt(ORDERS + (uint32_t)(n * LONG + i)) % LONG];
        if (typed == p.text((uint32_t)p.at(WORDS, n))) return n;
    }
    return -1;
}

void Cheats::done(int word) {
    Player& p = world.player;
    if (word == 0) world.unhurt = !world.unhurt;
    if (word == 1) p.items |= SLIME_COAT - 1;
    if (word == 2) world.healed = true;
    if (word == 3) setWeapon(world, BEST_WEAPON);
    if (word == 4) p.items ^= SLIME_COAT;
    if (word == 5) world.mildFilms = !world.mildFilms;
    if (word == 6 && world.level.name != Level::Commbunk) levelWon(world);
    if (word == 7) world.paused = !world.paused;
}

void Cheats::run() {
    listen();
    if (!world.cheats) {
        if (std::string(last_.begin(), last_.end()) != world.program.text(FIRST_WORD)) return;
        world.cheats = true;
        understood();
    }
    if (const int n = word(); n >= 0) {
        understood();
        done(n);
    }
}

class Clock : public Actor {
  public:
    explicit Clock(World& w) : Actor(w, CLOCK, 0) {}
    void run() override { world.clock++; }
};

}  // namespace

void makeCheats(World& w) { w.add<Cheats>(); }
void makeClock(World& w) { w.add<Clock>(); }

}  // namespace foot
