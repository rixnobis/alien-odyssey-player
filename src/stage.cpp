#include "stage.h"

#include <algorithm>
#include <stdexcept>

Stage::Stage(Host& host, const Settings& settings) : host(host), settings(settings), data(host.data) {
    picture.resize(W, H);
}

Bytes Stage::needFile(const std::string& name) {
    Bytes b;
    if (!data.load(name, b)) throw std::runtime_error("Missing: " + name);
    return b;
}

void Stage::needProgram(const std::string& name) {
    if (!program.load(data, name)) throw std::runtime_error("Missing, or not the program it should be: " + name);
}

void Stage::needText(const std::string& name) {
    lines_.clear();
    std::string now;
    for (uint8_t c : needFile(name)) {
        if (c == 0x1a) break;
        if (c == '\r') {
            lines_.push_back(now);
            now.clear();
        } else if (c != '\n') {
            now += (char)c;
        }
    }
}

const std::string& Stage::line(int n) const {
    static const std::string none;
    size_t i = (size_t)(n * LANGUAGES + std::clamp(settings.language, 0, LANGUAGES - 1));
    return i < lines_.size() ? lines_[i] : none;
}

void Stage::needShade(const std::string& name) {
    if (!shade.load(data, name)) throw std::runtime_error("Missing: " + name);
}

void Stage::needText(uint32_t table, int first, int count) {
    lines_.assign((size_t)(first * LANGUAGES), {});
    for (int i = 0; i < count * LANGUAGES; i++) lines_.push_back(program.text((uint32_t)program.at(table, i)));
}

void Stage::needFont(Font& f, const std::string& name, int lineHeight) {
    f = {};
    f.line = lineHeight;
    if (!loadSprites(data, name, f.glyphs)) throw std::runtime_error("Missing: " + name);
    for (int c = '!'; c < 256; c++) f.map[(size_t)c] = (uint8_t)(c - '!');
}

Sound Stage::needSound(const std::string& name) {
    Sound s = Audio::loadWav(data, name);
    if (!s) throw std::runtime_error("Missing: " + name);
    return s;
}

void Stage::needFilm(Film& film, const std::string& name, bool swapHalves) {
    if (!film.open(data, name, swapHalves)) throw std::runtime_error("Missing: " + name);
}

void Stage::put(const Canvas& c) {
    int x = (Screen::W - c.w) / 2, y = (Screen::H - c.h) / 2;
    if (x < 0 || y < 0) return;
    for (int j = 0; j < c.h; j++)
        std::copy_n(&c.px[(size_t)j * c.w], c.w, &host.scr.px[(size_t)(y + j) * Screen::W + x]);
}

void Stage::clearScreen() { host.scr.px.fill(0); }

void Stage::fadeTo(const Palette& to) {
    if (host.scr.dac == to) return;
    Fader f;
    f.start(host.scr.dac, to);
    while (f.step(host.scr.dac)) host.show(TICK);
}

Stage::End Stage::playFilms(const std::string& list, Show how) {
    std::string name;
    std::vector<std::string> names;
    for (uint8_t c : needFile(list)) {
        if (c == 0x1a) break;
        if (c > ' ') {
            if (c == '\\' && name.ends_with('\\')) continue;
            name += (char)c;
        } else if (!name.empty()) {
            names.push_back(name);
            name.clear();
        }
    }
    if (!name.empty()) names.push_back(name);
    for (const std::string& n : names) {
        End e = playFilm(n, how);
        if (e != End::Finished) return e;
        if (how.colours == Colours::FadeIn) how.colours = Colours::Apply;
        how.subtitles = 0;
    }
    host.audio.stopFilm();
    return End::Finished;
}

Stage::End Stage::playFilm(const std::string& name, Show how) {
    Film film;
    needFilm(film, name, how.swapHalves);
    Canvas canvas;
    canvas.resize(film.w, film.h);
    if (film.h < Screen::H) clearScreen();
    auto pressed = [](const Input& in) { return in.fire || in.shield || in.enter; };
    bool held = how.ask && pressed(host.input());
    Fader fader;
    double start = host.now();
    End end = End::Finished;
    Subtitles subtitles;
    if (settings.subtitles && how.subtitles) subtitles.table = (uint32_t)program.at(how.subtitles);
    int left = -1;  // pictures to go once it is being skipped
    while (left != 0 && film.next()) {
        host.audio.queueFilm(film.sound, film.rate);
        canvas.px = film.px;
        if (subtitles.table)
            drawSubtitle(subtitles, canvas, film.frame + 1,
                         how.swapHalves ? Film::SPARE : nearestColour(film.palette, 63, 63, 63));
        if (how.over) how.over(canvas, film);
        put(canvas);
        if (film.newPalette && left < 0 && how.colours != Colours::Keep) {
            if (how.colours == Colours::FadeIn && film.frame == 0) fader.start(host.scr.dac, film.palette);
            else host.scr.dac = film.palette;
        }
        fader.step(host.scr.dac);
        if (left > 0) left--;
        host.showUntil(start + film.time());  // the sound is one picture behind, so the first one is gone at once
        if (left >= 0) continue;
        Input in = host.input();
        bool atOnce = how.colours == Colours::Keep;
        if (in.escape && how.ask) {
            double asked = host.now();
            if (askToLeave(how.shadedQuestion)) {
                end = End::Left;
                atOnce = true;
            } else {
                put(canvas);
            }
            start += host.now() - asked;
        } else if (in.escape || (pressed(in) && !held)) {
            end = End::Skipped;
        }
        held = pressed(in);
        if (end != End::Finished && atOnce) {
            host.audio.stopFilm();
            return end;
        }
        if (end != End::Finished) {
            fader.start(host.scr.dac, black());
            fadeTune();
            left = 8;
        }
    }
    if (end != End::Finished) {
        host.scr.dac = black();
        host.audio.stopFilm();
    }
    return end;
}

// Entries are {s16 first picture, s16 number of pictures, a pointer to six pointers, one for each language}.
void Stage::drawSubtitle(Subtitles& s, Canvas& c, int number, uint8_t white) {
    for (uint32_t p = s.table; s.left == 0 && program.shortAt(p) != -1; p += 8) {
        int first = program.shortAt(p), end = first + program.shortAt(p, 1);
        if (number < first || number >= end) continue;
        s.left = end - number;
        s.text = program.text((uint32_t)program.at((uint32_t)program.at(p + 4), settings.language));
        s.white = white;
    }
    if (s.left == 0) return;
    s.left--;
    drawStrip(c, s.text, c.h - 5, s.white);
}

void Stage::drawStrip(Canvas& c, const std::string& text, int bottom, uint8_t white) const {
    std::vector<std::string_view> lines = small.wrap(text, 280);
    int widest = 0, y = bottom - (int)lines.size() * small.line;
    for (std::string_view l : lines) widest = std::max(widest, small.width(l));
    for (int j = y - 2; j < bottom + 2; j++) std::fill_n(&c.at(c.w / 2 - widest / 2 - 2, j), widest + 4, (uint8_t)0);
    for (std::string_view l : lines) {
        drawText(c, small, l, c.w / 2, y, Align::Centre, white, shade, Shade::SOLID);
        y += small.line;
    }
}

bool Stage::askToLeave(bool shaded) {
    host.audio.pause(true);
    Canvas under;
    under.resize(W, H);
    const int top = (Screen::H - H) / 2;
    for (int y = 0; y < H; y++) std::copy_n(&host.scr.px[(size_t)(y + top) * W], W, &under.px[(size_t)y * W]);
    int yes = 1, no = 4;
    bool leave = false, done = false;
    auto draw = [&](int text, int x, int y, int level) {
        int grey = shaded ? 63 : level * 63 / 4;
        uint8_t colour = nearestColour(host.scr.dac, grey, grey, grey);
        drawText(picture, font, line(text), x, y, Align::Centre, colour, shade, shaded ? level : Shade::SOLID);
    };
    host.input();
    while (!done) {
        picture.px = under.px;
        picture.noClip();
        draw(3, 160, 2, 4);
        draw(4, 80, 27, yes);
        draw(5, 240, 27, no);
        put(picture);
        host.show(1000.0 / 35);
        Input in = host.input();
        if (in.moved) leave = in.x < 160;
        if (in.across) leave = in.across < 0;
        if (int to = leave ? 4 : 1; yes != to) {
            yes += to > yes ? 1 : -1;
            no = 5 - yes;
        }
        done = in.fire || in.enter;
        if (in.escape) {
            leave = false;
            done = true;
        }
    }
    // The answer must not count for what goes on now.
    for (Input in = host.input(); in.fire || in.enter; in = host.input()) host.show(1000.0 / 35);
    if (!leave) put(under);
    host.audio.pause(false);
    return leave;
}

void Stage::playTune(const Bytes& tune) {
    auto held = host.audio.lock();
    host.audio.music().play(tune);
}

void Stage::fadeTune() {
    auto held = host.audio.lock();
    host.audio.music().fade(533);
}

void Stage::stopTune() {
    auto held = host.audio.lock();
    host.audio.music().stop();
}

void Stage::quietSounds() { host.audio.stopSounds(); }
