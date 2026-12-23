#include "models.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <stdexcept>

#include "../program.h"
#include "mesh.h"

namespace foot {

namespace {

const std::string PROGRAM = "3DGAME.EXE", FOLDER = "BRENDER/";

// The program's list of models: a name, how many of it are there from the start.
constexpr uint32_t LIST = 0xbaa00;
constexpr uint32_t LIST_ENTRY = 0x35, LIST_PRELOAD = 5;
constexpr size_t KINDS = (size_t)Models::COUNT;

// ---- the 3D library's files ----

// Big-endian; past the end it is all 0.
class Reader {
  public:
    explicit Reader(const Bytes& b) : b_(b) {}
    bool more(size_t n = 1) const { return at_ + n <= b_.size(); }
    uint8_t byte() { return at_ < b_.size() ? b_[at_++] : 0; }
    uint16_t word() {
        const int high = byte();
        return (uint16_t)(high << 8 | byte());
    }
    uint32_t number() {
        const uint32_t high = word();
        return high << 16 | word();
    }
    Fix real() {
        const uint32_t bits = number();
        float f;
        std::memcpy(&f, &bits, 4);
        return f > -32768 && f < 32768 ? fix(f) : INT32_MIN;  // some places in pictures are nonsense in the files
    }
    std::string text() {
        std::string s;
        while (const char c = (char)byte()) s += c;
        return s;
    }
    Bytes bytes(size_t n) {
        n = std::min(n, b_.size() - at_);
        at_ += n;
        return Bytes(b_.begin() + (long)(at_ - n), b_.begin() + (long)at_);
    }

  private:
    const Bytes& b_;
    size_t at_ = 0;
};

enum Chunk : uint32_t {
    PICTURE = 3, MATERIAL = 4, HEAD = 0x12, OFFSET = 0x15, MATERIAL_NAMES = 0x16, VERTICES = 0x17, PLACES = 0x18,
    FACE_MATERIALS = 0x1a, MATERIAL_PICTURE = 0x1c, OPACITY = 0x1d, BLEND = 0x1e, SHADES = 0x1f, SCREEN = 0x20,
    PIXELS = 0x21, FACES = 0x35, MODEL = 0x36
};

// Calls `chunk(kind, reader)` for all of a file. The lengths in the files are wrong, so each has to be read to its end.
template <class F>
void eachChunk(const Bytes& file, const std::string& name, F chunk) {
    Reader r(file);
    while (r.more(8)) {
        const uint32_t kind = r.number();
        r.number();
        if (kind == HEAD) r.number(), r.number();
        else if (kind != 0 && !chunk(kind, r)) throw std::runtime_error("Not a file of this game: " + name);
    }
}

std::vector<TextureMap> readPictures(const Bytes& file, const std::string& name) {
    std::vector<TextureMap> maps;
    eachChunk(file, name, [&](uint32_t kind, Reader& r) {
        if (kind == PICTURE) {
            TextureMap m;
            r.byte(), r.word();
            m.w = r.word(), m.h = r.word();
            r.number();
            m.name = r.text();
            maps.push_back(std::move(m));
            return true;
        }
        if (kind != PIXELS || maps.empty()) return false;
        const size_t count = r.number(), size = r.number();
        maps.back().px = r.bytes(count * size);
        return maps.back().px.size() == count * size;
    });
    return maps;
}

// Which picture a material has is a name until the material is used.
struct NamedMaterial {
    Material material;
    std::string map;
};

std::vector<NamedMaterial> readMaterials(const Bytes& file, const std::string& name) {
    enum { LIT = 1, TWO_SIDED = 0x1000 };
    std::vector<NamedMaterial> all;
    eachChunk(file, name, [&](uint32_t kind, Reader& r) {
        if (kind == MATERIAL) {
            Material m;
            r.number();
            m.ambient = r.real(), m.diffuse = r.real(), m.shine = r.real();
            m.power = r.real();
            const int flags = r.word();
            m.lit = flags & LIT, m.twoSided = flags & TWO_SIDED;
            Fix transform[6];
            for (Fix& f : transform) f = r.real();
            m.across = transform[0], m.down = transform[3];
            m.base = r.byte(), m.range = r.byte();
            m.name = r.text();
            all.push_back({std::move(m), {}});
            return true;
        }
        if (all.empty()) return false;
        const std::string other = r.text();
        if (kind == MATERIAL_PICTURE) all.back().map = other;
        return kind >= MATERIAL_PICTURE && kind <= SCREEN;
    });
    return all;
}

struct NamedMesh {
    Mesh mesh;
    std::vector<std::string> materials;
    std::vector<uint16_t> ofFaces;  // 0 is none, 1 the first of `materials`
};

void readFaces(Mesh& m, Reader& r) {
    for (uint32_t n = r.number(); n > 0 && r.more(); n--) {
        Mesh::Face f{};
        for (uint16_t& v : f.vertices) v = r.word();
        f.smoothing = r.word();
        if (f.smoothing == 0) f.smoothing = 0xffff;
        f.hidden = r.byte();
        for (uint16_t v : f.vertices)
            if (v >= m.vertices.size()) throw std::runtime_error("Wrong vertex in model " + m.name);
        m.faces.push_back(f);
    }
}

std::vector<NamedMesh> readMeshes(const Bytes& file, const std::string& name) {
    std::vector<NamedMesh> all;
    eachChunk(file, name, [&](uint32_t kind, Reader& r) {
        if (kind == MODEL) {
            r.word();
            all.emplace_back().mesh.name = r.text();
            return true;
        }
        if (all.empty()) return false;
        NamedMesh& m = all.back();
        switch (kind) {
        case MATERIAL_NAMES:
            for (uint32_t n = r.number(); n > 0 && r.more(); n--) m.materials.push_back(r.text());
            return true;
        case VERTICES:
            for (uint32_t n = r.number(); n > 0 && r.more(); n--) {
                Mesh::Vertex& v = m.mesh.vertices.emplace_back();
                v.p.x = r.real(), v.p.y = r.real(), v.p.z = r.real();
            }
            return true;
        case PLACES:
            for (uint32_t n = r.number(), i = 0; i < n && r.more(); i++) {
                const Fix u = r.real(), v = r.real();
                if (i < m.mesh.vertices.size()) m.mesh.vertices[i].u = u, m.mesh.vertices[i].v = v;
            }
            return true;
        case FACES:
            readFaces(m.mesh, r);
            return true;
        case FACE_MATERIALS: {
            const uint32_t n = r.number(), size = r.number();
            for (uint32_t i = 0; i < n && r.more(); i++) m.ofFaces.push_back(size == 1 ? r.byte() : r.word());
            return true;
        }
        case OFFSET:
            r.number(), r.number(), r.number();
            return true;
        default:
            return false;
        }
    });
    return all;
}

// ---- animations ----

struct Animation {
    enum Kind : uint32_t { ANGLES = 0, MATRICES = 1, ANGLES_LOW = 2 };  // the last one can go under the floor
    static constexpr int8_t HIDDEN = -128;
    uint32_t kind = ANGLES;
    int frames = 0;
    Fix scale[3] = {}, matrixScale = 0;
    Bytes body;   // five bytes for each frame
    Bytes parts;  // `size()` for each part, frame by frame

    size_t size() const { return kind == MATRICES ? 12 : 6; }
    bool place(const uint8_t* p, Matrix& m) const;  // false: not to be seen, `m` stays as it was
};

bool Animation::place(const uint8_t* p, Matrix& m) const {
    auto number = [&](int i) { return (int)(int8_t)p[i]; };
    const int at = kind == MATRICES ? 9 : 3;
    if (number(at) == HIDDEN) return false;
    if (kind == MATRICES) {
        for (int i = 0; i < 9; i++) m.m[i / 3][i % 3] = number(i) * matrixScale;
    } else {
        m = Matrix::euler((Angle)(p[0] << 8), (Angle)(p[1] << 8), (Angle)(p[2] << 8));
    }
    const int height = kind == ANGLES ? p[at + 1] : number(at + 1);
    m.setPlace({number(at) * scale[0], height * scale[1], number(at + 2) * scale[2]});
    return true;
}

std::vector<Animation> readAnimations(const Bytes& b, const std::vector<NamedMesh>& meshes, const std::string& name) {
    size_t at = 0;
    auto number = [&] { return u32at(b, (at += 4) - 4); };
    auto bytes = [&](size_t n) {
        if (n > b.size() || at > b.size() - n) throw std::runtime_error("File is cut off: " + name);
        at += n;
        return Bytes(b.begin() + (long)(at - n), b.begin() + (long)at);
    };
    if (number() != meshes.size()) throw std::runtime_error("Wrong number of models in animation file " + name);
    for (const NamedMesh& m : meshes) {
        const Bytes part = bytes(m.mesh.name.size() + 1);
        if (std::memcmp(part.data(), m.mesh.name.c_str(), part.size()) != 0)
            throw std::runtime_error("Model parts out of order in " + name);
    }
    std::vector<Animation> all;
    for (uint32_t n = number(); n > 0 && at < b.size(); n--) {
        Animation& a = all.emplace_back();
        a.kind = number();
        if (a.kind > Animation::ANGLES_LOW) throw std::runtime_error("Unknown animation in " + name);
        a.frames = (int)number();
        if (a.frames < 0 || a.frames > 0x10000) throw std::runtime_error("Animation too long in " + name);
        if (a.kind == Animation::MATRICES) a.matrixScale = (Fix)number();
        for (Fix& s : a.scale) s = (Fix)number();
        a.body = bytes((size_t)a.frames * 5);
        a.parts = bytes((size_t)a.frames * meshes.size() * a.size());
    }
    return all;
}

// Names are found whatever the case of their letters.
std::string upper(std::string s) {
    for (char& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

}  // namespace

// One entry of the list. The original loads a set when it is first asked for and drops it when nobody uses it any more
// and another one is needed. That can be seen: a model may borrow a material of another set, and has none for the
// faces when that one is not there.
struct ModelSet {
    std::string name;
    int preload = 0;
    std::vector<TextureMap> maps;
    std::vector<NamedMaterial> fileMaterials;
    std::vector<NamedMesh> fileMeshes;
    std::vector<Animation> animations;

    bool loaded = false;
    int users = 0, age = 0;  // age: when it was loaded, counted in sets
    std::vector<Material> materials;
    std::vector<Mesh> meshes;
    std::vector<Instance*> instances;  // the newest one first
};

// ---- instances ----

void Instance::start(int number, int from) {
    animation = number;
    frame = from;
}

static const Animation* animationOf(const Instance& i) {
    const std::vector<Animation>& all = i.set->animations;
    return i.animation >= 0 && (size_t)i.animation < all.size() ? &all[(size_t)i.animation] : nullptr;
}

int Instance::length() const {
    const Animation* a = animationOf(*this);
    return a ? a->frames : 0;
}

bool Instance::atEnd() const {
    return frame >= length();
}

void Instance::showPart(size_t part) {
    if (parts[part].shown) return;
    parts[part].shown = true;
    const auto at = std::find(order.begin(), order.end(), part);
    std::rotate(order.begin(), at, at + 1);
}

Step Instance::step() {
    if (atEnd()) frame = 0;
    const Animation* a = animationOf(*this);
    if (!a || frame < 0 || frame >= a->frames) {
        frame++;
        return {};
    }
    const uint8_t* p = a->parts.data() + (size_t)frame * parts.size() * a->size();
    for (size_t i = 0; i < parts.size(); i++, p += a->size())
        if (a->place(p, parts[i].matrix))
            showPart(i);
        else
            parts[i].shown = false;
    const uint8_t* b = a->body.data() + (size_t)frame * 5;
    auto along = [&](int i, int axis) { return (int8_t)b[i] * a->scale[axis]; };
    frame++;
    return {along(0, 0), along(1, 2), along(2, 0), along(3, 2), b[4]};
}

Node* Instance::part(const char* name) {
    for (Node& n : parts)
        if (n.mesh->name == name) return &n;
    return nullptr;
}

void Instance::showOnly(int part) {
    for (size_t i = 0; i < parts.size(); i++) parts[i].shown = false;
    if (part >= 0 && (size_t)part < parts.size()) showPart((size_t)part);
}

// ---- the store ----

ModelStore::ModelStore() = default;
ModelStore::~ModelStore() = default;

void ModelStore::load(const GameData& d) {
    Program program;
    if (!program.load(d, PROGRAM)) throw std::runtime_error("Missing or not a program: " + PROGRAM);
    sets_.clear(), all_.clear(), effects_.clear(), bodies_.clear(), shown_.clear();
    age_ = rank_ = 0;

    Bytes file;
    const std::string colours = FOLDER + "PAL_SHD.PIX";
    if (!d.load(colours, file)) throw std::runtime_error("Missing file: " + colours);
    for (TextureMap& m : readPictures(file, colours)) (m.name == "Palette" ? palette_ : shades_) = std::move(m.px);
    if (palette_.size() < 128 * 3 || shades_.size() < 64 * 256)
        throw std::runtime_error("Not a file of this game: " + colours);
    for (size_t i = 0; i < 128 * 3; i += 3) std::swap(palette_[i], palette_[i + 2]);  // the file has blue first

    for (uint32_t i = 0; i < KINDS; i++) {
        ModelSet& s = *sets_.emplace_back(std::make_unique<ModelSet>());
        const uint32_t entry = LIST + i * LIST_ENTRY;
        s.name = program.text((uint32_t)program.at(entry));
        s.preload = std::clamp(program.at(entry + LIST_PRELOAD), 0, 100);
        const std::string name = FOLDER + upper(s.name);
        // Some of the sets lack some of the files on the disc; the original takes that for empty ones.
        bool any = false;
        if (d.load(name + ".PIX", file)) any = true, s.maps = readPictures(file, name + ".PIX");
        if (d.load(name + ".MAT", file)) any = true, s.fileMaterials = readMaterials(file, name + ".MAT");
        if (d.load(name + ".DAT", file)) any = true, s.fileMeshes = readMeshes(file, name + ".DAT");
        if (d.load(name + ".AN2", file)) s.animations = readAnimations(file, s.fileMeshes, name + ".AN2");
        if (!any) throw std::runtime_error("Missing file: " + name + ".DAT");
        for (const NamedMaterial& m : s.fileMaterials) s.materials.push_back(m.material);
    }
    for (const auto& s : sets_)
        if (s->preload > 0) {
            open(*s);
            for (int i = 0; i < s->preload; i++) make(*s);
        }
}

// The sets that are there, the one that was loaded last first.
std::vector<ModelSet*> ModelStore::loaded() const {
    std::vector<ModelSet*> r;
    for (const auto& s : sets_)
        if (s->loaded) r.push_back(s.get());
    std::sort(r.begin(), r.end(), [](const ModelSet* a, const ModelSet* b) { return a->age > b->age; });
    return r;
}

const TextureMap* ModelStore::findMap(const std::string& name) const {
    std::vector<ModelSet*> places = loaded();
    for (const auto& s : sets_)
        if (!s->loaded) places.push_back(s.get());
    for (const ModelSet* s : places)
        for (size_t i = s->maps.size(); i-- > 0;)
            if (upper(s->maps[i].name) == name) return &s->maps[i];
    return nullptr;
}

Material* ModelStore::findMaterial(const std::string& name) const {
    for (ModelSet* s : loaded())
        for (size_t i = s->materials.size(); i-- > 0;)
            if (upper(s->materials[i].name) == name) return &s->materials[i];
    return nullptr;
}

void ModelStore::open(ModelSet& s) {
    s.loaded = true;
    s.age = ++age_;
    // In place: a model that borrowed one of them while the set was there last time keeps it.
    for (size_t i = 0; i < s.materials.size(); i++) {
        const std::string& map = s.fileMaterials[i].map;
        s.materials[i].map = map.empty() ? nullptr : findMap(upper(map));
        s.materials[i].rank = ++rank_;
    }
    s.meshes.clear();
    for (const NamedMesh& m : s.fileMeshes) {
        Mesh& mesh = s.meshes.emplace_back(m.mesh);
        for (size_t i = 0; i < mesh.faces.size() && i < m.ofFaces.size(); i++) {
            const size_t number = m.ofFaces[i];
            if (number >= 1 && number <= m.materials.size())
                mesh.faces[i].material = findMaterial(upper(m.materials[number - 1]));
        }
        prepare(mesh);
    }
}

void ModelStore::closeUnused() {
    for (const auto& s : sets_) {
        if (!s->loaded || s->users > 0 || s->preload > 0) continue;
        s->loaded = false;
        for (Instance* i : s->instances)
            for (Instance* carried : i->carried) carried->root.parent = nullptr;
        s->instances.clear();
        std::erase_if(all_, [&](const std::unique_ptr<Instance>& i) { return i->set == s.get(); });
    }
}

Instance& ModelStore::make(ModelSet& s) {
    Instance& i = *all_.emplace_back(std::make_unique<Instance>());
    i.set = &s;
    i.parts.resize(s.meshes.size());
    for (size_t k = 0; k < i.parts.size(); k++) {
        i.parts[k].mesh = &s.meshes[k];
        i.parts[k].parent = &i.root;
        i.order.insert(i.order.begin(), k);
    }
    s.instances.insert(s.instances.begin(), &i);
    return i;
}

Instance* ModelStore::take(Models kind) {
    ModelSet& s = *sets_.at((size_t)kind);
    s.users++;
    if (!s.loaded) {
        closeUnused();
        open(s);
    }
    for (Instance* i : s.instances)
        if (!i->taken) {
            i->taken = true;
            return i;
        }
    Instance& i = make(s);
    i.taken = true;
    return &i;
}

void ModelStore::remove(Instance& i) {
    std::erase(effects_, &i);
    std::erase(bodies_, &i);
    for (const auto& other : all_) std::erase(other->carried, &i);
    i.root.parent = nullptr;
}

void ModelStore::hide(Instance& i) {
    remove(i);
    collect();
}

// What was shown last is drawn first.
void ModelStore::show(Instance& i) {
    remove(i);
    bodies_.insert(bodies_.begin(), &i);
    collect();
}

void ModelStore::showEffect(Instance& i) {
    remove(i);
    effects_.insert(effects_.begin(), &i);
    collect();
}

void ModelStore::showOn(Instance& i, Instance& body) {
    remove(i);
    body.carried.insert(body.carried.begin(), &i);
    i.root.parent = &body.root;
    collect();
}

void ModelStore::collect() {
    shown_ = effects_;
    shown_.insert(shown_.end(), bodies_.begin(), bodies_.end());
}

void ModelStore::release(Instance*& i) {
    if (!i) return;
    remove(*i);
    collect();
    i->taken = false;
    for (const auto& s : sets_)
        if (s.get() == i->set) s->users--;
    i = nullptr;
}

void ModelStore::releaseAll() {
    for (const auto& i : all_)
        if (Instance* p = i.get(); p->taken) release(p);
}

const Material* ModelStore::material(Models kind, int number) const {
    const std::vector<Material>& all = sets_.at((size_t)kind)->materials;
    return number >= 0 && (size_t)number < all.size() ? &all[(size_t)number] : nullptr;
}

void ModelStore::setTexture(const char* material, const char* map) {
    if (Material* m = findMaterial(upper(material))) m->map = findMap(upper(map));
}

Matrix ModelStore::toWorld(const Node& n) {
    Matrix m = n.matrix;
    for (const Node* p = n.parent; p; p = p->parent) m = m * p->matrix;
    return m;
}

}  // namespace foot
