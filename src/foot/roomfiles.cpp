#include "roomfiles.h"

#include <algorithm>
#include <stdexcept>

namespace foot {

namespace {

constexpr int W = 320, H = 200;
constexpr size_t PIXELS = (size_t)W * H;
constexpr uint32_t VERSION = 4, HEADER = 0x2d0;
constexpr int DOORS = 5;  // the first slots

// Takes the numbers and the blocks of a file one after the other.
class Taker {
  public:
    explicit Taker(const Bytes& from) : from_(from) {}
    uint32_t u16() { return at_ += 2, u16at(from_, at_ - 2); }
    uint32_t u32() { return at_ += 4, u32at(from_, at_ - 4); }
    Fix fixed() { return (Fix)u32(); }
    template <size_t N>
    std::array<uint32_t, N> sizes() {
        std::array<uint32_t, N> a;
        for (uint32_t& n : a) n = u32();
        return a;
    }
    Bytes block(uint32_t size) {
        if (size > from_.size() - std::min(at_, from_.size())) throw std::runtime_error("The file of a room is cut off");
        const auto first = from_.begin() + (std::ptrdiff_t)at_;
        at_ += size;
        return Bytes(first, first + (std::ptrdiff_t)size);
    }

  private:
    const Bytes& from_;
    size_t at_ = 0;
};

Bytes unpackAll(const Bytes& b) { return unpack(b.data(), b.size()); }

}  // namespace

Bytes unpack(const uint8_t* p, size_t n) {
    constexpr size_t START = 12, LONGEST = 129;
    if (n < START + 3 || p[0] != 'S' || p[1] != 'R' || p[2] != 'J') return {};
    const size_t size = p[4] | p[5] << 8 | p[6] << 16 | (size_t)p[7] << 24;
    if (size > n * LONGEST) return {};
    Bytes out;
    out.reserve(size + LONGEST);
    size_t at = START;
    bool cut = false;
    auto byte = [&]() -> uint32_t {
        if (at < n) return p[at++];
        cut = true;
        return 0;
    };
    auto word = [&] {
        const uint32_t low = byte();
        return low | byte() << 8;
    };
    // Single bits stand between the bytes: a word is taken when they run out, or put on top when there are too few.
    uint32_t bits = 0;
    int left = 0;
    auto take = [&](int count) {
        if (left < count) {
            bits |= word() << left;
            left += 16;
        }
        const uint32_t v = bits & ((1u << count) - 1);
        bits >>= count;
        left -= count;
        return v;
    };
    for (int i = 0; i < 3; i++) out.push_back((uint8_t)byte());
    while (out.size() < size && !cut) {
        if (!take(1)) {
            out.push_back((uint8_t)byte());
            continue;
        }
        size_t back, count;
        if (!take(1)) {
            back = byte();
            count = take(3) + 2;
        } else if (!take(1)) {
            const uint32_t w = word();
            back = w >> 4;
            count = ((w << 1 | take(1)) & 0x1f) + 2;
        } else {
            const uint32_t w = word();
            back = w >> 1;
            count = (w & 1) + take(6) * 2 + 2;
        }
        if (back == 0 || back > out.size()) return {};
        for (; count; count--) out.push_back(out[out.size() - back]);
    }
    if (cut) return {};
    out.resize(size);
    return out;
}

// ---- the file ----

bool RoomFiles::Part::read(Bytes unpacked) {
    data = std::move(unpacked);
    if (data.size() < TABLE) return false;
    kind = (int)u16at(data, 0);
    frames = (int)u32at(data, 10);
    if (frames < 0 || (size_t)frames > (data.size() - TABLE) / 8) return false;
    return readRuns(runs, u32at(data, 2), u32at(data, 14), u32at(data, 30), 1, 0) &&
           readRuns(depthRuns, u32at(data, 6), u32at(data, 18), u32at(data, 34), 2, 4);
}

// `place`: where in the picture it begins. The list is how many pixels, then again and again how many to leave out and
// how many come then. All pictures of the part have the same shape; `column` says which offset of theirs is meant.
bool RoomFiles::Part::readRuns(std::vector<Run>& to, uint32_t place, uint32_t length, uint32_t list, uint32_t pixelSize,
                               uint32_t column) {
    to.clear();
    if (!length) return true;
    if (list > data.size() || length > data.size() - list || place > PIXELS) return false;
    size_t at = place, sum = 0;
    for (uint32_t i = 0; i < length; i += 2) {
        if (i) at += data[list + i - 1];
        const size_t count = data[list + i];
        if (at + count > PIXELS) return false;
        if (count) to.push_back({at, count});
        at += count;
        sum += count;
    }
    for (int f = 0; f < frames; f++)
        if ((size_t)pictureAt(f, column) + sum * pixelSize > data.size()) return false;
    return true;
}

RoomFiles::RoomFiles() { resetParts(); }

bool RoomFiles::load(const GameData& d, const std::string& level, int room, bool second) {
    Bytes file;
    const std::string name = "GRAPHICS/" + level + "/ROOMDATA/R" + std::to_string(room) + (second ? "B" : "") + ".DAT";
    if (!d.load(name, file)) return false;
    load(file);
    return true;
}

void RoomFiles::load(const Bytes& file) {
    Taker t(file);
    if (file.size() < HEADER || t.u32() != VERSION || t.u32() != HEADER)
        throw std::runtime_error("This is not the file of a room");
    RoomFiles r;
    const uint32_t width = t.u32(), height = t.u32();
    r.x0_ = t.fixed(), r.z0_ = t.fixed();
    r.scaleX_ = t.fixed(), r.scaleZ_ = t.fixed();
    for (Camera& c : r.cameras) {
        c.field = (Angle)t.u16();
        for (Vector* v : {&c.place, &c.target}) v->x = t.fixed(), v->y = t.fixed(), v->z = t.fixed();
        c.roll = (Angle)t.u16();
        c.near = t.fixed(), c.far = t.fixed();
    }
    const auto maps = t.sizes<3>();
    const auto pictures = t.sizes<VIEWS>();
    std::array<std::array<uint32_t, SLOTS>, VIEWS> parts;
    for (size_t first : {0, DOORS})
        for (auto& view : parts)
            for (size_t i = 0; i < DOORS; i++) view[first + i] = t.u32();
    t.u32();
    const auto depths = t.sizes<VIEWS>();

    r.floor_ = unpackAll(t.block(maps[0]));
    r.views_ = unpackAll(t.block(maps[1]));
    r.palette = unpackAll(t.block(maps[2]));
    r.palette.resize(768);
    // Far more than any room has, so that the size cannot run over.
    constexpr uint32_t MOST = 0x4000;
    if (width > MOST || height > MOST || r.floor_.size() < (size_t)width * height ||
        r.views_.size() < (size_t)width * height)
        throw std::runtime_error("The maps of a room are too small");
    r.width_ = (int)width, r.height_ = (int)height;
    for (size_t v = 0; v < VIEWS; v++) r.pictures_[v] = t.block(pictures[v]);
    for (size_t first : {0, DOORS})
        for (size_t v = 0; v < VIEWS; v++)
            for (size_t i = first; i < first + DOORS; i++)
                if (parts[v][i] && !r.parts_[v][i].read(unpackAll(t.block(parts[v][i]))))
                    throw std::runtime_error("A moving part of a room is damaged");
    for (size_t v = 0; v < VIEWS; v++) r.depths_[v] = t.block(depths[v]);
    *this = std::move(r);
}

// ---- the floor ----

void RoomFiles::cell(Fix x, Fix z, int& cx, int& cz) const {
    auto less = [](Fix a, Fix b) { return (Fix)((uint32_t)a - (uint32_t)b); };
    cx = whole(mul(less(x, x0_), scaleX_));
    cz = whole(mul(less(z, z0_), scaleZ_));
}

void RoomFiles::placeOfCell(int cx, int cz, Fix& x, Fix& z) const {
    auto back = [](int c, Fix scale, Fix from) {
        return add((Fix)(int64_t)((int64_t)(int16_t)c * ((int64_t)1 << 32) / (scale ? scale : ONE)), from);
    };
    x = back(cx, scaleX_, x0_);
    z = back(cz, scaleZ_, z0_);
}

int RoomFiles::colourOfCell(int cx, int cz) const {
    if (cx < 0 || cx >= width_ || cz < 0 || cz >= height_) return 0;
    return floor_[(size_t)cz * width_ + cx] % 32;
}

int RoomFiles::colour(Fix x, Fix z) const {
    int cx, cz;
    cell(x, z, cx, cz);
    return colourOfCell(cx, cz);
}

int RoomFiles::viewsFor(Fix x, Fix z) const {
    int cx, cz;
    cell(x, z, cx, cz);
    // The original lets one column and one row too many through: the column is the first one of the next row.
    if (cx < 0 || cx > width_ || cz < 0 || cz > height_) return 0;
    const size_t at = (size_t)cz * width_ + cx;
    return at < views_.size() ? views_[at] : 0;
}

// ---- the moving parts ----

void RoomFiles::resetParts() {
    std::ranges::fill(frame, -1);
    std::ranges::fill(timer_, -1);
}

void RoomFiles::startLoops() {
    for (int i = DOORS; i < SLOTS; i++)
        if (find(i)) frame[i] = 0;
}

const RoomFiles::Part* RoomFiles::find(int slot) const {
    if (slot < 0 || slot >= SLOTS) return nullptr;
    for (const auto& view : parts_)
        if (view[(size_t)slot].there()) return &view[(size_t)slot];
    return nullptr;
}

int RoomFiles::slotOfKind(int kind) const {
    for (const auto& view : parts_)
        for (size_t i = 0; i < SLOTS; i++)
            if (view[i].kind == kind) return (int)i;
    return -1;
}

int RoomFiles::frames(int slot) const {
    const Part* p = find(slot);
    return p ? p->frames : 0;
}

int RoomFiles::framesOfDoor(int slot) const {
    const Part* p = slot < DOORS ? find(slot) : nullptr;
    return p ? p->frames : 1;
}

// ---- the picture ----

void RoomFiles::setView(int view) {
    if (view < 0 || view >= VIEWS) return;
    view_ = view;
    // A view without a picture leaves the one before it.
    if (Bytes b = unpackAll(pictures_[(size_t)view]); !b.empty()) picture_ = std::move(b);
    if (Bytes b = unpackAll(depths_[(size_t)view]); !b.empty()) {
        b.resize(PIXELS * 2);
        depth_.resize(PIXELS);
        for (size_t i = 0; i < PIXELS; i++) depth_[i] = (uint16_t)(b[i * 2] | b[i * 2 + 1] << 8);
    }
    picture_.resize(PIXELS);
    depth_.resize(PIXELS, 0xffff);
}

// Whether the part in this slot is to be seen in this picture; the ones that loop by themselves go on.
bool RoomFiles::advance(int slot, const Part& p) {
    int& f = frame[slot];
    int& timer = timer_[slot];
    if (slot < DOORS) return p.kind == 0;
    switch (p.kind) {
        case 1:  // a lamp: its second picture stays longer
            if (--timer < 0) timer = ++f == 1 ? 15 : 7;
            if (f >= p.frames) f = 0;
            return true;
        case 2:
        case 7:
            if (++f >= p.frames) f = 0;
            return true;
        case 0:
            return false;
        default: {  // an object moves it; picture 0 is only drawn once, after another one
            if (p.kind > 16) return false;
            const bool seen = f != 0 || timer != 0;
            timer = f;
            return seen;
        }
    }
}

void RoomFiles::paste(const Part& p, int f, Canvas& picture, std::vector<uint16_t>& depth) const {
    size_t from = p.pictureAt(f, 0);
    for (const Run& r : p.runs) {
        std::copy_n(p.data.begin() + (std::ptrdiff_t)from, r.count, picture.px.begin() + (std::ptrdiff_t)r.at);
        from += r.count;
    }
    from = p.pictureAt(f, 4);
    for (const Run& r : p.depthRuns)
        for (size_t i = 0; i < r.count; i++, from += 2) depth[r.at + i] = (uint16_t)u16at(p.data, from);
}

void RoomFiles::draw(Canvas& picture, std::vector<uint16_t>& depth) {
    if (picture.w != W || picture.h != H) picture.resize(W, H);
    if (view_ < 0) {
        std::ranges::fill(picture.px, uint8_t{0});
        depth.assign(PIXELS, 0xffff);
        return;
    }
    std::ranges::copy(picture_, picture.px.begin());
    depth = depth_;
    for (int i = 0; i < SLOTS; i++) {
        const Part& p = parts_[(size_t)view_][(size_t)i];
        if (frame[i] == -1 || !p.there() || !advance(i, p)) continue;
        if (frame[i] >= 0 && frame[i] < p.frames) paste(p, frame[i], picture, depth);
    }
}

}  // namespace foot
