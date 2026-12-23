#include "robot.h"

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
    } else if (*forest_ && (*forest_)->playing) {
        forest(**forest_, input);
    } else {
        input.fire = !watcher && frames % 8 == 0;
    }
    if (log.is_open())
        log << (input.moved ? input.x : -1) << ' ' << (input.moved ? input.y : -1) << ' ' << input.fire << ' '
            << input.shield << '\n';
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
