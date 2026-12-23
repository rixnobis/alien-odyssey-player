#include "world.h"

#include <algorithm>
#include <stdexcept>

#include "audiokey.h"
#include "makers.h"
#include "panel.h"
#include "player.h"
#include "terminals.h"
#include "truck.h"

namespace foot {

namespace {
constexpr uint32_t KEY_NUMBERS = 0xbb0a0;  // which key does what, as the program has it without any settings
constexpr int LAST_ROOM = 76;
constexpr int ESCAPE = 1;  // on a PC keyboard
}  // namespace

Actor::Actor(World& w, Type t, unsigned f) : world(w), type(t), flags((uint16_t)f), room(w.roomNumber) {}

bool Actor::awake() {
    if (world.paused) return false;
    if (room == world.roomNumber) return true;
    world.remove(*this);
    return false;
}

World::World(Stage& s)
    : stage(s), host(s.host), program(s.program), audioKey(std::make_unique<AudioKey>(*this)),
      panel(std::make_unique<Panel>(*this)) {
    models.load(s.data);
    depth_.resize((size_t)Screen::W * Screen::H);
    openSounds();
}

World::~World() {
    removeAll();
    closeSounds();
}

// ---- actors ----

Actor* World::place(std::unique_ptr<Actor> a, size_t first, bool last) {
    Actor* const p = a.get();
    if (last) {
        for (size_t i = ACTORS; i-- > 0;)
            if (!actors_[i]) return actors_[i] = std::move(a), p;
    } else {
        for (size_t i = first; i < ACTORS; i++)
            if (!actors_[i]) return actors_[i] = std::move(a), p;
    }
    throw std::runtime_error("Too much is going on in this room");
}

void World::remove(Actor& a) {
    for (auto& p : actors_)
        if (p.get() == &a) {
            if (audioKey->touched == &a) audioKey->touched = nullptr;
            gone_.push_back(std::move(p));
            return;
        }
}

size_t World::placeOf(const Actor& a) const {
    size_t i = 0;
    while (i < ACTORS && actors_[i].get() != &a) i++;
    return i;
}

void World::removeAll() {
    for (auto& p : actors_) p.reset();
    gone_.clear();
}

Actor* World::find(Actor::Type t) const {
    for (const auto& a : actors_)
        if (a && a->type == t) return a.get();
    return nullptr;
}

// ---- rooms ----

void World::begin() {
    removeAll();
    roomNumber = -1;
    paused = terminal = truck = left = false;
    loadThis.clear();
    audioKey->close();
    audioKey->touched = nullptr;
    // The player is made after the room, but has the first place.
    firstPlace_ = 1;
    enterRoom(player.room);
    firstPlace_ = 0;
    add<Psaph>();
    makeCheats(*this);
    makeClock(*this);
    playLevelTune();
}

void World::enterRoom(int number) {
    const bool other = number != roomNumber;
    if (number < 0 || number >= Level::ROOMS || !level.rooms[(size_t)number])
        throw std::runtime_error("The level has no room " + std::to_string(number));
    roomNumber = number;
    view = viewDrawn_ = -1;
    if (other) stopRoomSounds();
    if (!files.load(stage.data, level.folder(), number, secondFile()))
        throw std::runtime_error("Missing: the pictures of room " + std::to_string(number));
    startBackground();
    files.resetParts();
    bool film = false;
    if (other) {
        for (int i = 0; i < Room::COLOURS; i++) makeColour(*this, i);
        if (number == LAST_ROOM) makeBoss(*this);
        for (Object& o : room().objects) {
            switch (o.kind) {
                case Object::FREE:
                case Object::MISTRESS:
                    break;
                case Object::AVC_PLAYER1:
                    playFilms(o.as<FilmOnEntry>().film, [this] { fadeIn(); },
                              level.name == Level::Commbunk ? DROP_LATE : 0);
                    o.kind = Object::FREE;
                    film = true;
                    break;
                case Object::STAFF_WORKER: case Object::LIZARD: case Object::SOLDIER: case Object::CENTURIAN:
                case Object::BASE_LEADER: case Object::DAK_ESCORT: case Object::DAK_MASTER:
                    makeFighter(*this, o);
                    break;
                case Object::INCAPACITATOR: case Object::INCAPGUNNER:
                    makeRobot(*this, o);
                    break;
                default:
                    makeThing(*this, o);
                    break;
            }
        }
    }
    if (film) fullVolume();
    else fadeIn({}, true);
    std::ranges::fill(stage.picture.px, uint8_t{0});
    files.startLoops();
}

void World::toSecondFile() {
    room().variant++;
    enterRoom(player.room);
}

void World::lookFrom(int views) {
    if (view >= 0 && views >> view & 1) return;
    for (int i = 0; i < RoomFiles::VIEWS; i++)
        if (views >> i & 1) {
            player.view = view = i;
            return;
        }
}

// ---- one picture ----

void World::readKeys() {
    const Input before = input_;
    input_ = host.input();
    // A move of the mouse waits until a screen asks for it, also through a film.
    if (!input_.moved && before.moved && !pointerTaken_) {
        input_.moved = true;
        input_.x = before.x;
        input_.y = before.y;
    }
    pointerTaken_ = false;
    for (size_t i = 1; i < keys_.size(); i++)
        if (input_.keys[i] && !held_[i]) lastTyped_ = (int)i;
    held_ = input_.keys;
    for (size_t i = 0; i < keys_.size(); i++)
        keys_[i] = !input_.keys[i] ? Up : keys_[i] == Eaten ? Eaten : Down;
}

bool World::readPointer() {
    if (input_.moved && !pointerTaken_) {
        pointerX = input_.x;
        pointerY = input_.y;
        pointerTaken_ = true;
    }
    pointerX = std::clamp(pointerX, 10, 300);
    pointerY = std::clamp(pointerY, 5, 180);
    return input_.fire;
}


bool World::key(Key k) const { return typed(program.at(KEY_NUMBERS, k)); }
void World::eat(Key k) {
    if (key(k)) keys_[(size_t)program.at(KEY_NUMBERS, k)] = Up;
}

// A screen of its own instead of the room.
void World::useTerminal() {
    const int before = room().variant;
    holdLoops(true);
    runTerminal(*this);
    if (room().variant != before) enterRoom(player.room);
    else if (!toPrison) fadeIn();
    paused = terminal = false;
    holdLoops(false);
}

bool World::picture() {
    if (truck) {
        truck = false;
        branchTune(-2);
        changeTune();
        riding = true;
        player.result = rideTruck(*this) ? 2 : 1;
        riding = false;
        stopSounds();
        stopTune();
        return false;
    }
    if (terminal) {
        changeTune();
        useTerminal();
    }
    for (Colour& c : room().colours) c.stoodOn = false;
    for (size_t i = 0; i < ACTORS; i++) {
        if (actors_[i]) actors_[i]->run();
        gone_.clear();
    }
    if (player.result) return false;
    changeTune();
    draw();
    host.scr.px = {};
    std::ranges::copy(stage.picture.px, host.scr.px.begin());
    host.show(Stage::TICK);
    // The keys are those that were down while this picture was shown, as for the original.
    readKeys();
    if (panel->life && !paused && typedOnce(ESCAPE)) {
        panel->openMenu();
        paused = true;
    }
    return player.result == 0;
}

void World::draw() {
    Canvas& c = stage.picture;
    if (paused) {
        panel->menu(c);
        drawFilm(c);
        return;
    }
    // Right after a room was entered there is no view yet, only what is drawn over it. A place in the dark has none at all.
    if (view < 0) {
        if (unseen_++ > 0) std::ranges::fill(c.px, uint8_t{0});
    } else {
        unseen_ = 0;
        const Room::View& v = room().views[view][room().variant ? 1 : 0];
        if (view != viewDrawn_) {
            viewDrawn_ = view;
            camera = files.cameras[(size_t)view];
            files.setView(view);
            setBackground(v.volume, v.pan);
        }
        files.draw(c, depth_);
        renderer.draw(models, camera, {(Angle)v.lightX, (Angle)v.lightY, v.light}, c, depth_);
    }
    panel->draw(c);
    drawSubtitle(c);
    audioKey->draw(c);
    giveHints();
}

}  // namespace foot
