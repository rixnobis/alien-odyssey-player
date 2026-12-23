// The small pictures and the letters that lie over everything on foot. The program gives each a number of its own, and
// its tables use these numbers.
#pragma once
#include <array>
#include <string>

#include "../picture.h"
#include "../program.h"

namespace foot {

class Sprites {
  public:
    static constexpr int COUNT = 0x27b;
    // Puts the sprites of a file at the numbers from `first` on. Throws std::runtime_error when the file is missing.
    void load(const GameData& d, const std::string& name, int first);
    const Sprite& at(int number) const { return all_[(size_t)(number < 0 || number >= COUNT ? COUNT : number)]; }

  private:
    std::array<Sprite, COUNT + 1> all_;  // the last one stays empty
};

// Which sprite each character is, how wide a space is and how high a line, as a list in the program.
enum class Letters : uint32_t { Big = 0xc5f58, Terminal = 0xc6158 };

enum class Put { Left, Centre, Middle };  // Middle: centred both ways

// Writes in the colours of the letters, or all in one. Lines that get too long are broken as the original does it.
struct Writer {
    const Sprites& sprites;
    const Program& program;
    Letters letters = Letters::Big;

    void write(Canvas& c, const std::string& text, int x, int y, Put put, int colour = -1) const;

  private:
    const Sprite& letter(uint8_t ch) const { return sprites.at(sign(ch)); }
    int sign(uint8_t ch) const { return program.shortAt((uint32_t)letters, ch); }
    int startOfLine(const Canvas& c, const char* text, int x) const;
    void toMiddle(const Canvas& c, const std::string& text, int& x, int& y) const;
};

// The nearest of the first 128 colours; the first one of those that are as near. The colours have 8 bits.
uint8_t nearestOf128(const uint8_t* colours, int r, int g, int b);

}  // namespace foot
