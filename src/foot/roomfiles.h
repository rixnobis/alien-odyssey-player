// The pictures of a room, GRAPHICS/LEVEL/ROOMDATA/Rn.DAT: up to eight fixed views, each with its depth, two maps of the
// floor seen from above, and pieces of picture that move.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "../data.h"
#include "../picture.h"
#include "render.h"

namespace foot {

// A packed block, "SRJ". Gives back nothing when it is not one.
Bytes unpack(const uint8_t* p, size_t n);

class RoomFiles {
  public:
    static constexpr int VIEWS = 8, SLOTS = 10;  // slots 0-4 are parts that objects move, 5-9 the ones that loop

    // False when there is no such file. Throws std::runtime_error when it is not a room.
    bool load(const GameData& d, const std::string& level, int room, bool second);

    // The floor. Outside of the map there is colour 0.
    void cell(Fix x, Fix z, int& cx, int& cz) const;
    int colourOfCell(int cx, int cz) const;
    void placeOfCell(int cx, int cz, Fix& x, Fix& z) const;  // back again
    int colour(Fix x, Fix z) const;
    int viewsFor(Fix x, Fix z) const;  // a bit for each view that can show this place

    Bytes palette;  // 256 colours, 8 bits; only the upper half is used
    std::array<Camera, VIEWS> cameras;

    // The moving parts: which picture of each is on, or -1 for none.
    int frame[SLOTS];
    void resetParts();             // none of them, as when a room is entered
    void startLoops();             // the ones that loop
    int slotOfKind(int kind) const;  // or -1
    int frames(int slot) const;      // how many pictures it has, 0 when it is not there
    int framesOfDoor(int slot) const;  // the same, but 1 when it is not there

    void setView(int view);  // unpacks what this view needs
    void draw(Canvas& picture, std::vector<uint16_t>& depth);  // the view with its parts; moves the loops on

  private:
    struct Part {
        Bytes packed;
        int kind = 0, frames = 0;
    };
    int width_ = 0, height_ = 0;
    Fix x0_ = 0, z0_ = 0, scaleX_ = 0, scaleZ_ = 0;
    Bytes floor_, views_;
    std::array<Bytes, VIEWS> pictures_, depths_;  // packed
    std::array<std::array<Part, SLOTS>, VIEWS> parts_;
    int timer_[SLOTS];

    Bytes picture_, depth_;  // of the view that is on
    std::array<Bytes, SLOTS> open_;
    void paste(const Bytes& part, int frame, Canvas& picture, std::vector<uint16_t>& depth) const;
};

}  // namespace foot
