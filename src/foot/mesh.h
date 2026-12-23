// What the models are made of, for the files that load and draw them.
#pragma once
#include <string>
#include <vector>

#include "../data.h"
#include "fixed.h"

namespace foot {

struct TextureMap {
    std::string name;
    int w = 0, h = 0;
    Bytes px;  // colour 0 is transparent
};

struct Material {
    std::string name;
    const TextureMap* map = nullptr;
    bool lit = false, twoSided = false;
    bool flat = false;  // a face has the same light everywhere
    Fix ambient = 0, diffuse = 0, shine = 0, power = 0;
    Fix across = ONE, down = ONE;  // how often the picture repeats; negative is mirrored
    int base = 0, range = 0;       // colours of a surface without a picture
    int rank = 0;                  // surfaces are drawn in this order
};

struct Mesh {
    struct Vertex {
        Vector p;
        Fix u = 0, v = 0;
        int16_t normal[3] = {};  // 32767 is 1
    };
    struct Face {
        uint16_t vertices[3], edges[3];
        uint8_t hidden;  // edges that are not drawn, a bit each
        uint16_t smoothing;
        const Material* material;
        int16_t normal[3];
        Fix distance;  // of its plane from the origin
    };
    struct Group {  // everything of one material
        const Material* material;
        size_t firstFace, faces, firstVertex, vertices;
    };
    std::string name;
    std::vector<Vertex> vertices;
    std::vector<Face> faces;
    std::vector<Group> groups;
    size_t edges = 0;
    Vector low, high;  // the box around it
};

// Works out normals, edges and groups. Vertices are split where the material, the place in the picture or the normal of
// their faces differ, and put together where nothing does.
void prepare(Mesh& m);

// The 3D library's files. `name` is for the message of the std::runtime_error when one makes no sense.
std::vector<TextureMap> readPictures(const Bytes& file, const std::string& name);

struct NamedMesh {
    Mesh mesh;  // as in the file, before prepare()
    std::vector<std::string> materials;
    std::vector<uint16_t> ofFaces;  // 0 is none, 1 the first of `materials`
};
std::vector<NamedMesh> readMeshes(const Bytes& file, const std::string& name);

}  // namespace foot
