#include "level.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <climits>
#include <cmath>
#include <iterator>
#include <memory>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace foot {

namespace {

const char* const LEVELS[] = {"COMMBUNK", "ARMOURY", "SPACEPORT"};

// By Colour::Kind.
const char* const COLOURS[] = {
    "DUMMY", "FLOOR", "DOOR", "DOOR_SENSOR", "ACID", "CONVEYOR", "BEAM", "BLAST_DOOR", "PANEL_DOOR", "LIFT", "CHASM",
    "DEADLY_COLOR", "TERMINAL_DOOR", "LOW_CEILING", "AVC_DOOR", "BEAM_BRIDGE_DOOR", "TRAIN", "TRUCK", "KILLER_CONV"};

template <class T>
void make(Object& o) {
    o.is.emplace<T>();
}

struct Word {
    const char* name;
    void (*make)(Object&);
    int behind;  // see Reader::Behind
};
const Word OBJECTS[] = {  // by Object::Kind, from FAN on
    {"FAN", make<Fan>, 32}, {"SCAN_GUN", make<ScanGun>, 32}, {"BEAM_GUN", make<BeamGun>, 32},
    {"HURT_BOX", make<HurtBox>, 32}, {"DESTRUCT_BOX", make<DestructBox>, 32}, {"INCAPACITATOR", make<Robot3D>, 28},
    {"STAFF_WORKER", make<Fighter>, 28}, {"AVC_PLAYER1", make<FilmOnEntry>, 32}, {"INTRUDER_ALARM", make<Alarm>, 32},
    {"TERMINAL", make<TerminalSpot>, 32}, {"LIZARD", make<Fighter>, 28}, {"CRYSTAL", make<Crystal>, 32},
    {"SOLDIER", make<Fighter>, 28}, {"TIME_TERMINAL", make<TimeTerminal>, 32}, {"WALL_POD", make<WallPod>, 28},
    {"PICKUP", make<Pickup>, 28}, {"CENTURIAN", make<Fighter>, 28}, {"BASE_LEADER", make<Fighter>, 28},
    {"ROCK_FALL", make<RockFall>, 32}, {"LIQUID", make<Liquid>, 32}, {"TEMP_REG", make<Regulator>, 32},
    {"SLIME", make<Slime>, 28}, {"DAK_ESCORT", make<Fighter>, 28}, {"DAK_MASTER", make<Fighter>, 28},
    {"INCAPGUNNER", make<RobotGunner>, 28}, {"MINE", make<FloorMine>, 28}, {"WINDOW", make<Window>, 28},
};

template <size_t N, class T>
int find(const T (&list)[N], std::string_view name) {
    for (size_t i = 0; i < N; i++) {
        if constexpr (std::is_same_v<T, Word>) {
            if (name == list[i].name) return (int)i;
        } else if (name == list[i]) {
            return (int)i;
        }
    }
    return -1;
}

// ---- what is in the file, in its order ----
//
// The same functions read and write: `f` is a Reader or a Writer. Its fields are
//   fixed: a number with a point; byte, word, small: 8 bits, 16 bits, 16 bits with a sign; number: 32 bits;
//   colour, room: a byte that is the number of one; text: in quotes; path: the way points, each on its own line;
//   space: a blank where there is a comma elsewhere; zero: one that is written and not read.

template <class F>
void fields(F&, std::monostate&) {}

template <class F>
void fields(F& f, Fan& o) {
    f.fixed(o.x, o.z, o.y);
    f.word(o.angle);
    f.fixed(o.force);
    f.word(o.spread);
    f.fixed(o.range);
    f.text(o.death);
    f.text(o.won);
    f.fixed(o.life, o.afterX, o.afterZ);
    f.word(o.afterAngle);
}

template <class F>
void fields(F& f, ScanGun& o) {
    f.fixed(o.x, o.z, o.y);
    f.word(o.from, o.to);
    f.fixed(o.range);
    f.byte(o.state);
    f.fixed(o.life);
}

template <class F>
void fields(F& f, BeamGun& o) {
    f.fixed(o.x, o.z, o.y);
    f.colour(o.wire1, o.wire2);
    f.word(o.angle);
    f.small(o.shots);
    f.byte(o.state);
    f.small(o.part);
    f.fixed(o.life);
}

template <class F>
void fields(F& f, HurtBox& o) {
    f.fixed(o.x, o.z, o.y);
    f.small(o.range);
    f.byte(o.state);
    f.small(o.part);
}

template <class F>
void fields(F& f, DestructBox& o) {
    f.fixed(o.x, o.z, o.y, o.radius, o.life);
    f.room(o.room1);
    f.colour(o.colour1);
    f.room(o.room2);
    f.colour(o.colour2);
    f.byte(o.state);
    f.small(o.part);
    f.text(o.film);
    f.fixed(o.afterX, o.afterZ);
    f.word(o.afterAngle);
}

template <class F>
void fields(F& f, Robot3D& o) {
    f.fixed(o.life);
    f.small(o.point);
    f.byte(o.mode);
    f.small(o.frames);
    f.fixed(o.range);
    f.path(o.path);
}

template <class F>
void fields(F& f, RobotGunner& o) {
    f.fixed(o.life);
    f.small(o.point);
    f.byte(o.mode);
    f.small(o.frames);
    f.fixed(o.range);
    f.word(o.angle);
    f.path(o.path);
}

template <class F>
void fields(F& f, Fighter& o, Object::Kind kind) {
    f.fixed(o.x, o.z);
    f.word(o.angle);
    f.fixed(o.life);
    f.small(o.point);
    f.byte(o.state);
    f.fixed(o.near, o.far);
    f.word(o.sight);
    if (kind == Object::LIZARD) f.word(o.shots);
    if (kind == Object::SOLDIER || kind == Object::CENTURIAN) f.small(o.shots);
    if (kind == Object::CENTURIAN) f.fixed(o.shield);
    f.number(o.animation, o.frame);
    f.path(o.path);
}

template <class F>
void fields(F& f, FilmOnEntry& o) {
    f.text(o.film);
}

template <class F>
void fields(F& f, Alarm& o) {
    f.room(o.room);
}

template <class F>
void fields(F& f, TerminalSpot& o) {
    f.fixed(o.x, o.z, o.range);
    f.byte(o.enabled);
}

template <class F>
void fields(F& f, Crystal& o) {
    f.fixed(o.x, o.z, o.y, o.radius, o.life);
    f.byte(o.beam, o.part);
    f.fixed(o.afterX, o.afterZ);
    f.word(o.afterAngle);
    f.byte(o.broken);
}

template <class F>
void fields(F& f, TimeTerminal& o) {
    for (auto& s : o.spot) f.fixed(s.x, s.z, s.radius);
    f.fixed(o.afterX, o.afterZ);
    f.word(o.afterAngle);
}

template <class F>
void fields(F& f, WallPod& o) {
    f.fixed(o.x, o.z, o.y);
    f.word(o.angle);
    f.fixed(o.life);
    f.byte(o.state, o.kind);
}

template <class F>
void fields(F& f, Pickup& o) {
    f.byte(o.item);
    f.space();
    f.fixed(o.x, o.z, o.y);
}

template <class F>
void fields(F& f, RockFall& o) {
    f.fixed(o.x, o.z, o.y, o.radius, o.life);
    f.byte(o.state);
    f.small(o.part);
    f.text(o.film);
    f.fixed(o.afterX, o.afterZ);
    f.word(o.afterAngle);
}

template <class F>
void fields(F& f, Liquid& o) {
    f.byte(o.state);
}

template <class F>
void fields(F& f, Regulator& o) {
    f.fixed(o.x, o.z, o.y, o.radius, o.life);
    f.byte(o.state);
}

template <class F>
void fields(F& f, Slime& o) {
    f.space();
    for (auto& s : o.spot) f.fixed(s.x, s.z);
}

template <class F>
void fields(F& f, FloorMine& o) {
    f.fixed(o.x, o.z);
    f.byte(o.state);
    f.fixed(o.trigger, o.fuse, o.reach, o.harm);
}

template <class F>
void fields(F& f, Window& o) {
    f.fixed(o.x1, o.z1, o.x2, o.z2, o.life);
    f.zero();
}

template <class F>
void fields(F& f, Object& object) {
    std::visit(
        [&](auto& o) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(o)>, Fighter>) fields(f, o, object.kind);
            else fields(f, o);
        },
        object.is);
}

template <class F>
void fields(F& f, Colour& c) {
    f.byte(c.walkable, c.open);
    f.fixed(c.height);
    f.byte(c.surface);
    switch (c.kind) {
        case Colour::Door:
        case Colour::TerminalDoor:
        case Colour::BeamBridgeDoor:
            f.colour(c.trigger);
            f.room(c.room);
            f.colour(c.colour);
            f.fixed(c.x, c.z);
            f.byte(c.state);
            f.text(c.film);
            f.word(c.angle);
            f.byte(c.sound);
            if (c.kind == Colour::Door) f.number(c.code);
            break;
        case Colour::Conveyor:
        case Colour::Press:
            f.word(c.angle);
            f.fixed(c.speed);
            break;
        case Colour::Beam:
            f.fixed(c.x, c.z, c.x2, c.z2, c.y, c.life);
            break;
        case Colour::BlastDoor:
            f.colour(c.trigger);
            f.room(c.room);
            f.colour(c.colour);
            f.fixed(c.x, c.z);
            f.word(c.angle);
            f.byte(c.sound, c.state);
            break;
        case Colour::PanelDoor:
            f.colour(c.trigger);
            f.byte(c.state, c.sound);
            f.fixed(c.x, c.z);
            break;
        case Colour::Lift:
            f.colour(c.trigger);
            f.fixed(c.x, c.z);
            f.byte(c.state);
            f.fixed(c.y);
            f.byte(c.direction);
            f.room(c.room);
            f.colour(c.colour);
            f.text(c.film);
            f.byte(c.sound);
            f.word(c.angle);
            break;
        case Colour::Chasm:
            f.room(c.room);
            f.colour(c.colour);
            f.fixed(c.x, c.z);
            break;
        case Colour::DeadlyColour:
            f.text(c.film);
            f.line();
            break;
        case Colour::FilmDoor:
            f.room(c.room);
            f.colour(c.colour);
            f.fixed(c.x, c.z);
            f.text(c.film);
            f.word(c.angle);
            break;
        case Colour::Train:
            f.fixed(c.x, c.z);
            f.byte(c.state);
            f.word(c.angle);
            break;
        case Colour::None:
        case Colour::Floor:
        case Colour::DoorSensor:
        case Colour::Acid:
        case Colour::LowCeiling:
        case Colour::Truck:
            break;
    }
}

template <class F>
void fields(F& f, Player& p) {
    f.room(p.room);
    f.fixed(p.x, p.z, p.y);
    f.word(p.angle);
    f.byte(p.result);
    f.number(p.items);
    f.fixed(p.life);
    f.number(p.said[0], p.said[1]);
    f.byte(p.weapon);
    f.number(p.animation, p.time, p.view);
}

template <class F>
void fields(F& f, Room& r) {
    f.fixed(r.quiet);
    f.byte(r.variant);
    for (auto& both : r.views) {
        f.line();
        for (Room::View& v : both) {
            f.word(v.lightX, v.lightY);
            f.fixed(v.light);
            f.number(v.volume, v.pan);
        }
    }
}

// ---- reading ----

class Reader {
  public:
    explicit Reader(const Bytes& text) : text_(text) {}
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;

    // The original does not end the characters of a number with a point before it works out what they are, so digits that
    // are left from what was read before stand behind them and count too. That is why the last bit of some places and
    // lights is not what the text says. These are the characters that are left; each kind of line has its own piece of
    // the same memory for them, which begins at one of these places or at Word::behind.
    enum Behind { OF_COLOUR = 0, OF_ROOM = 24, OF_PLAYER = 32 };
    void startLine(int behind) {
        std::fill(left_.begin() + 60, left_.end(), '\0');
        behind_ = left_.data() + behind;
    }

    // The next word that is not in a comment; the character after it is gone too. Empty at the end. A word that the end
    // of the file breaks off does not count, and a comment in a word does not end it.
    std::string word() {
        std::string w;
        bool comment = false;
        while (at_ < text_.size()) {
            const char c = (char)text_[at_++];
            if (comment) comment = c != '\n';
            else if (c == '*' || c == ';') comment = true;
            else if (!blank(c)) w += c;
            else if (!w.empty()) return w;
        }
        return {};
    }
    // One that belongs to the word before it.
    std::string argument() {
        skip();
        std::string w;
        while (at_ < text_.size()) {
            const char c = (char)text_[at_++];
            if (blank(c) || c == ',') break;
            w += c;
        }
        return w;
    }

    template <class... T>
    void fixed(T&... to) {
        ((to = readFixed()), ...);
    }
    template <class... T>
    void byte(T&... to) {
        ((to = readNumber() & 0xff), ...);
    }
    template <class... T>
    void word(T&... to) {
        ((to = readNumber() & 0xffff), ...);
    }
    template <class... T>
    void small(T&... to) {
        ((to = (int16_t)readNumber()), ...);
    }
    template <class... T>
    void number(T&... to) {
        ((to = (T)readNumber()), ...);
    }
    template <class... T>
    void colour(T&... to) {
        byte(to...);
        if (((to >= Room::COLOURS) || ...)) fail("a room has no colour with such a number");
    }
    void room(int& to) {
        byte(to);
        if (to >= Level::ROOMS) fail("a level has no room with such a number");
    }
    void text(std::string& to) {
        skip();
        next();  // the quote
        std::fill_n(behind_, NUMBER, '\0');
        to.clear();
        while (at_ < text_.size()) {
            char c = next();
            if (c == '"') return;
            if (c == '\\') c = next();
            to += c;
        }
        fail("a text has no end");
    }
    void path(Path& to) {
        for (WayPoint& p : to) number(p.x, p.z, p.y);
    }
    void space() {}
    void line() {}
    void zero() {}

    void fail(const std::string& what) {
        if (wrong.empty()) wrong = what;
    }
    std::string wrong;

  private:
    static bool blank(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
    static bool digit(char c) { return c >= '0' && c <= '9'; }

    char next() {
        return at_ < text_.size() ? (char)text_[at_++] : '\xff';
    }
    // As in the original this goes back one also after the end, where nothing was taken: numbers that are missing there
    // are made of the last character.
    void back() {
        if (at_ > 0) at_--;
    }
    void skip() {
        char c;
        do c = next();
        while (c == ' ' || c == '\t' || c == ',' || c == '\r' || c == '\n');
        back();
    }

    // Something that is no number is 0. The character after a number is gone, whatever it is.
    int readNumber() {
        skip();
        const bool minus = next() == '-';
        if (!minus) back();
        uint32_t n = 0;
        const char first = next();
        for (char c = first; digit(c); c = next()) n = n * 10 + (uint32_t)(c - '0');
        std::fill_n(behind_, NUMBER, '\0');
        for (int i = 0; i < 4; i++) behind_[8 + i] = behind_[12 + i] = (char)(n >> 8 * i);
        behind_[16] = first;
        return (int)(minus ? 0 - n : n);
    }
    Fix readFixed() {
        skip();
        char* to = behind_;
        for (char c = next(); digit(c) || c == '.' || c == 'e' || c == 'E' || c == '-'; c = next())
            if (to < behind_ + NUMBER) *to++ = c;
        // By way of a number of 32 bits, as in the original: large ones lose their last digits.
        const float value = std::trunc((float)valueOf(behind_, left_.data() + left_.size()) * 65536.0f);
        return value >= -2147483648.0f && value < 2147483648.0f ? (Fix)value : INT_MIN;
    }
    // As much of it as is a number: -12.34e-5, or 0.
    static double valueOf(const char* from, const char* end) {
        auto take = [&](std::string_view any) { return from < end && any.find(*from) != any.npos ? *from++ : '\0'; };
        std::string s;
        if (take("+-") == '-') s = "-";
        const size_t start = s.size();
        for (bool point = false; from < end && (digit(*from) || (*from == '.' && !point)); from++) {
            point |= *from == '.';
            s += *from;
        }
        if (s.size() == start || s.substr(start) == ".") return 0;
        bool tiny = false;
        if (take("eEdD")) {
            const char sign = take("+-");
            if (from < end && digit(*from)) {
                tiny = sign == '-';
                s += tiny ? "e-" : "e";
                for (; from < end && digit(*from); from++) s += *from;
            }
        }
        double v = 0;
        if (std::from_chars(s.data(), s.data() + s.size(), v).ec == std::errc::result_out_of_range)
            v = tiny ? 0 : HUGE_VAL;
        return v;
    }

    const Bytes& text_;
    size_t at_ = 0;
    static constexpr int NUMBER = 40;  // characters
    std::array<char, OF_PLAYER + NUMBER> left_{};
    char* behind_ = left_.data();
};

// ---- writing ----

class Writer {
  public:
    std::string out;

    // What follows it has no comma before it.
    void begin(const std::string& words) {
        out += words;
        first_ = true;
        lineStarted_ = false;
    }
    // What follows it has one.
    void add(const std::string& words) {
        out += words;
        first_ = lineStarted_ = false;
    }

    template <class... T>
    void fixed(const T&... v) {
        (put(decimal(v)), ...);
    }
    template <class... T>
    void byte(const T&... v) {
        (put(std::to_string(v & 0xff)), ...);
    }
    template <class... T>
    void word(const T&... v) {
        (put(std::to_string(v & 0xffff)), ...);
    }
    template <class... T>
    void small(const T&... v) {
        (put(std::to_string((int16_t)v)), ...);
    }
    template <class... T>
    void number(const T&... v) {
        (put(std::to_string((int32_t)v)), ...);
    }
    template <class... T>
    void colour(const T&... v) {
        byte(v...);
    }
    void room(int v) { byte(v); }
    void text(const std::string& s) { put('"' + s + '"'); }  // the original does not mark a quote in it either
    void path(const Path& path) {
        for (const WayPoint& p : path) {
            line();
            number(p.x, p.z, p.y);
        }
    }
    void space() { begin(" "); }
    void line() {
        out += '\n';
        lineStarted_ = true;
    }
    void zero() { fixed(0); }

  private:
    void put(const std::string& s) {
        if (lineStarted_) out += '\t';
        else if (!first_) out += ',';
        first_ = lineStarted_ = false;
        out += s;
    }
    // Six digits after the point; a half goes to the even one.
    static std::string decimal(Fix v) {
        const uint32_t size = v < 0 ? 0 - (uint32_t)v : (uint32_t)v;
        const uint64_t exact = (uint64_t)size * 1000000, rest = exact & 0xffff;
        uint64_t millionths = exact >> 16;
        if (rest > 0x8000 || (rest == 0x8000 && millionths % 2)) millionths++;
        std::string digits = std::to_string(millionths % 1000000);
        digits.insert(0, 6 - digits.size(), '0');
        return (v < 0 ? "-" : "") + std::to_string(millionths / 1000000) + '.' + digits;
    }

    bool first_ = true, lineStarted_ = false;
};

// ---- the words of the file ----

class Parser {
  public:
    Parser(Level& level, const Bytes& text) : level_(level), in_(text) {}

    std::string run() {
        bool named = false, placed = false;
        for (std::string w = in_.word(); !w.empty() && in_.wrong.empty(); w = in_.word()) {
            if (w == "IDENTIFIER") {
                in_.text(level_.identifier);
            } else if (w == "LEVEL") {
                readName();
                named = true;
            } else if (w == "PSAPH") {
                in_.startLine(Reader::OF_PLAYER);
                fields(in_, level_.player);
                placed = true;
            } else if (w == "ROOM") {
                startRoom();
            } else if (w == "END") {
                room_ = nullptr;
            } else if (w == "COLOR") {
                readColour();
            } else {
                readObject(w);  // or a word that means nothing
            }
        }
        if (!in_.wrong.empty()) return in_.wrong;
        if (!named) return "the name of the level is missing";
        if (!placed) return "the player is missing";
        if (!level_.rooms[(size_t)level_.player.room]) return "the player's room is missing";
        return {};
    }

  private:
    void readName() {
        const std::string name = in_.argument();
        const int n = find(LEVELS, name);
        if (n < 0) in_.fail("unknown level " + name);
        else level_.name = (Level::Name)n;
    }

    void startRoom() {
        int n = 0;
        in_.startLine(Reader::OF_ROOM);
        in_.number(n);
        if (n < 0 || n >= Level::ROOMS) return in_.fail("there is no room " + std::to_string(n));
        auto& room = level_.rooms[(size_t)n];
        if (!room) room.emplace();
        room_ = &*room;
        fields(in_, *room_);
    }

    void readColour() {
        if (!room_) return in_.fail("a colour outside of a room");
        int n = 0;
        in_.startLine(Reader::OF_COLOUR);
        in_.number(n);
        const std::string name = in_.argument();
        const int kind = find(COLOURS, name);
        if (n < 0 || n >= Room::COLOURS || kind < 0)
            return in_.fail("unknown colour " + std::to_string(n) + " " + name);
        Colour& c = room_->colours[(size_t)n] = Colour();
        c.kind = (Colour::Kind)kind;
        fields(in_, c);
    }

    void readObject(const std::string& name) {
        const int n = find(OBJECTS, name);
        if (n < 0) return;
        if (!room_) return in_.fail("an object outside of a room");
        const auto place = std::ranges::find(room_->objects, Object::FREE, &Object::kind);
        if (place == room_->objects.end()) return in_.fail("too many objects in a room");
        place->kind = (Object::Kind)(Object::FAN + n);
        OBJECTS[n].make(*place);
        in_.startLine(OBJECTS[n].behind);
        fields(in_, *place);
    }

    Level& level_;
    Reader in_;
    Room* room_ = nullptr;
};

void writeRoom(Writer& f, int number, Room room) {
    f.begin("ROOM ");
    f.number(number);
    fields(f, room);
    f.line();
    for (Object& o : room.objects) {
        const int n = o.kind - Object::FAN;
        if (n < 0 || n >= (int)std::size(OBJECTS)) continue;
        f.begin(std::string("\t") + OBJECTS[n].name + '\t');
        fields(f, o);
        f.add("\n");
    }
    f.add("\n");
    for (int i = 0; i < Room::COLOURS; i++) {
        Colour& c = room.colours[(size_t)i];
        if (c.kind == Colour::None) continue;
        f.begin("\tCOLOR\t" + std::to_string(i) + '\t' + COLOURS[c.kind] + '\t');
        fields(f, c);
        f.add("\n");
    }
    f.add("END\n\n");
}

}  // namespace

std::string Level::read(const Bytes& text) {
    auto fresh = std::make_unique<Level>();
    std::string wrong = Parser(*fresh, text).run();
    fresh->beforeLastFight = fresh->player;
    if (wrong.empty()) *this = std::move(*fresh);
    return wrong;
}

std::string Level::write() const {
    Writer f;
    f.add("IDENTIFIER \"" + identifier + "\"\nLEVEL " + folder() + "\n");
    if (player.room == LAST_ROOM) {  // the last fight always starts from its beginning
        const Player& p = beforeLastFight;
        f.begin("PSAPH " + std::to_string(LAST_ROOM) + ",-621.57,12.10,0.0,16384,0,");
        f.number(p.items);
        f.fixed(p.life);
        f.number(p.said[0], p.said[1]);
        f.byte(p.weapon);
        f.number(0, -1, 0);
    } else {
        Player p = player;
        f.begin("PSAPH ");
        fields(f, p);
    }
    f.add("\n");
    for (int i = 0; i < ROOMS; i++)
        if (rooms[(size_t)i]) writeRoom(f, i, *rooms[(size_t)i]);
    return std::move(f.out);
}

const char* Level::folder() const { return LEVELS[name]; }

}  // namespace foot
