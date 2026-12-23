// Numbers as the parts on foot have them: 16.16 fixed point for places and lengths, 16 bits for angles, and the 3D
// library's own sines, roots and matrices, because the last bit decides where somebody stands a minute later.
#pragma once
#include <cstdint>

namespace foot {

using Fix = int32_t;     // 16.16
using Angle = uint16_t;  // 65536 is a full turn, but the game counts 0xfff0 when it turns something around

constexpr Fix ONE = 0x10000;
constexpr Fix fix(double v) { return (Fix)(v * 65536); }
constexpr Angle TURN_HALF = 0x7ff8, TURN_QUARTER = 0x3ffc, TURN_EIGHTH = 0x1ffe;

inline Fix mul(Fix a, Fix b) { return (Fix)((int64_t)a * b >> 16); }
inline Fix divide(Fix a, Fix b) { return (Fix)(((int64_t)a << 16) / b); }
inline Fix add(Fix a, Fix b) { return (Fix)((uint32_t)a + (uint32_t)b); }  // wraps
inline int whole(Fix a) { return a / ONE; }                               // towards 0

Fix sine(Angle a);
Fix cosine(Angle a);
Angle arcSine(Fix a);  // of half the sine, 0x8000 for 1
Fix length(Fix a, Fix b);
Fix length(Fix a, Fix b, Fix c);

struct Vector {
    Fix x = 0, y = 0, z = 0;  // y is up
};

// Rows are the axes, the last one is the place: point * matrix.
struct Matrix {
    Fix m[4][3] = {{ONE, 0, 0}, {0, ONE, 0}, {0, 0, ONE}, {0, 0, 0}};

    static Matrix turnedY(Angle a);
    static Matrix turnedZ(Angle a);
    static Matrix moved(const Vector& v) { return {{{ONE, 0, 0}, {0, ONE, 0}, {0, 0, ONE}, {v.x, v.y, v.z}}}; }
    static Matrix scaled(Fix x, Fix y, Fix z) { return {{{x, 0, 0}, {0, y, 0}, {0, 0, z}, {0, 0, 0}}}; }
    static Matrix euler(Angle x, Angle y, Angle z);  // the order the animations and the lights have them in
    Vector place() const { return {m[3][0], m[3][1], m[3][2]}; }
    void setPlace(const Vector& v) { m[3][0] = v.x, m[3][1] = v.y, m[3][2] = v.z; }
    // Puts something before what the matrix does, or after it.
    void turnXFirst(Angle a);
    void turnZFirst(Angle a);
    void scaleFirst(Fix x, Fix y, Fix z);
    void turnYLast(Angle a);
    Vector apply(const Vector& p) const;  // a point
};
Matrix operator*(const Matrix& a, const Matrix& b);  // first a, then b
Matrix inverse(const Matrix& a);                     // of one that only turns and moves

// From one place on the floor to another. A yaw looks along (sine, -cosine) of x and z.
struct Way {
    Angle yaw;
    Fix distance;
};
Way way(Fix fromX, Fix fromZ, Fix toX, Fix toZ);

int turnBetween(Angle a, Angle b);          // a - b, as -0x8000 to 0x8000
Fix spline(Angle t, const Fix (&points)[4]);  // a uniform cubic one; t goes from the second point to the third

}  // namespace foot
