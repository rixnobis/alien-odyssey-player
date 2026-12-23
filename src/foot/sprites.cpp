#include "sprites.h"

#include <algorithm>
#include <stdexcept>

namespace foot {

// u32 count, a u32 offset for each, then {u32 width, u32 height, pixels}. Some files end with entries that are not
// whole; the program never draws them, and here they stay empty.
void Sprites::load(const GameData& d, const std::string& name, int first) {
    Bytes b;
    if (!d.load(name, b)) throw std::runtime_error("Missing: " + name);
    const size_t count = u32at(b, 0), base = (count + 1) * 4;
    for (size_t i = 0; i < count && first + i < (size_t)COUNT; i++) {
        const size_t o = base + u32at(b, 4 + i * 4);
        const uint32_t w = u32at(b, o), h = u32at(b, o + 4);
        Sprite& s = all_[(size_t)first + i];
        s = {};
        if (w > 1024 || h > 1024 || o + 8 + (size_t)w * h > b.size()) continue;
        s.w = (int)w;
        s.h = (int)h;
        s.px.assign(b.begin() + (long)(o + 8), b.begin() + (long)(o + 8 + (size_t)w * h));
    }
}

// Where a line has to start to have its middle at `x`. It ends where it would not fit on the screen any more.
int Writer::startOfLine(const Canvas& c, const char* text, int x) const {
    int width = 0, widest = 0;
    for (;; text++) {
        const uint8_t ch = (uint8_t)*text;
        if (ch == 0) {
            widest = width;
            break;
        }
        if (ch > ' ') {
            width += letter(ch).w + 1;
            if (width > c.right - c.left) break;
            continue;
        }
        widest = std::max(widest, width);
        if (ch == '\n') break;
        if (ch == ' ') width += sign(' ');
    }
    return x - widest / 2;
}

void Writer::toMiddle(const Canvas& c, const std::string& text, int& x, int& y) const {
    int width = 0, widest = 0, height = sign('\n');
    size_t word = 0;
    for (size_t i = 0; i < text.size();) {
        const uint8_t ch = (uint8_t)text[i];
        if (ch > ' ') {
            width += letter(ch).w + 1;
            i++;
            if (width <= c.right - c.left) continue;
            width = 0;
            height += sign('\n');
            if (word + 1 >= i) break;  // a single word that is too long
            i = word;
            continue;
        }
        widest = std::max(widest, width);
        if (ch == '\n') {
            width = 0;
            height += sign('\n');
        } else if (ch == ' ') {
            width += sign(' ');
        }
        word = ++i;
    }
    x -= std::max(widest, width) / 2;
    y -= height / 2;
}

void Writer::write(Canvas& c, const std::string& text, int x, int y, Put put, int colour) const {
    const int middle = x;
    if (put == Put::Middle) toMiddle(c, text, x, y);
    if (put == Put::Centre) x = startOfLine(c, text.c_str(), x);
    int start = x;
    for (size_t i = 0; i < text.size();) {
        const uint8_t ch = (uint8_t)text[i++];
        if (ch > ' ') {
            const Sprite& s = letter(ch);
            if (colour < 0) c.draw(s, x, y);
            else c.drawFlat(s, x, y, (uint8_t)colour);
            x += s.w + 1;
            continue;
        }
        const char* rest = text.c_str() + i;
        if (ch == '\t') {
            const int tab = sign('\t');
            x = (x + tab) & ~(tab - 1);
        } else if (ch == '\n') {
            y += sign('\n');
            x = put == Put::Left ? start : startOfLine(c, rest, middle);
        } else if (ch == ' ') {
            x += sign(' ');
        }
        // The next word goes to a new line, as high as its last letter, when it does not fit.
        int width = 0, high = 0;
        for (const char* p = rest;;) {
            width += letter((uint8_t)*p).w + 1;
            high = letter((uint8_t)*p).h;
            if (*p == 0 || (uint8_t)*++p <= ' ') break;
        }
        if (x + width <= c.right) continue;
        y += high;
        x = put == Put::Left ? start : startOfLine(c, rest, middle);
    }
}

uint8_t nearestOf128(const uint8_t* colours, int r, int g, int b) {
    int best = 1 << 30, pick = 0;
    for (int i = 0; i < 128; i++, colours += 3) {
        const int dr = colours[0] - r, dg = colours[1] - g, db = colours[2] - b;
        if (const int d = dr * dr + dg * dg + db * db; d < best) {
            best = d;
            pick = i;
        }
    }
    return (uint8_t)pick;
}

}  // namespace foot
