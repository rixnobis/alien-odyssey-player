// What is heard in the rooms: samples, spoken lines with their subtitles, the background sound of a room, and music that
// follows what goes on.
#include "sound.h"

#include <algorithm>
#include <cmath>

#include "world.h"

namespace foot {

namespace {

// Where the program has its tables.
constexpr uint32_t BANKS = 0xc7370;        // eleven of 40 bytes: name, number before the first, number after the last, kind
constexpr uint32_t STEPS = 0xc6ee8;        // five for each sound: one for each surface
constexpr uint32_t SAMPLES = 0xc6f34;      // a byte for each sound
constexpr uint32_t LINES = 0xc6fbc;        // nine bytes for each spoken line: sample, i32 text, i32 pictures
constexpr uint32_t TEXTS = 0xc6e08;        // pointers to six pointers
constexpr uint32_t GOTCHA = 0xc6eb4;       // twelve shorts
constexpr uint32_t TUNES = 0xc7168;        // five of 20 bytes, names first: General MIDI, Sound Blaster
constexpr uint32_t COMMBUNK_PARTS = 0xc71d4;   // a byte for each room
constexpr uint32_t ARMOURY_PARTS = 0xc7311;    // the same
constexpr uint32_t REACTOR_PARTS = 0xc735e;    // a byte for each number of destroyed regulators
constexpr uint32_t COUNTDOWN_PARTS = 0xc7211;  // pairs: part, pictures that are left when it starts
constexpr uint32_t REACTOR_ROOMS = 0xbbdc8;    // eight
constexpr uint32_t REACTOR_SOUNDS = 0xbbde8;   // nine names

constexpr int FIRST_SAMPLE = 0x13, FIRST_LINE = 0x88, END_OF_LINES = 0xb7;
constexpr int SAMPLE_RATE = 22050;
enum BankNumber { ArmouryBank = 1, CommbunkBank = 2, TerminalBank = 7 };

// How loud a voice is on one side. In the middle both sides are as loud as they get.
float loudness(int volume, int side) {
    if (volume == 0) return 0;
    return (float)(volume + 1) / 128 * (float)(side < 63 ? side * 2 : 128) / 128;
}
float leftOf(Hearing h) { return loudness(h.volume, 127 - h.side); }
float rightOf(Hearing h) { return loudness(h.volume, h.side); }

Hearing inRange(Hearing h) { return {std::clamp(h.volume, 0, 126), std::clamp(h.side, 0, 127)}; }

::Sound unpack(const Bytes& file, size_t at, size_t blocks) {
    if (at > file.size()) return nullptr;
    blocks = std::min(blocks, (file.size() - at) / 17);
    if (blocks == 0) return nullptr;
    auto s = std::make_shared<Sample>();
    s->rate = SAMPLE_RATE;
    int history[2][2] = {};
    unpackSound(&file[at], blocks, 1, history, s->px);
    return s;
}

// A file with one sound, *.ASF. Its own rate is not used.
::Sound loadSound(const GameData& d, const std::string& name) {
    Bytes b;
    return d.load(name, b) ? unpack(b, 0x2c, u32at(b, 0x18)) : nullptr;
}

// The first object of a room, also when it is no longer in use.
template <class T>
const T* firstObject(const Level& l, int room) {
    const auto& r = l.rooms[(size_t)room];
    return r ? std::get_if<T>(&r->objects[0].is) : nullptr;
}

bool secondFileOf(const Level& l, int room) {
    const auto& r = l.rooms[(size_t)room];
    return r && r->variant != 0;
}

bool boxDestroyed(const Level& l, int room) {
    const DestructBox* b = firstObject<DestructBox>(l, room);
    return b && b->state == 2;
}

bool beamOff(const Level& l) {
    const Crystal* c = firstObject<Crystal>(l, 43);
    return c && c->beam != 0;
}

std::string roomFolder(const Level& l) { return std::string("GRAPHICS/") + l.folder() + "/ROOMDATA/"; }

}  // namespace

uint8_t whiteOf(const uint8_t* colours) {
    int best = 1 << 30, pick = 0;
    for (int i = 0; i < 128; i++) {
        const uint8_t* c = colours + i * 3;
        const int r = c[0] - 255, g = c[1] - 255, b = c[2] - 255, d = r * r + g * g + b * b;
        if (d < best) {
            best = d;
            pick = i;
        }
    }
    return (uint8_t)pick;
}

// ---- voices ----

void World::openSounds() {
    for (size_t i = 0; i < heard_.banks.size(); i++) {
        const std::string name = program.text((uint32_t)program.at(BANKS + (uint32_t)i * 40));
        Heard::Bank& b = heard_.banks[i];
        b.file = stage.needFile("SOUND/" + name + ".ASL");
        b.samples.assign(std::min<size_t>(u32at(b.file, 0), 256), nullptr);
    }
    if (stage.small.glyphs.empty()) stage.needFont(stage.small, "GLOBAL/FONT.BIN", 13);
    const Bytes instruments = stage.needFile("DRIVERS/SAMPLE.OPL");
    auto held = host.audio.lock();
    host.audio.music().setBank(instruments);
}

void World::closeSounds() {
    stopTune();
    stopSounds();
    host.audio.fadeSounds(1);
    Bytes instruments;  // the other parts have their own
    if (!host.data.load("FOREST/AUDIO/SAMPLE.OPL", instruments)) return;
    auto held = host.audio.lock();
    host.audio.music().setBank(instruments);
}

size_t World::bankOf(int number) const {
    size_t i = 0;
    while (i < heard_.banks.size() && number >= program.byteAt(BANKS + (uint32_t)i * 40 + 8)) i++;
    return i;
}

// Null when it is in a bank that is not there now.
::Sound World::sampleOf(int number) {
    const size_t i = bankOf(number);
    if (i == heard_.banks.size()) return nullptr;
    if ((i == ArmouryBank && level.name == Level::Commbunk) || (i == CommbunkBank && level.name != Level::Commbunk) ||
        (i == TerminalBank && !atTerminal))
        return nullptr;
    Heard::Bank& b = heard_.banks[i];
    const int index = number - program.byteAt(BANKS + (uint32_t)i * 40 + 4) - 1;
    if (index < 0 || index >= (int)b.samples.size()) return nullptr;
    ::Sound& s = b.samples[(size_t)index];
    const size_t entry = 4 + (size_t)index * 8;
    if (!s) s = unpack(b.file, 4 + b.samples.size() * 8 + u32at(b.file, entry), u32at(b.file, entry + 4));
    return s;
}

// The first free voice takes it. For a spoken line one is made free: the last that does not loop, or the last.
int World::start(const ::Sound& s, bool loop, Hearing h, bool spoken, bool stays) {
    Audio& audio = host.audio;
    auto freeVoice = [&] {
        int v = 0;
        while (v < Heard::VOICES && audio.busy(v)) v++;
        return v;
    };
    int v = freeVoice();
    if (v == Heard::VOICES && spoken) {
        v = Heard::VOICES - 1;
        while (v > 0 && heard_.voices[(size_t)v].loop) v--;
        if (heard_.voices[(size_t)v].loop) v = Heard::VOICES - 1;
        stopSound({heard_.voices[(size_t)v].id});
    }
    if (!s || v == Heard::VOICES) return 0;
    if (++heard_.count >= 0x12492492) heard_.count = 1;
    const int id = v + heard_.count * Heard::VOICES;
    heard_.voices[(size_t)v] = {id, loop, stays};
    audio.playAt(v, s, loop, leftOf(h), rightOf(h));
    return id;
}

void World::stopSound(const Sound& handle) {
    if (handle.id <= 0) return;
    const int v = handle.id % Heard::VOICES;
    if (heard_.voices[(size_t)v].id != handle.id) return;
    host.audio.stopAt(v);
    heard_.voices[(size_t)v].id = 0;
}

void World::moveSound(const Sound& handle, Hearing h) {
    if (handle.id <= 0) return;
    const int v = handle.id % Heard::VOICES;
    if (heard_.voices[(size_t)v].id != handle.id) return;
    h = inRange(h);
    host.audio.moveAt(v, leftOf(h), rightOf(h));
}

void World::stopSounds() {
    for (int v = 0; v <= Heard::ROOM; v++) {
        host.audio.stopAt(v);
        heard_.voices[(size_t)v].id = 0;
    }
}

void World::soundsAtFullVolume() { host.audio.fadeSounds(1); }

void World::holdSounds(bool on) {
    for (int v = 0; v < Heard::VOICES; v++) host.audio.holdAt(v, on);
}

void World::holdLoops(bool on) {
    for (int v = 0; v < Heard::VOICES; v++)
        if (heard_.voices[(size_t)v].loop) host.audio.holdAt(v, on);
}

// How near it is comes from the depth in the picture, and what is behind the camera is heard on the other side.
Hearing World::hear(const Vector& place) const {
    const Renderer::Seen s = Renderer::project(files.cameras[(size_t)std::max(view, 0)], place);
    const double w = s.w;
    const float across = (float)(s.x / w);
    float side = 126, depth = (float)(-1.0 - s.z / w);
    if (!(across * 64.0 + 64.0 >= 126)) side = (float)(across * 64.0 + 64.0);
    Hearing h;
    h.side = side > 0 ? (int)side : 0;
    depth = (float)(depth * 10000.0);
    if (depth < 0) {
        depth = -depth;
        h.side = 127 - h.side;
    }
    h.volume = depth > 10 ? (int)std::min(depth, 126.0f) : 10;
    return h;
}

void World::play(int n, int surface, Sound* handle, bool loop, const Vector* place) {
    if (handle) stopSound(*handle);
    if (n < 0 || n >= END_OF_LINES) return;
    int number;
    const bool spoken = n >= FIRST_LINE;
    if (n < FIRST_SAMPLE) {
        number = program.byteAt(STEPS + (uint32_t)(n * 5 + std::clamp(surface, 0, 4)));
    } else if (!spoken) {
        number = program.byteAt(SAMPLES + (uint32_t)n);
    } else {
        const uint32_t line = LINES + (uint32_t)(n - FIRST_LINE) * 9;
        number = program.byteAt(line);
        if (stage.settings.subtitles) {
            const uint32_t languages = (uint32_t)program.at(TEXTS, program.at(line + 1));
            heard_.text = program.text((uint32_t)program.at(languages, stage.settings.language));
            heard_.left = program.at(line + 5);
            heard_.white = whiteOf(models.palette());
        }
    }
    if (number == 0) return;
    Hearing h;
    if (place) {
        if (view < 0) return;
        h = hear(*place);
    }
    const bool stays = program.at(BANKS + (uint32_t)bankOf(number) * 40 + 12) != 0;
    const int id = start(sampleOf(number), loop, h, spoken, stays);
    if (handle) handle->id = id;
}

void World::sound(int n, const Node* at, int surface, Sound* handle, bool loop) {
    if (!at) return play(n, surface, handle, loop, nullptr);
    const Vector place = ModelStore::toWorld(*at).place();
    play(n, surface, handle, loop, &place);
}

void World::soundAt(int n, const Vector& place, int surface, Sound* handle, bool loop) {
    play(n, surface, handle, loop, &place);
}

// ---- the sound of a room ----

void World::startRoomSound(bool otherRoom) {
    chooseTunePart();
    for (int v = 0; v < Heard::VOICES && otherRoom; v++)
        if (!heard_.voices[(size_t)v].stays) {
            host.audio.stopAt(v);
            heard_.voices[(size_t)v].id = 0;
        }
    const std::string name = roomFolder(level) + "R" + std::to_string(roomNumber) + (secondFile() ? "B" : "") + ".ASF";
    ::Sound s = loadSound(host.data, name);
    if (!s && level.name == Level::Armoury && roomNumber >= 45 && roomNumber <= 60) s = reactorSound();
    host.audio.stopAt(Heard::ROOM);
    if (s) host.audio.playAt(Heard::ROOM, s, true, 0, 0);
}

void World::setRoomSound() {
    if (view < 0) return;
    const Room::View& v = room().views[view][secondFile()];
    Hearing h = inRange({v.volume, v.pan});
    if (level.name == Level::Commbunk && (roomNumber == 42 || roomNumber == 43) && beamOff(level)) h = {0, 64};
    host.audio.moveAt(Heard::ROOM, leftOf(h), rightOf(h));
}

int World::destroyedRegulators() const {
    int n = 0;
    for (int i = 0; i < 8; i++) {
        const int number = program.at(REACTOR_ROOMS, i);
        const Regulator* r = number >= 0 && number < Level::ROOMS ? firstObject<Regulator>(level, number) : nullptr;
        n += r && r->state != 0;
    }
    return n;
}

::Sound World::reactorSound() const {
    const std::string name = program.text((uint32_t)program.at(REACTOR_SOUNDS, destroyedRegulators()));
    return loadSound(host.data, roomFolder(level) + name + ".ASF");
}

void World::changeReactorSound() {
    host.audio.stopAt(Heard::ROOM);
    if (::Sound s = reactorSound()) host.audio.playAt(Heard::ROOM, s, true, 0, 0);
    if (view < 0) return;
    const Room::View& v = room().views[view][secondFile()];
    const Hearing h = inRange({v.volume, v.pan});
    host.audio.moveAt(Heard::ROOM, leftOf(h), rightOf(h));
}

// ---- music ----

void World::pickTune(int number) {
    stopTune();
    bool fm;
    {
        auto held = host.audio.lock();
        fm = host.audio.music().fm();
    }
    const std::string name = program.text((uint32_t)program.at(TUNES + (uint32_t)number * 20, fm));
    if (name.empty() || !host.data.load("SOUND/" + name + ".XMI", heard_.tuneFile)) return;
    heard_.part = std::abs(partOf(number, 0, 0));
    heard_.tune = number;
}

void World::startTune() {
    if (heard_.tune < 0) return;
    auto held = host.audio.lock();
    host.audio.music().playParts(heard_.tuneFile, heard_.part);
}

void World::playTune(int number) {
    pickTune(number);
    startTune();
}

void World::playLevelTune() {
    if (films.tune) return;
    if (level.name != Level::Commbunk) playTune(ArmouryTune);
    else playTune(player.time == -1 ? CommbunkTune : CountdownTune);
}

void World::stopTune() {
    if (heard_.tune < 0) return;
    heard_.tune = -1;
    auto held = host.audio.lock();
    host.audio.music().stop();
}

void World::escapeTune(int part) { heard_.escape = part; }

void World::chooseTunePart() {
    if (heard_.tune != CommbunkTune && heard_.tune != CountdownTune && heard_.tune != ArmouryTune) return;
    bool ended;
    int part, wanted;
    {
        auto held = host.audio.lock();
        const Music& m = host.audio.music();
        ended = m.ended();
        part = m.part();
        wanted = m.wanted();
    }
    if (ended) return stopTune();
    wanted = partOf(heard_.tune, part, wanted);
    auto held = host.audio.lock();
    host.audio.music().want(wanted);
    if (heard_.tune == CountdownTune && (heard_.escape == -3 || heard_.escape == -4)) host.audio.music().endAfter(3, 4);
}

// The part of a tune that fits what goes on, as Music::want() takes it. `part` is the one that is on.
int World::partOf(int tune, int part, int wanted) {
    if (tune == CommbunkTune) return commbunkPart(part, wanted);
    if (tune == CountdownTune) return part == 0 ? countdownPart() : heard_.escape;
    if (tune == ArmouryTune) return armouryPart(part);
    return 1;
}

// It starts so that it ends together with the countdown.
int World::countdownPart() {
    heard_.escape = 0;
    for (int i = 0; i < 32; i++)
        if (program.at(COUNTDOWN_PARTS, i * 2 + 1) < player.time) return program.at(COUNTDOWN_PARTS, i * 2);
    return 0;
}

int World::commbunkPart(int part, int wanted) {
    const bool second = secondFile();
    switch (roomNumber) {
        case 1: return part == 1 || part == 2 ? 2 : 1;
        case 4:
            if (films.on && part != 5) return -5;
            return second ? 6 : -3;
        case 10:
            if (room().colours[4].state == 0 || atTerminal) return -7;
            if (films.on || second) return -11;
            if (view >= 2) return -10;
            return part == 7 ? 8 : 9;
        case 19: return !films.on && part != 15 ? -14 : -15;
        case 21: return part == 20 ? -21 : part == 21 ? 22 : -22;
        case 37:
        case 39: return wanted;
        case 40:
            if (!second) return -25;
            if (!said(0)) {
                setSaid(0, true);
                return -29;
            }
            return part == 29 ? 30 : -30;
        case 42: return beamOff(level) ? -35 : -32;
        case 43: return beamOff(level) ? -35 : -33;
        case 46: return -36;
        case 48: return second ? -44 : -38;
        case 52: return view == 3 || view == 4 ? -40 : -36;
        default: return -program.byteAt(COMMBUNK_PARTS + (uint32_t)roomNumber);
    }
}

int World::armouryPart(int part) const {
    // An opening that is played once, then the part itself.
    auto after = [&](int first, int then) { return part == first || part == then ? then : -first; };
    if (roomNumber >= 45 && roomNumber < 60)
        return -program.byteAt(REACTOR_PARTS + (uint32_t)destroyedRegulators());
    switch (roomNumber) {
        case 1: return after(100, 1);
        case 15: return after(12, 13);
        case 19: return after(36, 37);
        case 21:
            if (!secondFileOf(level, 21)) return -28;
            return part == 28 ? -29 : part == 29 ? 30 : -30;
        case 30:
        case 34: return after(41, 42);
        case 41: return player.items & SLIME_COAT ? 45 : 47;
        case 76: return after(59, 60);
        default: return -program.byteAt(ARMOURY_PARTS + (uint32_t)roomNumber);
    }
}

// ---- what is said ----

void World::drawSubtitle(Canvas& c, const uint8_t* colours) {
    films.shown = false;
    if (heard_.left == 0) return;
    stage.drawStrip(c, heard_.text, c.h - 5, colours ? whiteOf(colours) : heard_.white);
    heard_.left--;
}

void World::sayOnce(int flag, int n) {
    if (heard_.left != 0 || said(flag)) return;
    setSaid(flag, true);
    sound(n);
}

void World::sayGotcha() {
    if (heard_.left != 0 || random() % 2 != 0 || player.life <= 0) return;
    sound(program.shortAt(GOTCHA, random() % 12));
}

void World::roomSpeech(bool drawn) {
    const int n = roomNumber;
    if (n < 0) return;
    // Whether the player is on something else than colour 0 or a lift.
    auto onTheWay = [&] {
        const Actor* p = psaph();
        const int colour = p ? files.colour(p->x, p->z) : 0;
        return colour != 0 && room().colours[(size_t)colour].kind != Colour::Lift;
    };
    if (level.name != Level::Commbunk) {
        if (!drawn) {
            if (n == 16 && secondFile()) sayOnce(14, 0xa1);
            return;
        }
        if (n == 1) sayOnce(20, 0xb5);
        if (n == 30) sayOnce(15, 0xa3);
        if (n == 40 && onTheWay()) sayOnce(16, 0xa6);
        if (n == 41 && player.life < fix(13)) sayOnce(18, 0xa5);
        if (n == 65 && onTheWay()) sayOnce(21, 0xb6);
        return;
    }
    if (!drawn) {
        if (n == 4 && secondFile()) sayOnce(4, 0x8b);
        else if (n == 10 && boxDestroyed(level, 10)) sayOnce(7, 0x8e);
        else if (n == 48 && secondFile()) sayOnce(19, 0xb4);
        return;
    }
    if (n == 1) {
        sayOnce(1, 0xb3);
    } else if (n == 8) {
        sayOnce(5, 0x8c);
    } else if (n == 21) {
        if (onTheWay()) sayOnce(11, 0x95);
    } else if (n == 17) {
        if (secondFile() && boxDestroyed(level, 17)) sayOnce(9, 0x92);
    } else if (n == 43 && view == 2) {
        const Crystal* c = firstObject<Crystal>(level, 43);
        if (c && c->broken != 1) sayOnce(13, 0x9b);
    } else if (n == 40 && !secondFile()) {
        const auto& colours = room().colours;
        const auto lift = std::find_if(colours.begin(), colours.end(),
                                       [](const Colour& c) { return c.kind == Colour::Lift; });
        if (lift != colours.end() && lift->state == 0) sayOnce(12, 0x99);
    }
}

}  // namespace foot
