// What happens when a button of a terminal is pressed.
#include <algorithm>

#include "terminals.h"
#include "weapons.h"

namespace foot {

namespace {

// The lists of the pages name a function of the original for each button. First those that go to another page.
struct Link {
    uint32_t act, page;
    bool map;  // of which the part is shown where the player is
};
constexpr Link LINKS[] = {
    {0x43c2c, 0xbf729, false}, {0x45f8a, 0xc08e5, false}, {0x474d0, 0xc1e2d, false}, {0x43f30, 0xbe01b, true},
    {0x43f7e, 0xbe56d, true},  {0x43fcc, 0xbee4b, true},  {0x4401a, 0xc0007, true},  {0x44068, 0xc071f, true},
    {0x440b6, 0xc36e1, true},  {0x44104, 0xc3df9, true},  {0x44152, 0xc4c29, true},  {0x441a0, 0xc3c33, true},
};
enum Act : uint32_t {
    LEAVE = 0x43ac3, BACK_PAGE = 0x43aee, FILES = 0x43b79, FILE_BEFORE = 0x48755, FILE_AFTER = 0x487f0,
    MAP_LEFT = 0x485e5, MAP_RIGHT = 0x4862e, MAP_UP = 0x4869c, MAP_DOWN = 0x486e5, DENY = 0x4815d, NOTHING = 0x4898a,
    FAN_PAGE = 0x481c2, REACTOR_PAGE = 0x48305, GATE_PAGE = 0x43cb9, GATE = 0x43e53,
    ALARM_PAGE = 0x4443b, ALARM_REFUSES = 0x444cc, ALARM = 0x446e7,
    BRIDGE_PAGE = 0x447fe, BRIDGE = 0x449d4, REPAIR_PAGE = 0x44a6f, REPAIR = 0x44c20,
    EMERGENCY_PAGE = 0x44ccc, EMERGENCY = 0x44e94,
    ENTRANCE_PAGE = 0x44fce, ENTRANCE = 0x4502d, BAY_PAGE = 0x450a7, BAY = 0x45106, PLANT_PAGE = 0x45180, PLANT = 0x45214,
    COVER_PAGE = 0x45313, COVER = 0x454f0, BEAM_PAGE = 0x455e9, BEAM = 0x4570b, SLAVE_PAGE = 0x4601a, SLAVE = 0x46194,
    WEAPON_1 = 0x459c7, WEAPON_2 = 0x45a88, WEAPON_3 = 0x45b49, WEAPON_4 = 0x45c0a, UPGRADE = 0x45edf,
    SWING_PAGE = 0x46278, SWING = 0x463cb, FURNACE_PAGE = 0x464b0, SLUG = 0x46761,
    SYSTEM_PAGE = 0x467a2, PIPES_PAGE = 0x46a60, FUEL_PAGE = 0x46d13, ELEMENT = 0x47348, MIX = 0x47429,
    CELLS_PAGE = 0x47658, CODE = 0x479a9, TRY_CODE = 0x47ae4, LIFT_PAGE = 0x47c91, LIFT = 0x47e9e,
    CAGE_PAGE = 0x47f18, CAGE = 0x48102
};
enum PageAt : uint32_t {
    FILES_AT = 0xc0ffd, GATE_AT = 0xbe1e1, ALARM_AT = 0xbe733, BRIDGE_AT = 0xbf011, REPAIR_AT = 0xbf1d7,
    EMERGENCY_AT = 0xbf39d, ENTRANCE_AT = 0xbf8ef, BAY_AT = 0xbfab5, PLANT_AT = 0xbfc7b, COVER_AT = 0xc01cd,
    BEAM_AT = 0xc0393, WEAPON_1_AT = 0xbeabf, WEAPON_2_AT = 0xc0e37, WEAPON_3_AT = 0xc318f, WEAPON_4_AT = 0xc3355,
    SLAVE_AT = 0xc0aab, SWING_AT = 0xc154f, FURNACE_AT = 0xc1715, SYSTEM_AT = 0xc18db, PIPES_AT = 0xc1aa1,
    FUEL_AT = 0xc1c67, CELLS_AT = 0xc489d, LIFT_AT = 0xc4a63, CAGE_AT = 0xc46d7, FAN_AT = 0xc11c3, REACTOR_AT = 0xc1389
};
// Texts
constexpr uint32_t DENIED = 0xb2278, FAILURE = 0xb2269, POWER_ON = 0xb23eb, POWER_OFF = 0xb23f9, UPGRADING = 0xb24ab,
                   SLAVE_ON = 0xb24d7, SLAVE_OFF = 0xb24e7, READING = 0xb2657;
// Names of films
constexpr uint32_t GATE_CLOSES = 0xb2227, GATE_OPENS = 0xb223f, ALARM_ON = 0xb2286, ALARM_OFF = 0xb229d,
                   BRIDGE_ON = 0xb22c4, BRIDGE_OFF = 0xb22db, REPAIRED = 0xb2301, EMERGENCY_OPENS = 0xb2328,
                   EMERGENCY_CLOSES = 0xb2343, ENTRANCE_FILM = 0xb236d, BAY_FILM = 0xb2393, PLANT_ON = 0xb23b9,
                   PLANT_OFF = 0xb23d3, COVER_CLOSES = 0xb2413, COVER_OPENS = 0xb242f, BEAM_OFF = 0xb2454,
                   CRYSTAL_BREAKS = 0xb246e, BEAM_ON = 0xb248a, SWING_OPENS = 0xb2506, SWING_CLOSES = 0xb2521,
                   SLUG_FILM = 0xb2567, FUEL_SPOILT = 0xb25c2, LIFT_FILM = 0xb2616;
constexpr uint32_t FILE_FILMS = 0xc5de9, MIX_FILMS = 0xbddf8;
constexpr uint32_t MIX_TABLE = 0xbde08;  // which of them: six i16 for each first element
constexpr int FILE_COUNT = 15;

constexpr int REFUSED = 0x72, READS = 0x71, PRESSED = 0x75;  // sounds
constexpr int STABLE = 3, ACTIVE = 0, DESTROYED = 2, UNKNOWN = 4;  // words
constexpr size_t MAP = 7;  // the button that is the map
constexpr int MAP_W = 123, MAP_H = 70, MAP_STEP = 4;

// The numbers that open the four cells, in the order the terminal shows them.
constexpr int CELL_CODES[4] = {249, 624, 887, 590};
constexpr size_t FIRST_CELL = 4;

}  // namespace

// ---- what many of them do ----

void Terminals::go(uint32_t page) {
    before_.push_back(page_);
    page_ = page;
    load(page);
}

void Terminals::goBack() {
    if (before_.empty()) return;
    page_ = before_.back();
    before_.pop_back();
    filmNext_ = false;
}

void Terminals::say(uint32_t text, Place place, int pictures) {
    messageText_ = program_.text(text);
    messageAt_ = place;
    message_ = pictures;
}

void Terminals::refuse(uint32_t text) {
    if (message_ == 0) {
        say(text, OnTop);
        world_.sound(REFUSED, nullptr, 0, &sound_);
    }
    quiet_ = true;
}

void Terminals::deny() { refuse(DENIED); }

bool Terminals::allowed(int clearance) {
    if (clearance_ >= clearance) return true;
    deny();
    return false;
}

void Terminals::loop(uint32_t film) {
    filmName_ = program_.text(film);
    filmNext_ = true;
}

void Terminals::light(size_t n, bool on) {
    Button& b = button(n);
    b.flags = on ? b.flags | SHOWN : b.flags & ~SHOWN;
}

// ---- one press ----

bool Terminals::act(Button& b) {
    for (const Link& l : LINKS)
        if (l.act == b.act) {
            go(l.page);
            findRoom_ = l.map;
            return true;
        }
    auto scroll = [&](int& at, int step, int last) { at = std::clamp(at + step, 0, std::max(last, 0)); };
    switch (b.act) {
        case LEAVE:
            leaving_ = true;
            break;
        case BACK_PAGE:
            goBack();
            break;
        case FILES:
            go(FILES_AT);
            loop((uint32_t)program_.at(FILE_FILMS, fileFilm_));
            break;
        case FILE_BEFORE:
            files(-1);
            break;
        case FILE_AFTER:
            files(1);
            break;
        case MAP_LEFT:
        case MAP_RIGHT: {
            Button& map = button(MAP);
            scroll(map.x, b.act == MAP_LEFT ? -MAP_STEP : MAP_STEP, sprites_.at(map.sprite).w - MAP_W);
            return false;
        }
        case MAP_UP:
        case MAP_DOWN: {
            Button& map = button(MAP);
            scroll(map.y, b.act == MAP_UP ? -MAP_STEP : MAP_STEP, sprites_.at(map.sprite).h - MAP_H);
            return false;
        }
        case DENY:
            deny();
            break;
        case FAN_PAGE:
            // The other fan never stops.
            word_ = b.room == 4 && !controls_.fanRuns() ? DESTROYED : ACTIVE;
            go(FAN_AT);
            break;
        case REACTOR_PAGE:
            if (controls_.reactor() == 0) word_ = STABLE;
            if (controls_.reactor() == 2) word_ = UNKNOWN;
            go(REACTOR_AT);
            break;
        case GATE_PAGE:
            if (!here(b)) {
                deny();
                break;
            }
            go(GATE_AT);
            button(4).sprite = controls_.ventClosed() ? 0x14a : 0x149;
            break;
        case GATE:
            switchVent(b);
            break;
        case ALARM_PAGE:
            if (!here(b)) {
                deny();
            } else if (allowed(1)) {
                go(ALARM_AT);
                button(4).sprite = controls_.alarm() == Controls::AlarmOff ? 0x163 : 0x165;
            }
            break;
        case ALARM_REFUSES:
            refuse(controls_.alarm() == Controls::AlarmBroken ? FAILURE : DENIED);
            break;
        case ALARM:
            if (controls_.alarm() == Controls::AlarmBroken) {
                if (message_ == 0) refuse(FAILURE);
                break;
            }
            controls_.switchAlarm();
            b.sprite = controls_.alarm() == Controls::AlarmOn ? 0x165 : 0x163;
            show(controls_.alarm() == Controls::AlarmOn ? ALARM_ON : ALARM_OFF);
            break;
        case BRIDGE_PAGE:
            if (!here(b)) {
                deny();
            } else if (allowed(1)) {
                go(BRIDGE_AT);
                light(3, controls_.bridgeOut());
                button(4).sprite = controls_.bridgeOut() ? 0x16e : 0x170;
            }
            break;
        case BRIDGE:
            controls_.switchBridge();
            b.sprite = controls_.bridgeOut() ? 0x16e : 0x170;
            light(3, controls_.bridgeOut());
            show(controls_.bridgeOut() ? BRIDGE_ON : BRIDGE_OFF);
            break;
        case REPAIR_PAGE:
            if (!allowed(1)) break;
            go(REPAIR_AT);
            button(3).sprite = controls_.maintained() ? 0x174 : 0x176;
            break;
        case REPAIR:
            if (controls_.maintained()) {
                refuse(FAILURE);
                break;
            }
            controls_.maintain();
            b.sprite = 0x174;
            light(3, true);
            show(REPAIRED);
            break;
        case EMERGENCY_PAGE:
            if (!here(b)) {
                deny();
            } else if (allowed(2)) {
                go(EMERGENCY_AT);
                button(4).sprite = controls_.emergencyLocked() ? 0x179 : 0x17b;
            }
            break;
        case EMERGENCY: {
            if (!controls_.escaping()) {
                deny();
                break;
            }
            controls_.switchEmergency();
            const bool locked = controls_.emergencyLocked();
            b.sprite = locked ? 0x179 : 0x17b;
            button(3).sprite = locked ? 0x17e : 0x17d;
            show(locked ? EMERGENCY_CLOSES : EMERGENCY_OPENS);
            break;
        }
        case ENTRANCE_PAGE:
            go(ENTRANCE_AT);
            loop(ENTRANCE_FILM);
            break;
        case BAY_PAGE:
            go(BAY_AT);
            loop(BAY_FILM);
            break;
        case ENTRANCE:
        case BAY:
            deny();
            filmGoesOn_ = true;
            break;
        case PLANT_PAGE:
            if (!allowed(1)) break;
            go(PLANT_AT);
            loop(controls_.plantPowered() ? PLANT_ON : PLANT_OFF);
            break;
        case PLANT:
            controls_.switchPlant();
            say(controls_.plantPowered() ? POWER_ON : POWER_OFF, InTheMiddle);
            loop(controls_.plantPowered() ? PLANT_ON : PLANT_OFF);
            filmWaits_ = true;
            break;
        case COVER_PAGE: {
            if (world_.roomNumber != 60 && (!controls_.slaveChannel() || controls_.escaping())) {
                deny();
                break;
            }
            go(COVER_AT);
            const bool closed = controls_.coverClosed();
            button(4).sprite = closed ? 0x186 : 0x188;
            button(3).sprite = closed ? 0x18b : 0x18a;
            break;
        }
        case COVER:
            switchCover();
            break;
        case BEAM_PAGE:
            if (controls_.escaping()) {
                deny();
            } else if (allowed(2)) {
                go(BEAM_AT);
                light(3, !controls_.beamOff());
            }
            break;
        case BEAM:
            switchBeam();
            break;
        case SLAVE_PAGE:
            if (!allowed(2)) break;
            go(SLAVE_AT);
            button(4).sprite = controls_.slaveChannel() ? 0x198 : 0x19a;
            break;
        case SLAVE:
            controls_.switchSlave();
            b.sprite = controls_.slaveChannel() ? 0x198 : 0x19a;
            say(controls_.slaveChannel() ? SLAVE_ON : SLAVE_OFF, OnTop);
            break;
        case WEAPON_1:
            weapons(WEAPON_1_AT, 1);
            break;
        case WEAPON_2:
            weapons(WEAPON_2_AT, 2);
            break;
        case WEAPON_3:
            weapons(WEAPON_3_AT, 3);
            break;
        case WEAPON_4:
            weapons(WEAPON_4_AT, 5);
            break;
        case UPGRADE:
            takeUpgrade(b);
            break;
        case SWING_PAGE:
            if (!here(b)) {
                deny();
            } else if (allowed(3)) {
                go(SWING_AT);
                light(3, controls_.swingBridgeOut());
                button(4).sprite = controls_.swingBridgeOut() ? 0x1a4 : 0x1a6;
            }
            break;
        case SWING:
            if (!allowed(3)) break;
            controls_.switchSwingBridge();
            b.sprite = controls_.swingBridgeOut() ? 0x1a4 : 0x1a6;
            light(3, controls_.swingBridgeOut());
            show(controls_.swingBridgeOut() ? SWING_OPENS : SWING_CLOSES);
            break;
        case FURNACE_PAGE:
            if (allowed(3)) go(FURNACE_AT);
            break;
        case SLUG:
            show(SLUG_FILM);
            break;
        case SYSTEM_PAGE:
        case PIPES_PAGE:
            if (!allowed(3)) break;
            go(b.act == SYSTEM_PAGE ? SYSTEM_AT : PIPES_AT);
            regulators_ = controls_.regulators();
            break;
        case FUEL_PAGE:
            if (clearance_ < 2 || controls_.fuel() == 2 || !here(b)) {
                deny();
                break;
            }
            go(FUEL_AT);
            elements_ = mixTime_ = 0;
            mix_ = NotMixed;
            if (!elementsSaid_) world_.sound(0x9f);
            elementsSaid_ = true;
            break;
        case ELEMENT:
            chooseElement(b);
            break;
        case MIX:
            mix();
            break;
        case CELLS_PAGE:
            if (!here(b) || clearance_ < 4) {
                deny();
                break;
            }
            go(CELLS_AT);
            for (int i = 0; i < 4; i++) light(FIRST_CELL + (size_t)i, controls_.cellLocked(i));
            break;
        case CODE:
            changeCode(b.value);
            break;
        case TRY_CODE:
            tryCode();
            break;
        case LIFT_PAGE: {
            if (!here(b) || clearance_ < 5) {
                deny();
                break;
            }
            go(LIFT_AT);
            const bool released = controls_.liftReleased();
            button(3).sprite = released ? 0x222 : 0x221;
            button(4).sprite = released ? 0x225 : 0x223;
            break;
        }
        case LIFT:
            if (controls_.liftReleased()) {
                deny();
                break;
            }
            controls_.switchLift();
            b.sprite = 0x225;
            button(3).sprite = 0x222;
            show(LIFT_FILM);
            break;
        case CAGE_PAGE:
            if (!here(b) || clearance_ < 5) {
                deny();
                break;
            }
            go(CAGE_AT);
            button(4).sprite = 0x22a;
            break;
        case CAGE:
            world_.toPrison = true;
            b.sprite = 0x22c;
            button(3).sprite = 0x229;
            cage_ = 30;
            world_.sound(PRESSED, nullptr, 0, &sound_);
            break;
        default:
            break;
    }
    return true;
}

// ---- the longer ones ----

// The films about persons and techniques go around.
void Terminals::files(int step) {
    fileFilm_ = (fileFilm_ + step + FILE_COUNT) % FILE_COUNT;
    say(READING, InTheMiddle, 25);
    loop((uint32_t)program_.at(FILE_FILMS, fileFilm_));
    filmWaits_ = true;
    world_.sound(READS, nullptr, 0, &sound_);
}

void Terminals::switchVent(Button& b) {
    if (controls_.reactor() != 0) return deny();
    controls_.switchVent();
    b.sprite = controls_.ventClosed() ? 0x14a : 0x149;
    show(controls_.ventClosed() ? GATE_CLOSES : GATE_OPENS);
}

void Terminals::switchCover() {
    const bool before = controls_.coverClosed();
    controls_.switchCover();
    const bool closed = controls_.coverClosed();
    if (before == closed) return deny();
    button(4).sprite = closed ? 0x186 : 0x188;
    button(3).sprite = closed ? 0x18b : 0x18a;
    show(closed ? COVER_CLOSES : COVER_OPENS);
}

// Without its lens the beam destroys the crystal, and everything has to run.
void Terminals::switchBeam() {
    const bool before = controls_.beamOff();
    controls_.switchBeam();
    const bool off = controls_.beamOff();
    if (before == off) return deny();
    if (controls_.escaping()) return refuse(FAILURE);
    if (off) {
        light(3, false);
        show(BEAM_OFF);
    } else if (controls_.crystalBroken()) {
        controls_.escape();
        light(3, false);
        show(CRYSTAL_BREAKS);
        world_.playTune(World::CountdownTune);
        world_.sound(0x9a);
    } else {
        light(3, true);
        show(BEAM_ON);
    }
}

void Terminals::weapons(uint32_t page, int clearance) {
    if (!allowed(clearance)) return;
    go(page);
    upgrade_ = upgradeSaid_ = world_.player.weapon;
    upgradeShown_ = upgrade_ * 12;
}

void Terminals::takeUpgrade(const Button& b) {
    if (upgrade_ >= b.value) return;
    upgrade_ = b.value;
    const int room = world_.roomNumber;
    if (room == 19) setWeapon(world_, 1);
    if (room == 50) setWeapon(world_, 2);
    if (room == 22) setWeapon(world_, 3);
    if (room == 75) setWeapon(world_, 4);
    say(UPGRADING, OnTop);
}

// ---- the fuel ----

// Two at a time: a third one takes the place of the first.
void Terminals::chooseElement(const Button& b) {
    if (elements_ >> b.value & 1) return;
    int count = 0;
    for (int i = 0; i < 6; i++) count += elements_ >> i & 1;
    int& slot = chosen_[(size_t)oldest_];
    if (count == 2) elements_ ^= 1 << slot;
    slot = b.value;
    oldest_ ^= 1;
    elements_ |= 1 << b.value;
}

void Terminals::mix() {
    int count = 0;
    for (int i = 0; i < 6; i++) count += elements_ >> i & 1;
    if (count != 2 || mix_ != NotMixed) return;
    constexpr int RIGHT_ONES = 0x11;
    mixTime_ = 30;
    mix_ = Mixed;
    if ((elements_ & RIGHT_ONES) != RIGHT_ONES) return;
    controls_.spoilFuel();
    mix_ = Spoilt;
}

void Terminals::drawMix(Button& b) {
    canvas().draw(sprites_.at(b.sprite), b.x, b.y);
    if (mixTime_ == 0) return;
    if (++b.sprite > 0x1d8) b.sprite = 0x1d4;
    if (--mixTime_) return;
    if (mix_ == Spoilt) {
        filmName_ = program_.text(FUEL_SPOILT);
    } else {
        int first = 0;
        while (first < 5 && !(elements_ >> first & 1)) first++;
        int second = first + 1;
        while (second < 5 && !(elements_ >> second & 1)) second++;
        filmName_ = program_.text((uint32_t)program_.at(MIX_FILMS, program_.shortAt(MIX_TABLE, first * 6 + second)));
    }
    filmOn_ = true;
    filmNext_ = filmWaits_ = false;
}

// ---- the cells ----

void Terminals::changeCode(int which) {
    int& digit = code_[(size_t)which % 3];
    const int now = digit + (which < 3 ? 1 : -1);
    digit = std::clamp(now, 0, 9);
    if (digit != now) quiet_ = true;
}

void Terminals::tryCode() {
    const int code = code_[0] * 100 + code_[1] * 10 + code_[2];
    for (int i = 0; i < 4; i++)
        if (code == CELL_CODES[i] && controls_.cellLocked(i)) {
            controls_.openCell(i);
            return light(FIRST_CELL + (size_t)i, false);
        }
    world_.sound(REFUSED, nullptr, 0, &sound_);
    quiet_ = true;
}

}  // namespace foot
