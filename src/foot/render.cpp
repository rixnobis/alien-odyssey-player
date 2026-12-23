// The drawing of the models. It follows BRender 1.1.2, the 3D library of the original, whose source was published with
// this notice:
//
// MIT License
//
// Copyright (c) 1995 Argonaut Software Limited
// Copyright (c) 2022 Foone Turing
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
#include "render.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>

#include "mesh.h"

namespace foot {

namespace {

constexpr int EDGES = 3;             // the style of a node that shows only its edges
constexpr Fix SHINE_FROM = 0x9e00;   // how directly a surface has to mirror the light to shine
constexpr int SHADES = 64;

Fix subtract(Fix a, Fix b) { return (Fix)((uint32_t)a - (uint32_t)b); }
Fix negative(Fix a) { return subtract(0, a); }
Fix sum(Fix a, Fix b, Fix c) { return add(add(a, b), c); }
Fix dot(const Vector& a, const Vector& b) { return sum(mul(a.x, b.x), mul(a.y, b.y), mul(a.z, b.z)); }
Fix reciprocal(Fix a) { return (Fix)(((int64_t)1 << 32) / a); }

// A normal has 15 bits after the point.
Fix dot(const int16_t (&n)[3], const Vector& v) {
    return sum((Fix)((int64_t)n[0] * v.x >> 15), (Fix)((int64_t)n[1] * v.y >> 15), (Fix)((int64_t)n[2] * v.z >> 15));
}

Vector scaled(const Vector& v, Fix s) { return {mul(v.x, s), mul(v.y, s), mul(v.z, s)}; }

Vector normalised(const Vector& v) {
    const Fix l = length(v.x, v.y, v.z);
    return l <= 2 ? Vector{0x7fff, 0, 0} : scaled(v, reciprocal(l));
}

Vector cross(const Vector& a, const Vector& b) {
    return {subtract(mul(a.y, b.z), mul(a.z, b.y)), subtract(mul(a.z, b.x), mul(a.x, b.z)),
            subtract(mul(a.x, b.y), mul(a.y, b.x))};
}

Vector row(const Matrix& a, int i) { return {a.m[i][0], a.m[i][1], a.m[i][2]}; }

void setRow(Matrix& a, int i, const Vector& v) { a.m[i][0] = v.x, a.m[i][1] = v.y, a.m[i][2] = v.z; }

// Of any matrix. One that squashes everything flat has none; `r` stays as it was then.
void invert(const Matrix& a, Matrix& r) {
    const auto& m = a.m;
    auto minor = [&](int i, int k, int p, int q) {
        return add(mul(negative(m[i][q]), m[k][p]), mul(m[i][p], m[k][q]));
    };
    const Fix terms[6] = {mul(mul(m[0][0], m[1][1]), m[2][2]),           mul(mul(m[0][1], m[1][2]), m[2][0]),
                          mul(mul(m[0][2], m[1][0]), m[2][1]),           negative(mul(mul(m[0][2], m[1][1]), m[2][0])),
                          negative(mul(mul(m[0][1], m[1][0]), m[2][2])), negative(mul(mul(m[0][0], m[1][2]), m[2][1]))};
    Fix size = 0;
    for (Fix t : terms) size = add(size, t);
    if (size >= -2 && size <= 2) return;
    const Fix s = reciprocal(size);
    r.m[0][0] = mul(minor(1, 2, 1, 2), s);
    r.m[1][0] = negative(mul(minor(1, 2, 0, 2), s));
    r.m[2][0] = mul(minor(1, 2, 0, 1), s);
    r.m[0][1] = negative(mul(minor(0, 2, 1, 2), s));
    r.m[1][1] = mul(minor(0, 2, 0, 2), s);
    r.m[2][1] = negative(mul(minor(0, 2, 0, 1), s));
    r.m[0][2] = mul(minor(0, 1, 1, 2), s);
    r.m[1][2] = negative(mul(minor(0, 1, 0, 2), s));
    r.m[2][2] = mul(minor(0, 1, 0, 1), s);
    for (int i = 0; i < 3; i++)
        r.m[3][i] = negative(sum(mul(m[3][0], r.m[0][i]), mul(m[3][1], r.m[1][i]), mul(m[3][2], r.m[2][i])));
}

// ---- from the world to the screen ----

struct Matrix4 {
    Fix m[4][4] = {};
};

// `nearest` and `farthest` are along z, which goes towards the viewer.
Matrix4 perspective(Angle field, Fix aspect, Fix nearest, Fix farthest) {
    const Angle half = field / 2;
    const Fix depth = subtract(farthest, nearest);
    Matrix4 r;
    r.m[1][1] = divide(cosine(half), sine(half));
    r.m[0][0] = divide(r.m[1][1], aspect);
    r.m[2][2] = divide(add(farthest, nearest), depth);
    r.m[2][3] = -ONE;
    r.m[3][2] = (Fix)((uint32_t)((int64_t)farthest * nearest / depth) * (uint32_t)-2);
    return r;
}

Matrix4 operator*(const Matrix& a, const Matrix4& b) {
    Matrix4 r;
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 4; i++) {
            r.m[k][i] = sum(mul(a.m[k][0], b.m[0][i]), mul(a.m[k][1], b.m[1][i]), mul(a.m[k][2], b.m[2][i]));
            if (k == 3) r.m[k][i] = add(r.m[k][i], b.m[3][i]);
        }
    return r;
}

enum Outside : unsigned { RIGHT = 1, LEFT = 2, ABOVE = 4, BELOW = 8, TOO_NEAR = 0x10, TOO_FAR = 0x20 };

enum Along { X, Y, Z, W, U, V, SHADE, VALUES };

struct Point {
    int x = 0, y = 0;  // on the screen, 16.16
    uint32_t z = 0;    // 0 is the nearest
    unsigned outside = 0;
    bool front = false, back = false;  // whether a face shows it from this side
    std::array<Fix, VALUES> at{};
};

unsigned outsideOf(const std::array<Fix, VALUES>& p) {
    const Fix w = p[W], minus = negative(w);
    unsigned r = 0;
    if (p[X] > w) r |= RIGHT;
    if (p[X] < minus) r |= LEFT;
    if (p[Y] > w) r |= ABOVE;
    if (p[Y] < minus) r |= BELOW;
    if (p[Z] > 0) r |= TOO_NEAR;
    if (negative(p[Z]) > w) r |= TOO_FAR;
    return r;
}

struct View {
    int middleX, middleY, right, up;  // 16.16

    View(int w, int h)
        : middleX(w / 2 * ONE + ONE / 2), middleY(h / 2 * ONE + ONE / 2), right(w / 2 * ONE), up(-(h / 2) * ONE) {}

    void project(Point& p) const {
        const Fix w = p.at[W];
        if (w == 0) return;
        p.x = add((Fix)((int64_t)right * p.at[X] / w), middleX);
        p.y = add((Fix)((int64_t)up * p.at[Y] / w), middleY);
        p.z = (uint32_t)(((uint64_t)(int64_t)negative(p.at[Z]) << 31) / (uint32_t)w);
    }
};

// The same with all bits kept until the division, for a mesh that is on the screen as a whole and has only front sides.
class Precise {
  public:
    // False when the numbers would be too large.
    bool set(const Matrix4& m, const View& v) {
        for (int i = 0; i < 3; i++) {
            const int64_t x = (int64_t)m.m[i][0] * v.right, y = (int64_t)m.m[i][1] * v.up;
            if (x != (int64_t)((uint64_t)x << 16) >> 16 || y != (int64_t)((uint64_t)y << 16) >> 16) return false;
            x_[i] = x >> 16, y_[i] = y >> 16, z_[i] = negative(m.m[i][2]), w_[i] = m.m[i][3];
        }
        x_[3] = (int64_t)m.m[3][0] * v.right, y_[3] = (int64_t)m.m[3][1] * v.up;
        z_[3] = (int64_t)negative(m.m[3][2]) * ONE, w_[3] = m.m[3][3];
        return true;
    }
    void project(const Vector& p, const View& v, Point& to) const {
        auto along = [&](const int64_t(&c)[4]) { return c[0] * p.x + c[1] * p.y + c[2] * p.z; };
        const Fix w = add((Fix)(along(w_) >> 16), (Fix)w_[3]);
        to.at[W] = w;
        if (w == 0) return;
        to.x = add((Fix)((along(x_) + x_[3]) / w), v.middleX);
        to.y = add((Fix)((along(y_) + y_[3]) / w), v.middleY);
        to.z = (uint32_t)((uint64_t)(along(z_) + z_[3]) * 0x8000 / (uint32_t)w);
    }

  private:
    int64_t x_[4], y_[4], z_[4], w_[4];
};

enum class Seen { Not, Partly, Whole };

// Whether a box is inside of what can be seen: for each side of that, the corner that is farthest in and the one that
// is farthest out.
Seen lookAt(const Vector& low, const Vector& high, const Matrix4& m) {
    Seen seen = Seen::Whole;
    for (int side = 0; side < 6; side++) {
        const int axis = side / 2;
        auto plane = [&](int i) {
            const Fix a = m.m[i][axis], w = m.m[i][3];
            if (side == 5) return negative(a);
            return side % 2 == 0 ? add(w, a) : subtract(w, a);
        };
        const Fix x = plane(0), y = plane(1), z = plane(2), limit = negative(plane(3));
        const Vector n{x, y, z};
        const Vector in{x > 0 ? high.x : low.x, y > 0 ? high.y : low.y, z > 0 ? high.z : low.z};
        const Vector out{x > 0 ? low.x : high.x, y > 0 ? low.y : high.y, z > 0 ? low.z : high.z};
        if (dot(n, in) < limit) return Seen::Not;
        if (dot(n, out) < limit) seen = Seen::Partly;
    }
    return seen;
}

// ---- light ----

struct Lamp {
    Vector direction;  // to the light, as long as it is strong
    Vector half;       // between it and the viewer
    Fix strength = 0;

    Fix shade(const Material& m, const int16_t (&n)[3], Fix range) const;
};

Fix Lamp::shade(const Material& m, const int16_t (&n)[3], Fix range) const {
    Fix light = m.ambient;
    const Fix facing = dot(n, direction);
    if (facing > 0) {
        light = mul(facing, m.diffuse);
        if (const Fix c = m.shine ? dot(n, half) : 0; c > SHINE_FROM) {
            const Fix spread = add(subtract(m.power, mul(m.power, c)), c);
            light = add(light, (Fix)((int64_t)c * mul(m.shine, strength) / spread));
        }
        light = add(light, m.ambient);
        if (light >= ONE) return range - 1;
        if (light <= 0) return 0;
    }
    return mul(range, light);
}

// ---- triangles and lines ----

struct Target {
    uint8_t* picture;
    uint16_t* depth;
    int w, h;
    bool has(int at) const { return at >= 0 && at < w * h; }
};

// One side of a triangle, down the rows. A place is a pixel of the whole picture.
struct Side {
    int distance = 0, rows = 0, step = 0;
    Fix slope = 0;
    uint32_t part = 0x80000000, partStep = 0;

    Side(int x0, int y0, int x1, int y1, int width) : distance(x1 - x0), rows(y1 - y0) {
        if (rows > 0) slope = (Fix)((uint32_t)distance * (uint32_t)(ONE / rows));  // 1 / rows is cut off first
        partStep = (uint32_t)slope << 16;
        step = (slope >> 16) + width;
    }
    bool down(int& at) {  // true when it went one further than a whole step
        part += partStep;
        const bool carry = part < partStep;
        at += step + carry;
        return carry;
    }
};

// Something that changes evenly over a triangle.
struct Slope {
    Fix now = 0, right = 0, down = 0;  // `down` goes along the long side

    void next(bool carry) { now = sum(now, down, carry ? right : 0); }
};

struct Triangle {
    const Point *a, *b, *c;  // from the top down
    int xa, ya, xb, yb, xc, yc;
    Side whole, upper, lower;
    int area;  // twice, and negative when b is on the left

    Triangle(const Point* p, const Point* q, const Point* r, int width)
        : a(p), b(q), c(r), xa(p->x >> 16), ya(p->y >> 16), xb(q->x >> 16), yb(q->y >> 16), xc(r->x >> 16),
          yc(r->y >> 16), whole(xa, ya, xc, yc, width), upper(xa, ya, xb, yb, width), lower(xb, yb, xc, yc, width),
          area((int)((int64_t)upper.distance * whole.rows - (int64_t)whole.distance * upper.rows)) {}

    int64_t across(Fix ab, Fix ac) const { return (int64_t)ab * whole.rows - (int64_t)ac * upper.rows; }
    int64_t along(Fix ab, Fix ac) const { return (int64_t)ac * upper.distance - (int64_t)ab * whole.distance; }
};

// Down a triangle, half by half: `row(from, to)` for each row, `next(carry)` after it.
template <class Row, class Next>
void eachRow(Triangle& t, int width, Row row, Next next) {
    int from = t.xa + t.ya * width, to = from;
    for (int half = 0; half < 2; half++) {
        Side& side = half ? t.lower : t.upper;
        if (half) to = t.xb + t.yb * width;
        for (int n = side.rows; n > 0; n--) {
            row(from, to);
            side.down(to);
            next(t.whole.down(from));
        }
    }
}

// How far one row or column of a picture is, and how much of the next one.
struct Texel {
    int whole = 0;  // 0 to size - 1
    uint32_t part = 0;

    Texel() = default;
    Texel(Fix a, int size) : part((uint32_t)a << 16) {
        whole = (a >> 16) % size;
        if (whole < 0) whole += size;
    }
    void add(const Texel& step, int size) {
        part += step.part;
        whole += step.whole + (part < step.part);
        if (whole >= size) whole -= size;
    }
};

class Painter {
  public:
    Painter(const Target& t, const uint8_t* shades) : to_(t), shades_(shades) {}

    // Lit when there are shades in the points.
    void textured(const TextureMap& map, bool lit, const Point& a, const Point& b, const Point& c) const {
        if (lit && map.w == 256 && map.h == 256 && map.px.size() >= 256 * 256) return drawLarge(map, a, b, c);
        if (map.w <= 0 || map.h <= 0 || map.px.size() < (size_t)map.w * (size_t)map.h) return;
        lit ? drawTextured<true>(map, a, b, c) : drawTextured<false>(map, a, b, c);
    }
    void flat(uint8_t colour, const Point& a, const Point& b, const Point& c) const;
    void line(const Point& from, const Point& to) const;

  private:
    Target to_;
    const uint8_t* shades_;

    template <bool LIT>
    void drawTextured(const TextureMap& map, const Point& a, const Point& b, const Point& c) const;
    void drawLarge(const TextureMap& map, const Point& a, const Point& b, const Point& c) const;
    void nearer(int at, uint32_t z, uint8_t colour) const {
        if (!to_.has(at) || z >> 16 >= to_.depth[at]) return;
        to_.depth[at] = (uint16_t)(z >> 16);
        to_.picture[at] = colour;
    }
};

Fix quotient(int64_t v, int by) {
    const uint64_t size = v < 0 ? 0 - (uint64_t)v : (uint64_t)v;
    const uint32_t d = by < 0 ? 0 - (uint32_t)by : (uint32_t)by;
    if (size >> 32 >= d) return 0;
    const Fix r = (Fix)(uint32_t)(size / d);
    return (v < 0) != (by < 0) ? negative(r) : r;
}

template <bool LIT>
void Painter::drawTextured(const TextureMap& map, const Point& p, const Point& q, const Point& r) const {
    const Point *a = &p, *b = &q, *c = &r;
    if (a->y > b->y) {
        if (b->y > c->y) std::swap(a, c);
        else {
            std::swap(a, b);
            if (b->y > c->y) std::swap(b, c);
        }
    } else if (b->y > c->y) {
        std::swap(b, c);
        if (a->y > b->y) std::swap(a, b);
    }
    Triangle t(a, b, c, to_.w);
    if (t.area == 0) return;
    // Which way the picture is walked is found out once, and wrong for a row where the sides cross. As in the original.
    const bool rightwards = (t.upper.rows && t.upper.slope >= t.whole.slope) ||
                            (t.lower.rows && t.lower.slope < t.whole.slope);

    auto slope = [&](Fix va, Fix vb, Fix vc) {
        Slope s;
        const Fix ab = subtract(vb, va), ac = subtract(vc, va);
        s.right = quotient(t.across(ab, ac), t.area);
        s.now = add(va, s.right / 2);
        s.down = add((Fix)((uint32_t)(t.whole.slope >> 16) * (uint32_t)s.right), quotient(t.along(ab, ac), t.area));
        return s;
    };
    auto value = [&](Along i) { return slope(a->at[i], b->at[i], c->at[i]); };
    Slope z = slope((Fix)a->z, (Fix)b->z, (Fix)c->z), shade, u = value(U), v = value(V);
    if (LIT) shade = value(SHADE);

    const int w = map.w, h = map.h;
    Texel rowU(u.now, w), rowV(v.now, h);
    const Texel uDown[2] = {{u.down, w}, {add(u.down, u.right), w}};
    const Texel vDown[2] = {{v.down, h}, {add(v.down, v.right), h}};
    const Texel uStep(rightwards ? u.right : negative(u.right), w), vStep(rightwards ? v.right : negative(v.right), h);
    const uint8_t* const texels = map.px.data();

    auto row = [&](int from, int to) {
        Texel tu = rowU, tv = rowV;
        uint32_t zNow = (uint32_t)z.now, light = (uint32_t)shade.now;
        auto dot = [&](int at) {
            const uint8_t texel = texels[tu.whole + tv.whole * w];
            if (!texel || !to_.has(at) || to_.depth[at] < zNow >> 16) return;
            to_.depth[at] = (uint16_t)(zNow >> 16);
            to_.picture[at] = LIT ? shades_[std::min<uint32_t>(light >> 16 & 0xff, SHADES - 1) << 8 | texel] : texel;
        };
        auto next = [&] { tu.add(uStep, w), tv.add(vStep, h); };
        for (int at = from; at < to; at++) {
            dot(at);
            zNow += (uint32_t)z.right, light += (uint32_t)shade.right;
            next();
        }
        for (int at = from; at > to;) {
            zNow -= (uint32_t)z.right, light -= (uint32_t)shade.right;
            next();
            dot(--at);
        }
    };
    eachRow(t, to_.w, row, [&](bool carry) {
        z.next(carry);
        if (LIT) shade.next(carry);
        rowU.add(uDown[carry], w), rowV.add(vDown[carry], h);
    });
}

// The corners from the top down, in the order the simple triangles have them where two are equally high.
Triangle simpleTriangle(const Point& p, const Point& q, const Point& r, int width) {
    const Point *a = &p, *b = &q, *c = &r;
    if (a->y > b->y) {
        if (c->y <= b->y) std::swap(a, c);
        else {
            std::swap(a, b);
            if (b->y > c->y) std::swap(b, c);
        }
    } else if (b->y > c->y) {
        std::swap(b, c);
        if (a->y > b->y) std::swap(a, b);
    }
    return {a, b, c, width};
}

// How a value changes over one of those.
Slope simpleSlope(const Triangle& t, Fix va, Fix vb, Fix vc) {
    const bool rightwards = t.area >= 0;
    // One that does not fit is cut off here, not 0.
    auto gradient = [&](int64_t v) {
        const uint64_t size = v < 0 ? 0 - (uint64_t)v : (uint64_t)v;
        const uint32_t d = rightwards ? (uint32_t)t.area : 0 - (uint32_t)t.area;
        if (size >> 32 >= d) return (Fix)(uint32_t)size;
        const Fix f = (Fix)(uint32_t)(size / d);
        return (v < 0) == rightwards ? negative(f) : f;
    };
    const Fix ab = subtract(vb, va), ac = subtract(vc, va);
    Slope s;
    s.right = gradient(t.across(ab, ac));
    s.now = sum(va, s.right >> 1, s.right & 1);
    s.down = add((Fix)((uint32_t)(t.whole.slope >> 16) * (uint32_t)s.right), gradient(t.along(ab, ac)));
    return s;
}

void Painter::flat(uint8_t colour, const Point& p, const Point& q, const Point& r) const {
    Triangle t = simpleTriangle(p, q, r, to_.w);
    if (t.whole.rows == 0) return;
    const bool rightwards = t.area >= 0;
    Slope z = simpleSlope(t, (Fix)t.a->z, (Fix)t.b->z, (Fix)t.c->z);
    eachRow(
        t, to_.w,
        [&](int from, int to) {
            uint32_t now = (uint32_t)z.now;
            if (rightwards)
                for (int at = from; at < to; at++, now += (uint32_t)z.right) nearer(at, now, colour);
            else
                for (int at = from; at > to;) nearer(--at, now -= (uint32_t)z.right, colour);
        },
        [&](bool carry) { z.next(carry); });
}

// With a picture of 256 x 256 the bytes of a place are enough to find a colour, and the original has a way of its own.
void Painter::drawLarge(const TextureMap& map, const Point& p, const Point& q, const Point& r) const {
    Triangle t = simpleTriangle(p, q, r, to_.w);
    if (t.whole.rows == 0) return;
    auto value = [&](Along i) { return simpleSlope(t, t.a->at[i], t.b->at[i], t.c->at[i]); };
    std::array<Slope, 4> all = {simpleSlope(t, (Fix)t.a->z, (Fix)t.b->z, (Fix)t.c->z), value(SHADE), value(U), value(V)};
    auto row = [&](int from, int to) {
        std::array<uint32_t, 4> now;
        for (size_t i = 0; i < 4; i++) now[i] = (uint32_t)all[i].now;
        auto dot = [&](int at) {
            const uint8_t texel = map.px[(now[3] >> 8 & 0xff00) | (now[2] >> 16 & 0xff)];
            if (!texel || !to_.has(at) || to_.depth[at] < now[0] >> 16) return;
            to_.depth[at] = (uint16_t)(now[0] >> 16);
            // On a triangle as thin as a line the light can be anything; the original then looks behind its table.
            const uint32_t light = now[1] >> 16 & 0xff;
            to_.picture[at] = light < SHADES ? shades_[light << 8 | texel] : 0;
        };
        if (t.area >= 0)
            for (int at = from; at < to; at++) {
                dot(at);
                for (size_t i = 0; i < 4; i++) now[i] += (uint32_t)all[i].right;
            }
        else
            for (int at = from; at > to;) {
                for (size_t i = 0; i < 4; i++) now[i] -= (uint32_t)all[i].right;
                dot(--at);
            }
    };
    eachRow(t, to_.w, row, [&](bool carry) {
        for (Slope& s : all) s.next(carry);
    });
}

void Painter::line(const Point& from, const Point& to) const {
    auto inside = [](int a, int size) { return std::clamp(a, ONE / 2 + 1, size * ONE + ONE / 2 - 1) - ONE / 2; };
    const Point *a = &from, *b = &to;
    int x = inside(a->x, to_.w), y = inside(a->y, to_.h), x2 = inside(b->x, to_.w), y2 = inside(b->y, to_.h);
    const bool flatter = std::abs(x2 - x) > std::abs(y2 - y);
    if (flatter ? x2 < x : y2 < y) std::swap(a, b), std::swap(x, x2), std::swap(y, y2);
    const int along = flatter ? x2 - x : y2 - y;
    if (along == 0) return;
    const Fix side = divide(flatter ? y2 - y : x2 - x, along), zStep = divide(subtract((Fix)b->z, (Fix)a->z), along),
              colourStep = divide(subtract(b->at[SHADE], a->at[SHADE]), along);
    Fix z = (Fix)a->z, colour = a->at[SHADE];
    int from16 = flatter ? x >> 16 : y >> 16, other = flatter ? y : x;
    for (const int end = flatter ? x2 >> 16 : y2 >> 16; from16 < end; from16++) {
        const int at = flatter ? from16 + (other >> 16) * to_.w : (other >> 16) + from16 * to_.w;
        nearer(at, (uint32_t)z, (uint8_t)((uint32_t)colour >> 16));
        other = add(other, side), z = add(z, zStep), colour = add(colour, colourStep);
    }
}

// ---- cutting off what is not on the screen ----

// How far along a cut is, from a point that is `inside` (0 or less) to one that is `outside`. The bits after the point
// that the number inside does not have are 1 for the original when it is negative.
Fix cutAt(Fix inside, Fix outside) {
    return (Fix)(((int64_t)inside * ONE | (inside < 0 ? 0xffff : 0)) / subtract(inside, outside));
}

Fix mixed(Fix from, Fix to, Fix part) { return add(from, mul(part, subtract(to, from))); }

std::array<Fix, VALUES> mixed(const std::array<Fix, VALUES>& from, const std::array<Fix, VALUES>& to, Fix part) {
    std::array<Fix, VALUES> r;
    for (size_t i = 0; i < VALUES; i++) r[i] = mixed(from[i], to[i], part);
    return r;
}

// How far a point is outside of a side, and more than 0 when it is.
Fix beyond(const std::array<Fix, VALUES>& p, Outside side) {
    switch (side) {
    case RIGHT: return subtract(p[X], p[W]);
    case LEFT: return subtract(negative(p[W]), p[X]);
    case ABOVE: return subtract(p[Y], p[W]);
    case BELOW: return subtract(negative(p[W]), p[Y]);
    case TOO_FAR: return subtract(negative(p[W]), p[Z]);
    default: return p[Z];
    }
}

// Puts a point that was cut exactly onto the side.
void settle(std::array<Fix, VALUES>& p, Outside side) {
    switch (side) {
    case RIGHT: p[X] = p[W]; break;
    case LEFT: p[X] = negative(p[W]); break;
    case ABOVE: p[Y] = p[W]; break;
    case BELOW: p[Y] = negative(p[W]); break;
    case TOO_FAR: p[Z] = negative(p[W]); break;
    default: p[Z] = 0; break;
    }
}

// A polygon with a corner more for each side that cuts it.
struct Polygon {
    std::array<std::array<Fix, VALUES>, 12> points;
    size_t count = 0;

    void cut(Outside side) {
        const Polygon old = *this;
        count = 0;
        const std::array<Fix, VALUES>* last = &old.points[old.count - 1];
        Fix before = beyond(*last, side);
        for (size_t i = 0; i < old.count; i++) {
            const std::array<Fix, VALUES>& p = old.points[i];
            const Fix now = beyond(p, side);
            if (now <= 0 && before > 0) push(mixed(p, *last, cutAt(now, before)), side);
            if (now > 0 && before <= 0) push(mixed(*last, p, cutAt(before, now)), side);
            if (now <= 0 && count < points.size()) points[count++] = p;
            last = &p;
            before = now;
        }
    }

  private:
    void push(std::array<Fix, VALUES> p, Outside side) {
        settle(p, side);
        if (count < points.size()) points[count++] = p;
    }
};

// Cuts a line at a side; false when nothing is left.
bool cutLine(Point& a, Point& b, Outside side) {
    const Fix first = beyond(a.at, side), second = beyond(b.at, side);
    if (first > 0 && second > 0) return false;
    if (first > 0) a.at = mixed(b.at, a.at, cutAt(second, first));
    if (second > 0) b.at = mixed(a.at, b.at, cutAt(first, second));
    return true;
}

}  // namespace

// ---- a scene ----

namespace {

class Scene {
  public:
    Scene(const uint8_t* shades, const Eye& eye, const Target& target, Matrix& toMesh);
    void drawAll(const std::vector<Instance*>& shown);

  private:
    Target target_;
    View view_;
    Painter painter_;
    Matrix toCamera_;    // from the world
    Matrix4 toScreen_;
    Vector lamp_;        // the direction of the light, for the camera
    Fix strength_;

    // Of the mesh that is being drawn.
    Matrix& toMesh_;     // from the camera
    Lamp light_;
    Vector eye_;
    Precise precise_;
    std::vector<Point> points_;
    std::vector<bool> used_;

    // `material` and `style` are what a node has that does not say otherwise.
    void draw(const Instance& i, const Matrix& toCamera, const Matrix4& toScreen, const Material& material, int style);
    void drawMesh(const Mesh& m, const Material& byDefault, int style, const Matrix& toCamera, const Matrix4& toScreen,
                  Seen seen);
    void drawGroup(const Mesh& m, const Mesh::Group& g, const Material& byDefault, const Matrix4& toScreen, bool whole);
    void place(const Mesh::Vertex& v, const Matrix4& toScreen, bool whole, Point& p) const;
    void paint(const Mesh::Vertex& v, const Material& m, bool turned, Point& p) const;
    void drawFace(const Mesh& m, const Mesh::Face& f, const Material& material, bool turned) const;
    void drawEdges(const Mesh& m, const Material& byDefault, const Matrix4& toScreen);
    void drawTriangle(const Material& m, uint8_t colour, const Point& a, const Point& b, const Point& c) const;
};

const Material& defaultMaterial() {
    static const Material m = [] {
        Material d;
        d.lit = true;
        d.ambient = fix(0.1), d.diffuse = fix(0.7), d.power = fix(20);
        d.range = 63;
        return d;
    }();
    return m;
}

Scene::Scene(const uint8_t* shades, const Eye& eye, const Target& target, Matrix& toMesh)
    : target_(target), view_(target.w, target.h), painter_(target, shades), strength_(eye.strength), toMesh_(toMesh) {
    invert(eye.camera, toCamera_);
    toScreen_ = toCamera_ * perspective(eye.field, eye.aspect, negative(eye.near), negative(eye.far));
    Matrix fromCamera;
    invert(eye.light * toCamera_, fromCamera);
    lamp_ = {fromCamera.m[0][2], fromCamera.m[1][2], fromCamera.m[2][2]};
}

void Scene::drawAll(const std::vector<Instance*>& shown) {
    for (const Instance* i : shown) draw(*i, toCamera_, toScreen_, defaultMaterial(), 0);
}

void Scene::draw(const Instance& i, const Matrix& toCamera, const Matrix4& toScreen, const Material& material,
                 int style) {
    const Material& ofRoot = i.root.material ? *i.root.material : material;
    if (i.root.style) style = i.root.style;
    const Matrix rootCamera = i.root.matrix * toCamera;
    const Matrix4 rootScreen = i.root.matrix * toScreen;
    for (const Instance* c : i.carried) draw(*c, rootCamera, rootScreen, ofRoot, style);
    for (size_t k : i.order) {
        const Node& n = i.parts[k];
        if (!n.shown || !n.mesh || n.mesh->groups.empty()) continue;
        const Matrix4 screen = n.matrix * rootScreen;
        const Seen seen = lookAt(n.mesh->low, n.mesh->high, screen);
        if (seen == Seen::Not) continue;
        drawMesh(*n.mesh, n.material ? *n.material : ofRoot, n.style ? n.style : style, n.matrix * rootCamera, screen,
                 seen);
    }
}

void Scene::drawMesh(const Mesh& m, const Material& byDefault, int style, const Matrix& toCamera,
                     const Matrix4& toScreen, Seen seen) {
    invert(toCamera, toMesh_);
    eye_ = row(toMesh_, 3);
    const Vector direction = normalised({dot(lamp_, row(toCamera, 0)), dot(lamp_, row(toCamera, 1)),
                                         dot(lamp_, row(toCamera, 2))});
    const Vector viewer = normalised(eye_);
    light_.half = normalised({add(direction.x, viewer.x), add(direction.y, viewer.y), add(direction.z, viewer.z)});
    light_.direction = scaled(direction, strength_);
    light_.strength = strength_;

    points_.assign(m.vertices.size(), {});
    used_.assign(m.vertices.size(), false);
    if (style == EDGES) return drawEdges(m, byDefault, toScreen);
    const bool whole = seen == Seen::Whole && precise_.set(toScreen, view_);
    for (const Mesh::Group& g : m.groups) drawGroup(m, g, byDefault, toScreen, whole);
}

void Scene::place(const Mesh::Vertex& v, const Matrix4& toScreen, bool whole, Point& p) const {
    const auto& m = toScreen.m;
    for (int i = 0; i < 4; i++)
        p.at[(size_t)i] = add(sum(mul(v.p.x, m[0][i]), mul(v.p.y, m[1][i]), mul(v.p.z, m[2][i])), m[3][i]);
    if (!whole) p.outside = outsideOf(p.at);
    if (!p.outside) view_.project(p);
}

void Scene::paint(const Mesh::Vertex& v, const Material& m, bool turned, Point& p) const {
    if (!m.map) {
        p.at[SHADE] = m.base * ONE;
        return;
    }
    p.at[U] = mul(mul(m.across, m.map->w * ONE), v.u);
    p.at[V] = mul(mul(m.down, m.map->h * ONE), v.v);
    if (!m.lit) return;
    int16_t n[3];
    for (int i = 0; i < 3; i++) n[i] = turned ? (int16_t)-v.normal[i] : v.normal[i];
    p.at[SHADE] = light_.shade(m, n, (SHADES - 1) * ONE);
}

void Scene::drawGroup(const Mesh& m, const Mesh::Group& g, const Material& byDefault, const Matrix4& toScreen,
                      bool whole) {
    enum : uint8_t { AWAY, FRONT, BACK };
    const Material& material = g.material ? *g.material : byDefault;
    std::array<uint8_t, 256> fewSides;
    std::vector<uint8_t> manySides;
    uint8_t* sides = fewSides.data();
    if (g.faces > fewSides.size()) manySides.resize(g.faces), sides = manySides.data();

    for (size_t i = 0; i < g.faces; i++) {
        const Mesh::Face& f = m.faces[g.firstFace + i];
        bool front;
        if (whole && !material.twoSided) {  // a face seen exactly from the side is left out only here
            const int16_t(&n)[3] = f.normal;
            const int64_t d = (int64_t)n[0] * eye_.x + (int64_t)n[1] * eye_.y + (int64_t)n[2] * eye_.z;
            front = (Fix)(d >> 15) > f.distance;
        } else {
            front = dot(f.normal, eye_) >= f.distance;
        }
        sides[i] = front ? FRONT : material.twoSided ? BACK : AWAY;
        if (sides[i] == AWAY) continue;
        for (uint16_t v : f.vertices) {
            used_[v] = true;
            (front ? points_[v].front : points_[v].back) = true;
        }
    }
    for (size_t v = g.firstVertex; v < g.firstVertex + g.vertices; v++) {
        if (!used_[v]) continue;
        if (whole && !material.twoSided)
            precise_.project(m.vertices[v].p, view_, points_[v]);
        else
            place(m.vertices[v], toScreen, whole, points_[v]);
        paint(m.vertices[v], material, !points_[v].front, points_[v]);
    }
    for (size_t i = 0; i < g.faces; i++)
        if (sides[i] != AWAY) drawFace(m, m.faces[g.firstFace + i], material, sides[i] == BACK);
}

void Scene::drawTriangle(const Material& m, uint8_t colour, const Point& a, const Point& b, const Point& c) const {
    if (m.map)
        painter_.textured(*m.map, m.lit, a, b, c);
    else
        painter_.flat(colour, a, b, c);
}

void Scene::drawFace(const Mesh& m, const Mesh::Face& f, const Material& material, bool turned) const {
    const Point* p[3] = {&points_[f.vertices[0]], &points_[f.vertices[1]], &points_[f.vertices[2]]};
    if (p[0]->outside & p[1]->outside & p[2]->outside) return;

    // A vertex that is seen from both sides has the light of its front.
    Point relit[3];
    if (turned && material.map)
        for (size_t i = 0; i < 3; i++) {
            if (!p[i]->front) continue;
            relit[i] = *p[i];
            paint(m.vertices[f.vertices[i]], material, true, relit[i]);
            p[i] = &relit[i];
        }
    uint8_t colour = 0;
    if (!material.map) {
        colour = (uint8_t)(material.lit ? light_.shade(material, f.normal, material.range * ONE) / ONE + material.base
                                        : material.base);
    } else if (material.lit && material.flat) {
        int16_t n[3];
        for (int i = 0; i < 3; i++) n[i] = turned ? (int16_t)-f.normal[i] : f.normal[i];
        const Fix light = light_.shade(material, n, (SHADES - 1) * ONE) / ONE * ONE;
        for (size_t i = 0; i < 3; i++) {
            if (p[i] != &relit[i]) relit[i] = *p[i];
            relit[i].at[SHADE] = light;
            p[i] = &relit[i];
        }
    }

    const unsigned outside = p[0]->outside | p[1]->outside | p[2]->outside;
    if (!outside) return drawTriangle(material, colour, *p[0], *p[1], *p[2]);
    Polygon polygon;
    for (const Point* q : p) polygon.points[polygon.count++] = q->at;
    for (Outside side : {TOO_NEAR, TOO_FAR, RIGHT, LEFT, ABOVE, BELOW}) {
        if (outside & side) polygon.cut(side);
        if (polygon.count < 3) return;
    }
    std::array<Point, 12> corners;
    for (size_t i = 0; i < polygon.count; i++) {
        corners[i].at = polygon.points[i];
        view_.project(corners[i]);
    }
    for (size_t i = 2; i < polygon.count; i++) drawTriangle(material, colour, corners[0], corners[i - 1], corners[i]);
}

void Scene::drawEdges(const Mesh& m, const Material& byDefault, const Matrix4& toScreen) {
    struct Edge {
        uint16_t from, to;
        bool shown;
    };
    std::vector<Edge> edges(m.edges);
    for (const Mesh::Group& g : m.groups) {
        const Material& material = g.material ? *g.material : byDefault;
        for (size_t i = g.firstFace; i < g.firstFace + g.faces; i++) {
            const Mesh::Face& f = m.faces[i];
            if (!material.twoSided && dot(f.normal, eye_) <= f.distance) continue;
            for (size_t k = 0; k < 3; k++)
                if (!(f.hidden >> k & 1)) edges[f.edges[k]] = {f.vertices[k], f.vertices[(k + 1) % 3], true};
        }
        for (size_t v = g.firstVertex; v < g.firstVertex + g.vertices; v++) {
            place(m.vertices[v], toScreen, false, points_[v]);
            paint(m.vertices[v], material, false, points_[v]);
        }
    }
    for (const Edge& e : edges) {
        if (!e.shown) continue;
        Point a = points_[e.from], b = points_[e.to];
        if (a.outside & b.outside) continue;
        if (const unsigned outside = a.outside | b.outside) {
            bool left = true;
            for (Outside side : {RIGHT, LEFT, ABOVE, BELOW, TOO_NEAR, TOO_FAR})
                if (left && outside & side) left = cutLine(a, b, side);
            if (!left) continue;
            view_.project(a), view_.project(b);
        }
        painter_.line(a, b);
    }
}

// The angle of a side, in the original by way of floating point and a constant for 65536 / 2 pi that is cut.
Angle angleOf(Fix opposite, Fix adjacent) {
    const double radians = std::atan2(opposite / 65536.0, adjacent / 65536.0);
    return (Angle)((int64_t)(int)(radians * 65536) * 10430 >> 16);
}

}  // namespace

Matrix Camera::matrix() const {
    const Fix x = subtract(place.x, target.x), y = subtract(place.y, target.y), z = subtract(place.z, target.z);
    const Angle yaw = angleOf(x, z), pitch = angleOf(y, length(x, z));
    Matrix m = Matrix::turnedY(yaw);
    m.turnXFirst((Angle)-pitch);
    m.turnZFirst((Angle)-roll);

    // The axes are made square to each other again.
    const Vector ahead = normalised(row(m, 2)), side = normalised(cross(row(m, 1), ahead));
    setRow(m, 0, side), setRow(m, 1, cross(ahead, side)), setRow(m, 2, ahead);
    m.setPlace(place);
    return m;
}

void Renderer::draw(const std::vector<Instance*>& shown, const uint8_t* shades, const Eye& eye, Canvas& picture,
                    std::vector<uint16_t>& depth) {
    const size_t size = (size_t)picture.w * (size_t)picture.h;
    if (size == 0 || picture.px.size() < size) return;
    if (depth.size() < size) depth.resize(size, 0xffff);
    Scene(shades, eye, {picture.px.data(), depth.data(), picture.w, picture.h}, toMesh_).drawAll(shown);
}

void Renderer::draw(const ModelStore& models, const Camera& camera, const Light& light, Canvas& picture,
                    std::vector<uint16_t>& depth) {
    draw(models.shown(), models.shades(),
         {camera.matrix(), Matrix::euler(light.x, light.y, 0), light.distance ? reciprocal(light.distance) : 0,
          camera.field, ASPECT, camera.near, camera.far},
         picture, depth);
}

Renderer::Seen Renderer::project(const Camera& camera, const Vector& p) {
    Matrix toCamera;
    invert(camera.matrix(), toCamera);
    const Vector v = toCamera.apply(p);
    const Matrix4 m = perspective(camera.field, ASPECT, camera.near, camera.far);
    return {mul(v.x, m.m[0][0]), mul(v.y, m.m[1][1]), add(mul(v.z, m.m[2][2]), m.m[3][2]), negative(v.z)};
}

}  // namespace foot
