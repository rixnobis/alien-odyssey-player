// The game's videos, *.BRP: "BRPP", u32 streams, u32 buffer size; for each stream {fourcc, u32 id, u32 length in ms,
// u32, u32 size of what follows}; then blocks {i32 stream (-1 at the end), u32 time in ms, u32 size}.
//   BVID  the pictures; the extra part is {u32 frames, width, height, 8}
//   MASK  where the targets are, for each picture (see Mask)
//   BASF  sound: {u32 frames, u32 32, u32 0, u16 rate, u16 65535, u32 flags}, then frames of 2 x 17 bytes
#pragma once
#include <memory>

#include "data.h"
#include "picture.h"

// The shapes a shot can hit on one picture. Shapes carry a number; what it stands for is up to the section.
class Mask {
  public:
    struct Shape {
        int kind, x, y, w, h;  // w is a multiple of 8
        const uint8_t* bits;   // lowest bit leftmost
        bool has(int px, int py) const {
            if (px < x || py < y || px >= x + w || py >= y + h) return false;
            int i = (py - y) * w + (px - x);
            return bits[i >> 3] >> ((px - x) & 7) & 1;
        }
    };
    std::vector<Shape> shapes;
    void read(const uint8_t* p, size_t n);
    int at(int x, int y) const;  // the kind of the last shape there, or -1
};

// The 4 bit sound of the game, in blocks of 32 samples for each channel. `history` has the last two samples of each
// channel and goes on from call to call; a sound starts with zeros.
void unpackSound(const uint8_t* p, size_t blocks, int channels, int (&history)[2][2], std::vector<int16_t>& out);

class Film {
  public:
    // `swapHalves`: every new palette goes into the half of the palette that the pictures before it do not use. Colour
    // SPARE is in neither of them, and white.
    static constexpr uint8_t SPARE = 128;
    bool open(const GameData& d, const std::string& name, bool swapHalves = false);
    void close();
    bool isOpen() const { return !file_.empty(); }
    // Before the first picture: goes on from what another film left. The colours have 8 bits; `half` is added to the
    // number of each colour.
    void follow(const std::vector<uint8_t>& picture, const Palette& colours8, uint8_t half);
    uint8_t half() const { return base_; }

    // Goes to the next picture. False at the end.
    bool next();
    uint32_t time() const { return time_; }          // of this picture
    uint32_t nextTime() const { return nextTime_; }  // of the picture next() would show, or the end of the film
    uint32_t length() const { return length_; }
    bool hasPictures() const { return pictures_; }
    bool atEnd() const { return !more_; }  // there is no picture after this one

    int frame = -1, frames = 0, w = 0, h = 0;
    std::vector<uint8_t> px;
    Palette palette{};
    Palette palette8{};  // the same with all 8 bits
    bool newPalette = false;
    Mask mask;
    std::vector<int16_t> sound;  // what came with this picture, in stereo
    int rate = 22050;

  private:
    struct Block {
        size_t at, size;
        uint32_t time;
    };
    Bytes file_;
    std::vector<Block> video_, masks_, sounds_;
    size_t videoAt_ = 0, maskAt_ = 0, soundAt_ = 0;
    uint32_t length_ = 0, time_ = 0, nextTime_ = 0;
    uint8_t base_ = 0;  // added to every colour
    bool swap_ = false;
    int palettes_ = 0;
    bool pictures_ = false, more_ = false;
    int history_[2][2] = {};

    void peek();
    bool decode(const Block& b);
    void decodeRuns(const uint8_t* p, const uint8_t* end);
    void decodeTiles(const uint8_t* p, const uint8_t* end, bool whole);
    bool decodeMoves(const uint8_t* p, const uint8_t* end);
    void decodeSound(const Block& b);
};
