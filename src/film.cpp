#include "film.h"

#include <algorithm>
#include <cstring>

namespace {

constexpr uint32_t code(const char* s) {
    return (uint32_t)(uint8_t)s[0] | (uint32_t)(uint8_t)s[1] << 8 | (uint32_t)(uint8_t)s[2] << 16 | (uint32_t)(uint8_t)s[3] << 24;
}

int short16(const uint8_t* p) { return (int16_t)(p[0] | p[1] << 8); }

// Four colours, with something added to all at once as in the original: one that gets too large spoils the next.
uint32_t addToFour(const uint8_t* p, uint8_t base) {
    return (p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24) + base * 0x01010101u;
}

}  // namespace

void Mask::read(const uint8_t* p, size_t n) {
    shapes.clear();
    if (n < 4) return;
    const uint8_t* end = p + n;
    uint32_t count = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
    p += 4;
    while (count-- > 0 && end - p >= 16) {
        Shape s{p[0] | p[1] << 8, short16(p + 4), short16(p + 6), short16(p + 8), short16(p + 10), p + 16};
        p += 16;
        int size = s.w * s.h >> 3;
        if (s.w < 0 || s.h < 0 || end - p < size) return;
        p += size;
        shapes.push_back(s);
    }
}

int Mask::at(int x, int y) const {
    int kind = -1;
    for (const Shape& s : shapes)
        if (s.has(x, y)) kind = s.kind;
    return kind;
}

bool Film::open(const GameData& d, const std::string& name, bool swapHalves) {
    close();
    swap_ = swapHalves;
    if (swap_) {
        std::fill_n(&palette[SPARE * 3], 3, (uint8_t)63);
        std::fill_n(&palette8[SPARE * 3], 3, (uint8_t)255);
    }
    if (!d.load(name, file_) || u32at(file_, 0) != code("BRPP")) {
        close();
        return false;
    }
    uint32_t streams = u32at(file_, 4);
    size_t p = 12;
    uint32_t kinds[16] = {};
    for (uint32_t i = 0; i < streams && i < 16; i++) {
        uint32_t kind = u32at(file_, p), id = u32at(file_, p + 4), extra = u32at(file_, p + 16);
        if (id >= 16) break;
        kinds[id] = kind;
        length_ = std::max(length_, kind == code("BVID") || !pictures_ ? u32at(file_, p + 8) : 0);
        if (kind == code("BVID")) {
            length_ = u32at(file_, p + 8);
            frames = (int)u32at(file_, p + 20);
            w = (int)u32at(file_, p + 24);
            h = (int)u32at(file_, p + 28);
            pictures_ = true;
        }
        p += 20 + extra;
    }
    if (w > 1024 || h > 1024) {
        close();
        return false;
    }
    while (p + 12 <= file_.size()) {
        uint32_t id = u32at(file_, p), size = u32at(file_, p + 8);
        if (id >= 16 || p + 12 + size > file_.size()) break;
        Block b{p + 12, size, u32at(file_, p + 4)};
        if (kinds[id] == code("BVID")) video_.push_back(b);
        else if (kinds[id] == code("MASK")) masks_.push_back(b);
        else if (kinds[id] == code("BASF")) sounds_.push_back(b);
        p += 12 + size;
    }
    px.assign((size_t)w * (size_t)h, 0);
    peek();
    return true;
}

void Film::close() { *this = {}; }

void Film::follow(const std::vector<uint8_t>& picture, const Palette& colours8, uint8_t half) {
    if (picture.size() == px.size()) px = picture;
    palette8 = colours8;
    if (swap_) {
        std::fill_n(&palette8[0], 3, (uint8_t)0);
        std::fill_n(&palette8[SPARE * 3], 3, (uint8_t)255);
    }
    for (size_t i = 0; i < palette.size(); i++) palette[i] = palette8[i] >> 2;
    base_ = half;
}

void Film::peek() {
    for (size_t i = videoAt_; i < video_.size(); i++)
        if (u32at(file_, video_[i].at) != code("PAL8")) {
            nextTime_ = video_[i].time;
            more_ = true;
            return;
        }
    nextTime_ = length_;
    more_ = false;
}

bool Film::next() {
    newPalette = false;
    sound.clear();
    bool picture = false;
    if (more_) time_ = nextTime_;
    while (videoAt_ < video_.size() && !picture) picture = decode(video_[videoAt_++]);
    if (picture) {
        frame++;
        if (maskAt_ < masks_.size()) {
            mask.read(&file_[masks_[maskAt_].at], masks_[maskAt_].size);
            maskAt_++;
        } else {
            mask.shapes.clear();
        }
    }
    peek();
    // Sound is handed out a little ahead of its time, since it has to be there when it is played.
    while (soundAt_ < sounds_.size() && (sounds_[soundAt_].time < nextTime_ + 300 || !picture)) decodeSound(sounds_[soundAt_++]);
    return picture;
}

// Returns whether the block was a picture.
bool Film::decode(const Block& b) {
    if (b.size < 4) return false;
    const uint8_t *p = &file_[b.at], *end = p + b.size;
    uint32_t kind = u32at(file_, b.at);
    p += 4;
    if (kind == code("PAL8")) {
        if (swap_ && palettes_++ > 0) base_ ^= SPARE;
        size_t first = u16at(file_, b.at + 4) + base_, count = u16at(file_, b.at + 6);
        for (size_t i = 0; i < count * 3 && first * 3 + i < palette.size() && p + 4 + i < end; i++)
            palette[first * 3 + i] = (palette8[first * 3 + i] = p[4 + i]) >> 2;
        newPalette = true;
        return false;
    }
    if (kind == code("RLED") || kind == code("RLEF")) decodeRuns(p, end);
    else if (kind == code("AVCF")) decodeTiles(p, end, true);
    else if (kind == code("ALCD")) decodeTiles(p, end, false);
    else if (kind == code("MAD1")) decodeMoves(p, end);
    else return false;
    return true;
}

// {length, colour}, or {0, pixels to leave as they are}.
void Film::decodeRuns(const uint8_t* p, const uint8_t* end) {
    size_t to = 0;
    for (; end - p >= 2 && to < px.size(); p += 2) {
        if (p[0]) std::fill_n(px.begin() + (long)to, std::min<size_t>(p[0], px.size() - to), (uint8_t)(p[1] + base_));
        to += p[0] ? p[0] : p[1];
    }
}

// 256 tiles of 2x2 pixels, then which one goes where. Unless the picture is a whole one, a bit for each place says
// whether it changes.
void Film::decodeTiles(const uint8_t* p, const uint8_t* end, bool whole) {
    const uint8_t *tiles = p, *flags = p + 1024;
    const uint8_t* index = whole ? flags : flags + (w * h + 31) / 32;
    int flag = 0;
    if (index > end) return;
    for (int y = 0; y + 1 < h; y += 2) {
        for (int x = 0; x + 1 < w; x += 2, flag++) {
            if (!whole && !(flags[flag >> 3] << (flag & 7) & 0x80)) continue;
            if (index == end) return;
            const uint8_t* t = tiles + *index++ * 4;
            const uint32_t four = addToFour(t, base_);
            uint8_t* to = &px[(size_t)y * w + x];
            to[0] = (uint8_t)four;
            to[1] = (uint8_t)(four >> 8);
            to[w] = (uint8_t)(four >> 16);
            to[w + 1] = (uint8_t)(four >> 24);
        }
        flag = (flag + 7) & ~7;  // the flags of a row start on a whole byte
    }
}

bool Film::decodeMoves(const uint8_t* p, const uint8_t* end) {
    uint8_t* const pic = px.data();
    const size_t size = px.size();
    auto word = [&] {
        int v = p[0] << 8 | p[1];
        p += 2;
        return v;
    };
    while (p < end) {
        int op = *p++;
        if (op == 255) return true;
        if (op == 1 || op == 7) {
            // Blocks taken from elsewhere in the picture, in several lists, one for each block size.
            while (p < end) {
                int n = *p++;
                if (n == 0) break;
                if (end - p < 2) return false;
                for (int left = word(); left > 0; left--) {
                    if (end - p < 4) return false;
                    int x = p[0] * n, y = p[1] * n, v = (p[2] & 0x3f) << 8 | p[3];
                    p += 4;
                    int fx = x + (v & 127) - 64, fy = y + (v >> 7) - 64;
                    if (fx < 0 || fy < 0 || fx + n > w || fy + n > h || x + n > w || y + n > h) continue;
                    bool down = fy > y || (fy == y && fx > x);  // the order that does not read what it has written
                    for (int k = 0; k < n; k++) {
                        int row = down ? k : n - 1 - k;
                        std::memmove(pic + (y + row) * w + x, pic + (fy + row) * w + fx, (size_t)n);
                    }
                }
            }
        } else if (op == 2) {
            // Two bits for each pixel: as it is, as its left one, as the one above, or a new colour.
            for (size_t to = 0; to < size;) {
                if (p >= end) return false;
                int b = *p++, skip = b & 63;
                to += (size_t)skip;
                if (skip == 63) {
                    to--;
                    continue;
                }
                for (int groups = (b >> 6) + 1; groups > 0 && p < end; groups--) {
                    int bits = *p++;
                    for (int k = 0; k < 4 && to < size; k++, bits >>= 2, to++) {
                        int what = bits & 3;
                        if (what == 1 && to >= 1) pic[to] = pic[to - 1];
                        else if (what == 2 && to >= (size_t)w) pic[to] = pic[to - (size_t)w];
                        else if (what == 3 && p < end) pic[to] = (uint8_t)(*p++ + base_);
                    }
                }
            }
        } else if (op == 3) {
            // Bars four pixels high.
            if (end - p < 2) return false;
            for (int left = word(); left > 0; left--, p += 4) {
                if (end - p < 4) return false;
                size_t to = (size_t)p[1] * 4 * (size_t)w + (size_t)p[0] * 4;
                for (int k = 0; k < 4 && to + p[2] <= size; k++, to += (size_t)w)
                    std::fill_n(pic + to, p[2], (uint8_t)(p[3] + base_));
            }
        } else if (op == 5) {
            // A picture of half the size.
            if (end - p < (w / 2) * (h / 2)) return false;
            for (int y = 0; y + 1 < h; y += 2)
                for (int x = 0; x + 1 < w; x += 2) {
                    uint8_t* to = pic + y * w + x;
                    to[0] = to[1] = to[w] = to[w + 1] = (uint8_t)(*p++ + base_);
                }
        } else if (op == 6) {
            if ((size_t)(end - p) < size) return false;
            for (size_t i = 0; i + 4 <= size; i += 4, p += 4) {
                const uint32_t four = addToFour(p, base_);
                for (size_t k = 0; k < 4; k++) pic[i + k] = (uint8_t)(four >> k * 8);
            }
        } else if (op == 8) {
            for (int y = 0; y + 8 <= h; y += 8)
                for (int x = 0; x + 8 <= w && p < end; x += 8, p++)
                    for (int k = 0; k < 8; k++) std::fill_n(pic + (y + k) * w + x, 8, (uint8_t)(*p + base_));
        }
    }
    return false;
}

void Film::decodeSound(const Block& b) {
    if (b.size < 20) return;
    rate = (int)u16at(file_, b.at + 12);
    unpackSound(&file_[b.at + 20], std::min<size_t>(u32at(file_, b.at), (b.size - 20) / 34), 2, history_, sound);
}

// A block starts with a byte: the shift in its high half, and in bit 2 whether the next sample is guessed from the last
// one or from the line through the last two.
void unpackSound(const uint8_t* p, size_t blocks, int channels, int (&history)[2][2], std::vector<int16_t>& out) {
    const size_t sides = (size_t)channels;
    size_t at = out.size();
    out.resize(at + blocks * 32 * sides);
    for (; blocks > 0; blocks--, at += 32 * sides) {
        for (size_t side = 0; side < sides; side++) {
            int head = *p++, shift = (head >> 4) + 2, *h = history[side];
            for (size_t i = 0; i < 32; i++) {
                int nibble = i & 1 ? *p++ & 15 : *p >> 4;
                uint32_t step = (uint32_t)((int8_t)(nibble << 4)) << shift;
                uint32_t sum = (uint32_t)h[0] * 64 + step;
                if (head & 4) {
                    uint32_t back = (uint32_t)-h[1] * 64, partial = back + step;
                    sum = partial + (uint32_t)h[0] * 128 + (partial < back);  // the original adds the carry too
                }
                h[1] = h[0];
                h[0] = (int16_t)((int32_t)sum >> 6);
                out[at + i * sides + side] = (int16_t)h[0];
            }
        }
    }
}
