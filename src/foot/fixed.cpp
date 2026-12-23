// The 3D library's arithmetic (see the notice in render.cpp). Every rounding in here is the original's.
#include "fixed.h"

#include <array>
#include <cmath>
#include <numbers>

namespace foot {

namespace {

// 256 steps to a turn, cut towards 0; the last quarter is there twice so that a cosine is a sine further on.
struct Tables {
    std::array<int16_t, 322> sine{};
    std::array<int16_t, 257> arcSine{};  // of -1 to 1

    Tables() {
        for (size_t i = 0; i < sine.size(); i++)
            sine[i] = (int16_t)(std::sin((double)i * std::numbers::pi / 128) * 32767);
        for (size_t i = 0; i < arcSine.size(); i++)
            arcSine[i] = (int16_t)(std::asin(((double)i - 128) / 128) * 32768 / std::numbers::pi);
        arcSine[0]++;  // so in the original
    }
};

const Tables& tables() {
    static const Tables t;
    return t;
}

// Between two entries of a table, by the low byte.
int16_t between(const int16_t* entry, int part) { return (int16_t)(entry[0] + ((entry[1] - entry[0]) * part >> 8)); }

Fix subtract(Fix a, Fix b) { return (Fix)((uint32_t)a - (uint32_t)b); }
Fix sum(Fix a, Fix b, Fix c) { return add(add(a, b), c); }

// The root bit by bit in 32-bit registers, which are too small for lengths over 16384.
Fix root(uint64_t square) {
    uint32_t rest = 0, odd = 0, result = 0;
    for (int i = 0; i < 32; i++, square <<= 2) {
        rest = rest << 2 | (uint32_t)(square >> 62);
        result <<= 1;
        odd <<= 1;
        if (odd >= rest) continue;
        rest -= odd + 1;
        odd += 2;
        result++;
    }
    return (Fix)result;
}

uint64_t square(Fix a) { return (uint64_t)((int64_t)a * a); }

}  // namespace

Fix sine(Angle a) { return between(&tables().sine[a >> 8], a & 0xff) * 2; }
Fix cosine(Angle a) { return between(&tables().sine[(size_t)(a >> 8) + 64], a & 0xff) * 2; }

Angle arcSine(Fix a) {
    const uint32_t place = (uint32_t)a + 0x8000;
    return (Angle)between(&tables().arcSine[place >> 8 & 0xff], (int)(place & 0xff));
}

Fix length(Fix a, Fix b) { return root(square(a) + square(b)); }
Fix length(Fix a, Fix b, Fix c) { return root(square(a) + square(b) + square(c)); }

// ---- matrices ----

Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix r;
    for (int row = 0; row < 4; row++)
        for (int i = 0; i < 3; i++) {
            const Fix* v = a.m[row];
            r.m[row][i] = sum(mul(v[0], b.m[0][i]), mul(v[1], b.m[1][i]), mul(v[2], b.m[2][i]));
            if (row == 3) r.m[row][i] = add(r.m[row][i], b.m[3][i]);
        }
    return r;
}

Matrix Matrix::turnedY(Angle a) {
    const Fix s = sine(a), c = cosine(a);
    return {{{c, 0, -s}, {0, ONE, 0}, {s, 0, c}, {0, 0, 0}}};
}

Matrix Matrix::turnedZ(Angle a) {
    const Fix s = sine(a), c = cosine(a);
    return {{{c, s, 0}, {-s, c, 0}, {0, 0, ONE}, {0, 0, 0}}};
}

Matrix Matrix::euler(Angle x, Angle y, Angle z) {
    const Angle ax = (Angle)-x, ay = (Angle)-y, az = (Angle)-z;
    const Fix cx = cosine(ax), cy = cosine(ay), cz = cosine(az), sx = sine(ax), sy = sine(ay), sz = sine(az);
    const Fix cc = mul(cz, cx), cs = mul(cz, sx), sc = mul(sz, cx), ss = mul(sz, sx);
    Matrix r;
    r.m[2][2] = mul(cy, cx), r.m[1][2] = mul(sy, sc) - cs, r.m[0][2] = mul(sy, cc) + ss;
    r.m[2][1] = mul(cy, sx), r.m[1][1] = mul(sy, ss) + cc, r.m[0][1] = mul(sy, cs) - sc;
    r.m[2][0] = -sy, r.m[1][0] = mul(cy, sz), r.m[0][0] = mul(cy, cz);
    return r;
}

void Matrix::turnXFirst(Angle a) {
    const Fix s = sine(a), c = cosine(a);
    *this = Matrix{{{ONE, 0, 0}, {0, c, s}, {0, -s, c}, {0, 0, 0}}} * *this;
}

void Matrix::turnZFirst(Angle a) { *this = turnedZ(a) * *this; }

void Matrix::scaleFirst(Fix x, Fix y, Fix z) { *this = scaled(x, y, z) * *this; }

void Matrix::turnYLast(Angle a) { *this = *this * turnedY(a); }

Vector Matrix::apply(const Vector& p) const {
    auto along = [&](int i) {
        return add(sum(mul(p.x, m[0][i]), mul(p.y, m[1][i]), mul(p.z, m[2][i])), m[3][i]);
    };
    return {along(0), along(1), along(2)};
}

Matrix inverse(const Matrix& a) {
    Matrix r;
    for (int row = 0; row < 3; row++)
        for (int i = 0; i < 3; i++) r.m[row][i] = a.m[i][row];
    for (int i = 0; i < 3; i++)
        r.m[3][i] = subtract(0, sum(mul(a.m[3][0], r.m[0][i]), mul(a.m[3][1], r.m[1][i]), mul(a.m[3][2], r.m[2][i])));
    return r;
}

// ---- directions and curves ----

// The angle of a direction, 0 along z and a quarter along x. So close to an axis that the quotient is 1 it is a half
// turn off, as in the original.
static Angle direction(Fix x, Fix z) {
    auto part = [&](Fix side) { return arcSine(divide(side < 0 ? subtract(0, side) : side, length(x, z)) / 2); };
    if (x >= 0 && z > 0) return part(x);
    if (x > 0 && z <= 0) return (Angle)(part(z) + 0x4000);
    if (x < 0 && z >= 0) return (Angle)(part(z) + 0xc000);
    if (x <= 0 && z < 0) return (Angle)(part(x) + 0x8000);
    return 0;
}

Way way(Fix fromX, Fix fromZ, Fix toX, Fix toZ) {
    const Fix x = subtract(toX, fromX), z = subtract(toZ, fromZ);
    return {(Angle)(TURN_HALF - direction(x, z)), length(x, z)};
}

int turnBetween(Angle a, Angle b) {
    const int turn = (int)a - (int)b;
    if (turn > 0x8000) return turn - 0x10000;
    return turn < -0x8000 ? turn + 0x10000 : turn;
}

Fix spline(Angle t, const Fix (&points)[4]) {
    const uint32_t t1 = t, t2 = t1 * t1 >> 16, t3 = t2 * t1 >> 16, sixth = (t3 << 16) / 6 >> 16;
    const Fix weight[4] = {(Fix)(0x2aaa + (t2 >> 1) - sixth - (t1 >> 1)), (Fix)((t3 >> 1) + 0xaaaa - t2),
                           (Fix)((t2 >> 1) + (t1 >> 1) + 0x2aaa - (t3 >> 1)), (Fix)sixth};
    Fix r = 0;
    for (int i = 0; i < 4; i++) r = add(r, mul(weight[i], points[i]));
    return r;
}

}  // namespace foot
