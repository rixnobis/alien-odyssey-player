// Draws the models into a room's picture, against the room's own depth: the 3D library of the original in as far as the
// game uses it, bit for bit. See the notice in render.cpp.
#pragma once
#include <vector>

#include "../picture.h"
#include "models.h"

namespace foot {

struct Camera {
    Vector place, target;
    Angle field = 0, roll = 0;  // field: how much it sees from top to bottom
    Fix near = ONE, far = fix(3000);
    Matrix matrix() const;  // from the camera to the world, turned by way of arc tangents as in the original
};

struct Light {
    Angle x = 0, y = 0;
    Fix distance = ONE;  // the larger the darker
};

// The same for the library: where the camera and the light are as matrices.
struct Eye {
    Matrix camera, light;  // the light comes from along z
    Fix strength = ONE;
    Angle field = 0;
    Fix aspect = ONE, near = ONE, far = ONE;
};

class Renderer {
  public:
    static constexpr Fix ASPECT = 0x14fdf;
    // `depth` has a number for each pixel, 0xffff is the farthest.
    void draw(const ModelStore& models, const Camera& camera, const Light& light, Canvas& picture,
              std::vector<uint16_t>& depth);
    // `shades`: 64 rows of 256.
    void draw(const std::vector<Instance*>& shown, const uint8_t* shades, const Eye& eye, Canvas& picture,
              std::vector<uint16_t>& depth);
    // Where a place in the world is for this camera, before the division by w.
    struct Seen {
        Fix x, y, z, w;
    };
    static Seen project(const Camera& camera, const Vector& p);

  private:
    Matrix toMesh_;  // of the last mesh; one that is squashed flat gets it too, as in the original
};

}  // namespace foot
