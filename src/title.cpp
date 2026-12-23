#include "title.h"

#include <algorithm>
#include <stdexcept>

using foot::Angle;
using foot::Fix;
using foot::fix;
using foot::Matrix;
using foot::mul;
using foot::ONE;

namespace {

constexpr uint32_t WORD_MATERIAL = 0x8b8a0, BALL_MATERIAL = 0x8b8ec;
constexpr double FRAME = 1000.0 / 70;  // a picture of the original's screen
// The original measures how long a picture takes, in whole milliseconds, and goes so many degrees further with each.
constexpr float PICTURES = 1000.0f / 14;
constexpr Fix HEIGHT = fix(1.59);  // of the ball's fall

Angle angle(float degrees, double times = 182) { return (Angle)(int)(degrees * times); }

}  // namespace

Title::Title(Host& host, const Settings& settings) : Stage(host, settings) {
    needProgram(PROGRAM);
    const std::string pictures = "BRENDER/INTRO.PIX", models = "BRENDER/INTRO.DAT";
    pictures_ = foot::readPictures(needFile(pictures), pictures);
    loadMaterial(materials_[0], WORD_MATERIAL);
    loadMaterial(materials_[1], BALL_MATERIAL);
    const std::vector<foot::NamedMesh> meshes = foot::readMeshes(needFile(models), models);
    loadMesh(wordMesh_, meshes, "intro_word");
    loadMesh(ballMesh_, meshes, "intro_sphere");
    if (pictureOf("intro_palette").px.size() < 256 * 4 || pictureOf("intro_shade_table").px.size() < 64 * 256)
        throw std::runtime_error("Not a file of this game: " + pictures);

    auto show = [](foot::Instance& i, const foot::Mesh& m) {
        i.parts.resize(1);
        i.parts[0].mesh = &m;
        i.order = {0};
    };
    show(word_, wordMesh_);
    show(ball_, ballMesh_);
    circle_.carried = {&ball_};
    all_.carried = {&word_, &circle_};
}

const foot::TextureMap& Title::pictureOf(const std::string& name) const {
    for (const foot::TextureMap& m : pictures_)
        if (m.name == name) return m;
    throw std::runtime_error("Not in BRENDER/INTRO.PIX: " + name);
}

// The program has them as the library does: its name, 6 bytes, three shares of the light, how it shines, flags.
void Title::loadMaterial(foot::Material& m, uint32_t from) {
    enum { SMOOTH = 4 };
    auto share = [&](int i) { return (Fix)(uint16_t)program.shortAt(from, 5 + i); };
    m.name = program.text((uint32_t)program.at(from));
    m.map = &pictureOf(m.name);
    m.lit = true;
    m.flat = !(program.at(from + 0x14) & SMOOTH);
    m.ambient = share(0), m.diffuse = share(1), m.shine = share(2);
    m.power = program.at(from + 0x10);
}

void Title::loadMesh(foot::Mesh& to, const std::vector<foot::NamedMesh>& from, const std::string& name) {
    for (const foot::NamedMesh& m : from) {
        if (m.mesh.name != name) continue;
        to = m.mesh;
        for (size_t i = 0; i < to.faces.size() && i < m.ofFaces.size(); i++) {
            const size_t number = m.ofFaces[i];
            if (number == 0 || number > m.materials.size()) continue;
            for (const foot::Material& material : materials_)
                if (material.name == m.materials[number - 1]) to.faces[i].material = &material;
        }
        prepare(to);
        return;
    }
    throw std::runtime_error("Not in BRENDER/INTRO.DAT: " + name);
}

void Title::fall() {
    ballPlace_.y = mul(foot::cosine(angle(ballTurn_)), HEIGHT);
    ball_.root.matrix = Matrix::turnedZ(angle(ballTurn_)) * Matrix::moved(ballPlace_);
}

void Title::circle(float step) {
    ballPlace_ = {0, mul(foot::cosine((Angle)(int)((ballTurn_ + 180.0) * 182)) / 2 + ONE / 2, HEIGHT), ballPlace_.z};
    ball_.root.matrix = Matrix::turnedZ(angle(ballTurn_)) * Matrix::moved(ballPlace_);
    circle_.root.matrix.turnYLast(angle(step, -2.0 * 182));
    word_.root.matrix = Matrix::moved({0, mul(foot::sine(angle(wordRise_)), 2 * ONE) - 2 * ONE, 0});
    word_.root.matrix.turnYLast(angle(ballTurn_, -2.0 * 182));
}

void Title::grow() {
    const Fix out = foot::sine(angle(ballTurn_)), up = foot::cosine((Angle)(int)((ballTurn_ + 180.0) * 182)) + ONE;
    ballPlace_ = {mul(out, 0xc000), mul(up, 0x6666), mul(up, -0x28f)};
    const Fix size = mul(out, 0x23333) + ONE;
    ball_.root.matrix = Matrix::turnedZ(angle(ballTurn_, -4.0 * 182)) * Matrix::scaled(size, size, size) *
                        Matrix::moved(ballPlace_);
}

bool Title::show() {
    foot::Eye eye;
    eye.camera = Matrix::moved({0, 0, 2 * ONE});
    eye.light = Matrix::turnedY(0xe002) * Matrix::turnedZ(0x1ffe);
    eye.field = foot::TURN_EIGHTH;
    eye.aspect = 0x175c2, eye.near = 0x28f, eye.far = 10 * ONE;
    std::ranges::fill(picture.px, (uint8_t)0);
    std::ranges::fill(depth_, (uint16_t)0xffff);
    renderer_.draw({&all_}, pictureOf("intro_shade_table").px.data(), eye, picture, depth_);
    put(picture);
    host.show(FRAME);
    const Input in = host.input();
    return !(in.escape || in.fire || in.shield || in.enter);
}

bool Title::run() {
    picture.resize(Screen::W, Screen::H);
    depth_.assign((size_t)Screen::W * Screen::H, 0xffff);
    const Bytes& colours = pictureOf("intro_palette").px;  // of four bytes: nothing, red, green, blue
    for (size_t i = 0; i < 256; i++)
        for (size_t c = 0; c < 3; c++) host.scr.dac[i * 3 + c] = colours[i * 4 + 1 + c] >> 2;

    circle_.root.matrix = Matrix::moved({0, 0xc28f, -0x6666});
    all_.root.matrix = Matrix::moved({-0x70a3, 0, -0x6147});
    word_.root.matrix = Matrix::moved({0, 2 * ONE, 0});
    bool on = true;

    float step = 90 / PICTURES;
    ballTurn_ = 90;
    for (int left = (int)(90 / step); on && left >= 0; left--, ballTurn_ += step) {
        fall();
        on = show();
    }

    step = 360 / PICTURES;
    const int pictures = (int)(360.0 * 2 / step);
    step *= 0.5f;
    const float rise = step * 0.25f;
    circle_.root.matrix = Matrix::turnedY(0xf1c8) * Matrix::moved({0, -HEIGHT, 0}) * circle_.root.matrix;
    ballTurn_ = wordRise_ = 0;
    for (int left = pictures; on && left >= 0; left--, ballTurn_ += step, wordRise_ += rise) {
        circle(step);
        on = show();
    }

    step = 90 / PICTURES;
    const int last = (int)(90.0 * 0.5 / step);
    step *= 2;
    word_.root.matrix = {};
    ballTurn_ = 0;
    for (int left = last; on && left >= 0; left--, ballTurn_ += step) {
        grow();
        on = show();
    }

    if (on) host.show(2000);
    for (int i = 0; i < 64; i++) {
        for (uint8_t& c : host.scr.dac) c -= c > 0;
        host.show(FRAME);
    }
    clearScreen();
    return on;
}
