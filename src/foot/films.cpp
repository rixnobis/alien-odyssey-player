// Films, one after the other as a .TAB file has them, and fades. Both are actors: each picture they do their next step.
#include <algorithm>
#include <cstdlib>

#include "world.h"

namespace foot {

namespace {

constexpr uint32_t FILM_LINES = 0xc6df8;  // pointers to lists of {i16 first picture, i16 pictures, six pointers}
constexpr int LISTS = 5;
constexpr int STEPS = 8;  // of a fade
constexpr int SPACE = 57;  // skips a film, whatever the keys are set to

// The names in a .TAB file, one in a line. The first line is the number of the list of subtitles.
std::vector<std::string> namesIn(const Bytes& file, int& subtitles) {
    std::vector<std::string> words;
    bool between = true;
    for (uint8_t c : file) {
        if (c == 0x1a) break;  // the end of a text in DOS
        if (c < ' ' || c == 127) {
            between = true;
        } else {
            if (between) words.emplace_back();
            between = false;
            words.back() += (char)c;
        }
    }
    subtitles = words.empty() ? 0 : std::atoi(words[0].c_str());
    if (!words.empty()) words.erase(words.begin());
    return words;
}

// `to` has 8 bits for each colour, the screen 6. `part` of `whole` is how much is seen of it.
void setColours(Palette& screen, const Palette& to, int part, int whole) {
    for (size_t i = 0; i < screen.size(); i++) screen[i] = (uint8_t)(to[i] * part / whole >> 2);
}

}  // namespace

// ---- films ----

class FilmActor : public Actor {
  public:
    FilmActor(World& w, std::vector<std::string> names, World::Then then)
        : Actor(w, FILM, 0), names_(std::move(names)), then_(std::move(then)) {}

    ~FilmActor() override {
        if (film_.isOpen()) world.films.on = false;
    }

    void run() override {
        if (film_.isOpen() && film_.atEnd()) close();
        if (state_ == Start) start();
        if (state_ == Play) return play();
        if (state_ == Out) {
            colours_ = world.films.colours;
            state_ = Fade;
        }
        fade();
    }

  private:
    enum { Start, Play, Out, Fade } state_ = Start;
    Film film_;
    std::vector<std::string> names_;
    World::Then then_;
    size_t at_ = 0;
    int step_ = 0;
    Palette colours_{};  // that it fades from

    int how() const { return world.films.how; }

    void start() {
        world.paused = true;
        if (!world.terminal) hold(true);
        if (world.films.tune) world.startTune();
        FilmShow& f = world.films;
        f.half = 0;
        f.shown = true;
        f.picture.resize(Screen::W, Screen::H);
        open();
        state_ = Play;
    }

    void hold(bool on) {
        Audio& audio = world.host.audio;
        audio.holdAt(Heard::ROOM, on);
        if (how() & World::HOLD_SOUNDS) world.holdSounds(on);
        else if (on)
            for (const Heard::Voice& v : world.heard_.voices) world.stopSound({v.id});
    }

    // One that is missing is left out.
    void open() {
        if (at_ >= names_.size()) return;
        FilmShow& f = world.films;
        std::string folder = std::string("GRAPHICS/") + world.level.folder() + "/", name = names_[at_];
        if (name.starts_with("..\\") || name.starts_with("../")) {
            folder = "GRAPHICS/";
            name.erase(0, 3);
        }
        if (!film_.open(world.host.data, folder + name, f.swapHalves)) return;
        f.on = true;
        f.number = 0;
        f.w = std::min(film_.w, f.picture.w);
        f.h = std::min(film_.h, f.picture.h);
        film_.follow(window(), f.colours, f.half);
        f.colours = film_.palette8;
    }

    // What is where the film will be; it may only draw a part of it.
    std::vector<uint8_t> window() {
        FilmShow& f = world.films;
        std::vector<uint8_t> px((size_t)film_.w * (size_t)film_.h);
        copy([&](size_t inFilm, size_t onScreen) { std::copy_n(&f.picture.px[onScreen], f.w, &px[inFilm]); });
        return px;
    }

    template <class F>
    void copy(F row) const {
        const FilmShow& f = world.films;
        const int left = (f.picture.w - f.w) / 2, top = (f.picture.h - f.h) / 2;
        for (int y = 0; y < f.h; y++) row((size_t)(y * film_.w), (size_t)((y + top) * f.picture.w + left));
    }

    void close() {
        film_.close();
        world.films.on = false;
        world.films.half ^= Film::SPARE;  // the next one takes the other half of the palette
    }

    // Whether the film is about to end: there is just enough of it left to fade.
    bool nextPicture() {
        FilmShow& f = world.films;
        if (!film_.next()) {
            close();
            return false;
        }
        world.host.audio.queueFilm(film_.sound, film_.rate);
        f.number++;
        f.half = film_.half();
        copy([&](size_t inFilm, size_t onScreen) { std::copy_n(&film_.px[inFilm], f.w, &f.picture.px[onScreen]); });
        if (film_.newPalette) {
            f.colours = film_.palette8;
            if (!(how() & World::KEEP_PALETTE)) setColours(world.host.scr.dac, f.colours, 1, 1);
        }
        return film_.frames - f.number <= STEPS;
    }

    void play() {
        if (!(how() & World::NO_SKIP) && world.typed(SPACE)) state_ = Out;
        if (!film_.isOpen()) {
            if (++at_ >= names_.size()) {
                state_ = Out;
            } else {
                if (how() & World::ONE_HALF) world.films.half = 0;
                open();
                if (world.films.subtitles != 0) world.films.subtitles++;
            }
        }
        if (film_.isOpen() && nextPicture() && at_ + 1 >= names_.size()) state_ = Out;
    }

    void fade() {
        if (film_.isOpen()) nextPicture();
        step_++;
        if (!(how() & World::NO_FADE_OUT)) setColours(world.host.scr.dac, colours_, STEPS - step_, STEPS);
        if (step_ == STEPS) finish();
    }

    void finish() {
        if (film_.isOpen()) close();
        World& w = world;
        const World::Then then = std::move(then_);
        w.films.subtitles = 0;
        w.films.swapHalves = false;
        w.heard_.left = 0;
        if (w.films.tune)
            w.playTune(w.level.name == Level::Commbunk ? World::CommbunkTune : World::ArmouryTune);
        w.paused = false;
        w.remove(*this);
        if (then) then();
        if (!w.terminal) {
            w.host.audio.holdAt(Heard::ROOM, false);
            if (w.films.how & World::HOLD_SOUNDS) w.holdSounds(false);
        }
    }
};

void World::playFilms(const std::string& tab, Then then, int how) {
    Bytes file;
    if (!host.data.load(std::string("GRAPHICS/") + level.folder() + "/ROOMDATA/" + tab, file)) {
        paused = false;
        if (then) then();
        films.how = how;
        forgetKeys();
        return;
    }
    int subtitles = 0;
    std::vector<std::string> names = namesIn(file, subtitles);
    films.subtitles = subtitles;
    films.number = 0;
    films.swapHalves = (subtitles == 1 || subtitles == 4) && !(how & KEEP_PALETTE);  // long ones, with many palettes
    films.tune = subtitles == 1 || subtitles == -1;
    if (films.tune) pickTune(level.name == Level::Commbunk ? FilmTune : ArmouryFilmTune);
    films.how = how;
    paused = true;
    addLast<FilmActor>(std::move(names), std::move(then));
    forgetKeys();
}

void World::drawFilm(Canvas& c) {
    if (!films.shown || films.picture.px.size() != c.px.size()) return;
    c.px = films.picture.px;
    if (films.number == 1) heard_.left = 0;
    if (!stage.settings.subtitles || films.subtitles < 0 || films.subtitles >= LISTS) return;
    uint32_t p = (uint32_t)program.at(FILM_LINES, films.subtitles);
    if (p == 0) return;
    heard_.left = 0;
    for (; program.shortAt(p) != -1 && heard_.left == 0; p += 8) {
        const int first = program.shortAt(p), left = first + program.shortAt(p, 1) - films.number;
        if (first > films.number || left <= 0) continue;
        heard_.left = left - 1;
        uint8_t white = Film::SPARE;
        if (films.how & KEEP_PALETTE) white = whiteOf(models.palette());
        else if (!films.swapHalves) white = (uint8_t)(films.half + whiteOf(&films.colours[films.half * 3u]));
        const uint32_t languages = (uint32_t)program.at(p + 4);
        stage.drawStrip(c, program.text((uint32_t)program.at(languages, stage.settings.language)), c.h / 2 + 70, white);
        return;
    }
}

// ---- fades ----

class FadeActor : public Actor {
  public:
    FadeActor(World& w, World::Then then, bool in, bool sound)
        : Actor(w, FADE, 0), then_(std::move(then)), in_(in), sound_(sound), colours_(roomColours()) {}

    void run() override {
        if (++step_ == STEPS) return finish();
        const int seen = in_ ? step_ - 1 : STEPS + 1 - step_;
        setColours(world.host.scr.dac, colours_, seen, STEPS);
        // The sound is one step ahead of the picture.
        if (sound_) setVolume(in_ ? step_ : STEPS - step_);
    }

  private:
    World::Then then_;
    bool in_, sound_;
    Palette colours_;
    int step_ = 0;

    // The models have the lower half, the room the upper one.
    Palette roomColours() const {
        Palette p{};
        std::copy_n(world.models.palette(), 384, p.begin());
        if (world.files.palette.size() >= p.size()) std::copy_n(&world.files.palette[384], 384, p.begin() + 384);
        return p;
    }

    void setVolume(int step) { world.host.audio.fadeSounds((float)step / STEPS); }

    void finish() {
        World& w = world;
        const World::Then then = std::move(then_);
        setColours(w.host.scr.dac, roomColours(), in_, 1);
        if (sound_) setVolume(in_ ? STEPS : 0);
        w.remove(*this);
        if (then) then();
        w.giveHints(false);
    }
};

void World::fadeIn(Then then, bool sound) { addLast<FadeActor>(std::move(then), true, sound); }
void World::fadeOut(Then then, bool sound) { addLast<FadeActor>(std::move(then), false, sound); }

}  // namespace foot
