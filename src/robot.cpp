#include "robot.h"

#include <algorithm>
#include <sstream>

bool writeWavHeader(FILE* f, uint32_t frames) {
    uint32_t bytes = frames * 4;
    const uint32_t header[11] = {0x46464952, bytes + 36,   0x45564157, 0x20746d66, 16, 0x00020001,
                                 MIX_RATE,   MIX_RATE * 4, 0x00100004, 0x61746164, bytes};
    return std::fwrite(header, 1, sizeof header, f) == sizeof header;
}

bool Recorder::open(const std::string& folder) {
    folder_ = folder + "/";
    sound_ = std::fopen((folder_ + "sound.wav").c_str(), "wb");
    times_ = std::fopen((folder_ + "times.txt").c_str(), "w");
    return sound_ && times_ && writeWavHeader(sound_, 0);
}

Recorder::~Recorder() { close(); }

bool Recorder::close() {
    if (sound_) {
        ok_ &= std::fseek(sound_, 0, SEEK_SET) == 0 && writeWavHeader(sound_, written_);
        ok_ &= std::fclose(sound_) == 0;
    }
    if (times_) ok_ &= std::fclose(times_) == 0;
    sound_ = times_ = nullptr;
    return ok_;
}

bool Recorder::frame(Host& host) {
    double now = host.now();
    int n = (int)(now * MIX_RATE / 1000) - (int)(last_ * MIX_RATE / 1000);
    last_ = now;
    if (n > 0) {
        std::vector<int16_t> pcm((size_t)n * 2, 0);
        host.audio.render(pcm.data(), n);
        ok_ &= std::fwrite(pcm.data(), 4, (size_t)n, sound_) == (size_t)n;
        written_ += (uint32_t)n;
    }
    if (frame_++ % every == 0) {
        char name[16];
        std::snprintf(name, sizeof name, "%05d.ppm", frame_);
        ok_ &= host.savePicture(folder_ + name) && std::fprintf(times_, "%d %.3f\n", frame_, now) > 0;
    }
    return ok_;
}

void AutoRobot::frame(Host& host, Input& input) {
    if (recorder_) recorder_->frame(host);
    if (limit && frames >= limit) throw Quit{};
    frames++;
    input = {};
    if (wild) {
        auto roll = [&](int n) { return (int)(dice_() % (unsigned)n); };
        input.moved = roll(3) == 0;
        input.x = roll(320);
        input.y = roll(200);
        input.fire = roll(3) != 0;
        input.shield = frames / 20 % 3 == 0;
        input.bankLeft = frames / 7 % 5 == 1 || frames / 16 % 6 == 5;
        input.bankRight = frames / 11 % 4 == 1;
    } else if (*ride_ && (*ride_)->playing) {
        if (auto* f = dynamic_cast<Forest*>(*ride_)) forest(*f, input);
        if (auto* m = dynamic_cast<Mine*>(*ride_)) mine(*m, input);
    } else if (*onFoot_ && keys.empty()) {
        walker_.frame(**onFoot_, input);
    } else {
        input.fire = !watcher && frames % 8 == 0;
    }
    if (!keys.empty()) {
        input = {};
        if ((size_t)frames > keys.size()) throw Quit{};
        input.keys = keys[(size_t)frames - 1];
        const Mouse& m = mice[(size_t)frames - 1];
        if (m.x >= 0) {
            input.moved = true;
            input.x = m.x;
            input.y = m.y;
        }
        if (m.button >= 0) button_ = m.button != 0;
        input.fire = button_;
    }
    if (log.is_open())
        log << (input.moved ? input.x : -1) << ' ' << (input.moved ? input.y : -1) << ' ' << input.fire << ' '
            << input.shield << ' ' << input.bankLeft << ' ' << input.bankRight << ' ' << host.seed() << '\n';
    if (saved.is_open()) save(input);
}

void AutoRobot::save(const Input& input) {
    for (size_t i = 0; i < input.keys.size(); i++)
        if (input.keys[i]) saved << i << ' ';
    if (input.moved || input.fire != savedButton_)
        saved << 'm' << (input.moved ? input.x : -1) << ',' << (input.moved ? input.y : -1) << ',' << input.fire;
    savedButton_ = input.fire;
    if (!walker_.news.empty()) saved << " # " << frames << ' ' << walker_.news;
    walker_.news.clear();
    saved << '\n';
}

bool AutoRobot::loadKeys(const std::string& file) {
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        line = line.substr(0, line.find('#'));
        int times = 1;
        if (size_t star = line.find('*'); star != std::string::npos) {
            times = std::atoi(line.c_str());
            line = line.substr(star + 1);
        }
        std::bitset<128> held;
        Mouse mouse;
        std::istringstream words(line);
        for (std::string w; words >> w;) {
            const int n = std::atoi(w.c_str());
            if (w[0] == 'm') std::sscanf(w.c_str() + 1, "%d,%d,%d", &mouse.x, &mouse.y, &mouse.button);
            else if (n > 0 && n < 128) held.set((size_t)n);
        }
        keys.insert(keys.end(), (size_t)std::max(times, 0), held);
        mice.insert(mice.end(), (size_t)std::max(times, 0), mouse);
    }
    return !keys.empty();
}

// Shoots what is under the sight unless it is a friend, then goes for the nearest thing that is dangerous.
void AutoRobot::forest(const Forest& f, Input& input) {
    if (loser) return;
    input.moved = true;
    input.x = f.cursorX;
    input.y = f.cursorY + (Screen::H - Forest::H) / 2;
    const Forest::Missile* near = nullptr;
    for (const Forest::Missile& m : f.missiles)
        if (m.flying && m.solid && m.sprite && (!near || m.scale > near->scale)) near = &m;
    if (near) {
        input.fire = near->where.has(f.cursorX, f.cursorY);
        input.shield = near->scale > 0x1f000;
        input.x = near->x + near->vx;
        input.y = near->y + near->vy + (Screen::H - Forest::H) / 2;
        return;
    }
    Forest::Target t = f.target(f.film.mask.at(f.cursorX, f.cursorY));
    auto wanted = [&] { return t.who != Forest::NOBODY && (t.who == Forest::Ally) == traitor; };
    input.fire = wanted();
    for (const Mask::Shape& s : f.film.mask.shapes) {
        t = f.target(s.kind);
        if (!wanted()) continue;
        int64_t n = 0, x = 0, y = 0;
        for (int j = 0; j < s.h; j++)
            for (int i = 0; i < s.w; i++)
                if (s.has(s.x + i, s.y + j)) {
                    n++;
                    x += i;
                    y += j;
                }
        if (n == 0) continue;
        input.x = s.x + (int)(x / n);
        input.y = s.y + (int)(y / n) + (Screen::H - Forest::H) / 2;
        if (t.part == Forest::Rider) break;
    }
}

// Rolls to fit past what comes next, shoots what it can see, and hides from what is about to hit.
void AutoRobot::mine(const Mine& m, Input& input) {
    if (loser) return;
    int off = 0, soon = 1 << 30;  // how far the roll is from fitting, in half a turn, and in how many pictures it has to
    auto fit = [&](int angle, int when) {
        if (when < 0 || when >= soon) return;
        soon = when;
        off = ((angle + 256) & 511) - 256;
    };
    for (const Mine::Turn& t : m.turns) fit(m.roll - t.angle, t.first - m.film.frame);
    for (const Mine::Object& o : m.objects)
        if (o.texture >= 0 && o.type == Mine::Bar && o.motion != Mine::Explosion) fit(m.roll + o.orbit, o.z / 128);
    input.bankRight = off > 40;
    input.bankLeft = off < -40;

    input.moved = true;
    input.x = m.cursorX;
    input.y = m.cursorY + (Screen::H - Mine::H) / 2;
    input.fire = m.target() != nullptr;
    int nearest = 1 << 30;
    for (const Mine::Object* o : m.inSight()) {
        int x, y;
        if (o->motion == Mine::Explosion || !o->hits || !m.onScreen(*o, x, y)) continue;
        const bool shot = o->type >= Mine::Missile && o->type <= Mine::Ball;
        if (shot && o->z < 600) input.shield = true;
        const int rank = o->z + (o->type == Mine::Bar ? 1000 : 0);
        if (rank >= nearest) continue;
        nearest = rank;
        input.x = x;
        input.y = y + (Screen::H - Mine::H) / 2;
    }
}
