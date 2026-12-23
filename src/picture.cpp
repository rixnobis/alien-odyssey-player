#include "picture.h"

#include <algorithm>

bool loadSprites(const GameData& d, const std::string& name, std::vector<Sprite>& out) {
    Bytes b;
    if (!d.load(name, b)) return false;
    size_t count = u32at(b, 0), base = (count + 1) * 4;
    if (count == 0 || base > b.size()) return false;
    for (size_t i = 0; i < count; i++) {
        size_t o = base + u32at(b, 4 + i * 4);
        Sprite s;
        s.w = (int)u32at(b, o);
        s.h = (int)u32at(b, o + 4);
        size_t size = (size_t)s.w * (size_t)s.h;
        if (s.w > 1024 || s.h > 1024 || o + 8 + size > b.size()) return false;
        s.px.assign(b.begin() + (long)(o + 8), b.begin() + (long)(o + 8 + size));
        out.push_back(std::move(s));
    }
    return true;
}

// Big-endian chunk sizes, a palette, and rows of bytes packed in runs.
void readLbm(const Bytes& b, Canvas& picture, Palette& colours) {
    auto big = [&](size_t o) { return o + 4 <= b.size() ? (uint32_t)b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3] : 0u; };
    picture.resize(Screen::W, Screen::H);
    for (size_t o = 12; o + 8 <= b.size();) {
        const std::string kind(b.begin() + (long)o, b.begin() + (long)o + 4);
        const size_t size = big(o + 4), end = std::min(b.size(), o + 8 + size);
        size_t p = o + 8, to = 0;
        if (kind == "CMAP")
            for (; p < end && to < colours.size(); to++) colours[to] = b[p++] >> 2;
        while (kind == "BODY" && p < end && to < picture.px.size()) {
            const int n = (int8_t)b[p++];
            if (n >= 0) {
                for (int i = 0; i <= n && p < end && to < picture.px.size(); i++) picture.px[to++] = b[p++];
            } else if (n != -128 && p < end) {
                for (int i = 0; i <= -n && to < picture.px.size(); i++) picture.px[to++] = b[p];
                p++;
            }
        }
        o += 8 + size + (size & 1);
    }
}

bool Shade::load(const GameData& d, const std::string& name) {
    Bytes b;
    if (!d.load(name, b) || b.size() != table_.size()) return false;
    table_ = std::move(b);
    return true;
}

void Canvas::resize(int width, int height) {
    w = width;
    h = height;
    px.assign((size_t)w * (size_t)h, 0);
    noClip();
}

void Canvas::noClip() {
    left = top = 0;
    right = w - 1;
    bottom = h - 1;
}

namespace {

template <class Put>
void eachPixel(Canvas& c, const Sprite& s, int x, int y, Put put) {
    for (int sy = std::max(0, c.top - y); sy < s.h && y + sy <= c.bottom; sy++) {
        const uint8_t* from = &s.px[(size_t)sy * s.w];
        for (int sx = std::max(0, c.left - x); sx < s.w && x + sx <= c.right; sx++)
            if (from[sx]) put(c.at(x + sx, y + sy), from[sx]);
    }
}

}  // namespace

void Canvas::draw(const Sprite& s, int x, int y) {
    eachPixel(*this, s, x, y, [](uint8_t& to, uint8_t v) { to = v; });
}

void Canvas::drawShaded(const Sprite& s, int x, int y, const Shade& shade, int level) {
    eachPixel(*this, s, x, y, [&](uint8_t& to, uint8_t v) { to = shade.at(level, to, v); });
}

void Canvas::drawFlat(const Sprite& s, int x, int y, uint8_t colour) {
    eachPixel(*this, s, x, y, [&](uint8_t& to, uint8_t) { to = colour; });
}

void Canvas::drawFlat(const Sprite& s, int x, int y, uint8_t colour, const Shade& shade, int level) {
    eachPixel(*this, s, x, y, [&](uint8_t& to, uint8_t) { to = shade.at(level, to, colour); });
}

void Canvas::drawScaled(const Sprite& s, int x, int y, int scale, const Shade& shade, int level, Rect* where) {
    if (scale <= 1) return;
    uint32_t step = (uint32_t)((1ull << 32) / (uint32_t)scale), fromX = 0, fromY = 0;
    int dw = (int)((int64_t)s.w * scale >> 16), dh = (int)((int64_t)s.h * scale >> 16);
    if (dw == 0 || dh == 0) return;
    x -= dw / 2;
    y -= dh / 2;
    if (y > bottom || y + dh - 1 < top || x + dw < left || x > right) return;
    if (y < top) {
        dh -= top - y;
        fromY = (uint32_t)(top - y) * step;
        y = top;
    }
    dh -= std::max(0, y + dh - 1 - bottom);
    if (x < left) {
        dw -= left - x;
        fromX = (uint32_t)(left - x) * step;
        x = left;
    }
    dw -= std::max(0, x + dw - 1 - right);
    for (int j = 0; j < dh; j++, fromY += step) {
        const uint8_t* row = &s.px[(size_t)std::min<uint32_t>(fromY >> 16, (uint32_t)s.h - 1) * s.w];
        uint32_t u = fromX;
        for (int i = 0; i < dw; i++, u += step)
            if (uint8_t v = row[std::min<uint32_t>(u >> 16, (uint32_t)s.w - 1)])
                at(x + i, y + j) = shade.at(level, at(x + i, y + j), v);
    }
    if (where) *where = {x, y, dw, dh};
}

uint8_t nearestColour(const Palette& p, int r, int g, int b) {
    int best = 1 << 30, pick = 0;
    for (int i = 0; i < 256; i++) {
        int dr = p[(size_t)i * 3] - r, dg = p[(size_t)i * 3 + 1] - g, db = p[(size_t)i * 3 + 2] - b;
        if (int d = dr * dr + dg * dg + db * db; d < best) {
            best = d;
            pick = i;
        }
    }
    return (uint8_t)pick;
}

void Fader::start(const Palette& from, const Palette& to) {
    for (size_t i = 0; i < from.size(); i++) {
        value_[i] = from[i] << 8;
        delta_[i] = (to[i] - from[i]) * 32;
    }
    left_ = 8;
}

bool Fader::step(Palette& now) {
    if (left_ == 0) return false;
    left_--;
    for (size_t i = 0; i < now.size(); i++) now[i] = (uint8_t)((value_[i] += delta_[i]) >> 8);
    return true;
}

const Sprite* Font::glyph(char c) const {
    uint8_t i = map[(uint8_t)c];
    return (uint8_t)c > ' ' && i < glyphs.size() ? &glyphs[i] : nullptr;
}

int Font::width(std::string_view s) const {
    int w = 0;
    for (char c : s)
        if (const Sprite* g = glyph(c)) w += g->w + 1;
        else if (c == ' ') w += space;
    return w;
}

std::vector<std::string_view> Font::wrap(std::string_view text, int room) const {
    std::vector<std::string_view> lines;
    for (size_t at = 0; at < text.size();) {
        size_t end = at, fits = at;
        while (end < text.size() && (end == at || text[end] != '\n')) {
            size_t next = std::min(text.find_first_of(" \n", end + 1), text.size());
            if (fits > at && width(text.substr(at, next - at)) > room) break;
            fits = end = next;
        }
        lines.push_back(text.substr(at, fits - at));
        at = fits + 1;
    }
    return lines;
}

void drawText(Canvas& c, const Font& f, std::string_view text, int x, int y, Align align, uint8_t colour,
              const Shade& shade, int level) {
    std::vector<std::string_view> lines = f.wrap(text, align == Align::Left ? c.w - x : c.w);
    if (align == Align::Middle) y -= (int)lines.size() * f.line / 2;
    for (std::string_view l : lines) {
        int at = align == Align::Left ? x : x - f.width(l) / 2;
        for (char ch : l) {
            if (const Sprite* g = f.glyph(ch)) {
                if (level >= Shade::SOLID) c.drawFlat(*g, at, y, colour);
                else c.drawFlat(*g, at, y, colour, shade, level);
                at += g->w + 1;
            } else if (ch == ' ') {
                at += f.space;
            }
        }
        y += f.line;
    }
}
