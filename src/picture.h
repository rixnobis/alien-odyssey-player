// The 320x200 screen, and drawing as the game's sections do it.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "data.h"

using Palette = std::array<uint8_t, 768>;  // 256 RGB triplets, 6 bits each as on the VGA

struct Screen {
    static constexpr int W = 320, H = 200;
    std::array<uint8_t, W * H> px{};
    Palette dac{};
};

struct Sprite {
    int w = 0, h = 0;
    std::vector<uint8_t> px;  // colour 0 is transparent
};

// Sprite files: u32 count, a u32 offset for each, then {u32 width, u32 height, pixels}.
bool loadSprites(const GameData& d, const std::string& name, std::vector<Sprite>& out);

// An IFF picture of the kind "PBM ", which fills the screen.
void readLbm(const Bytes& file, struct Canvas& picture, Palette& colours);

// What a colour turns into over another one, in five strengths from 0 (not there) to 4 (solid).
class Shade {
  public:
    static constexpr int SOLID = 4;
    bool load(const GameData& d, const std::string& name);
    uint8_t at(int level, uint8_t under, uint8_t over) const {
        return table_[(size_t)level << 16 | (size_t)under << 8 | over];
    }

  private:
    Bytes table_ = Bytes(5 << 16);
};

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool has(int px, int py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }  // edges as in the game
};

struct Canvas {
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    // Nothing is drawn outside of this; both ends belong to it.
    int left = 0, top = 0, right = 0, bottom = 0;

    void resize(int width, int height);
    void noClip();
    bool inside(int x, int y) const { return x >= left && x <= right && y >= top && y <= bottom; }
    uint8_t& at(int x, int y) { return px[(size_t)y * w + x]; }

    void draw(const Sprite& s, int x, int y);
    void drawCentred(const Sprite& s, int x, int y) { draw(s, x - s.w / 2, y - s.h / 2); }
    void drawShaded(const Sprite& s, int x, int y, const Shade& shade, int level);
    // `scale` is 16.16, x and y are the middle. The rectangle it covers comes back in `where`.
    void drawScaled(const Sprite& s, int x, int y, int scale, const Shade& shade, int level, Rect* where = nullptr);
    void drawFlat(const Sprite& s, int x, int y, uint8_t colour);  // all in one colour
    void drawFlat(const Sprite& s, int x, int y, uint8_t colour, const Shade& shade, int level);
};

uint8_t nearestColour(const Palette& p, int r, int g, int b);

// Walks a palette to another one in eight steps.
class Fader {
  public:
    void start(const Palette& from, const Palette& to);
    bool step(Palette& now);  // false when there is nothing left to do

  private:
    std::array<int, 768> value_{}, delta_{};
    int left_ = 0;
};

// The font: which sprite a character is, how wide a space and how high a line is.
struct Font {
    std::vector<Sprite> glyphs;
    std::array<uint8_t, 256> map{};
    int space = 4, line = 22;

    const Sprite* glyph(char c) const;
    int width(std::string_view s) const;
    // Breaks it into lines no wider than `room`.
    std::vector<std::string_view> wrap(std::string_view s, int room) const;
};

enum class Align { Left, Centre, Middle };  // Middle: centred both ways

// Text in one colour, as strong as `level`; lines break where they would leave the canvas.
void drawText(Canvas& c, const Font& f, std::string_view text, int x, int y, Align align, uint8_t colour,
              const Shade& shade, int level);
