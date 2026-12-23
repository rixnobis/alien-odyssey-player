#include "panel.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "audiokey.h"

namespace foot {

namespace {

// Sprites
constexpr int FRAME = 0x23e, BADGE = 0x23f, KEY = 0x240, HANDS = 0x241, DIGITS = 0x24b, PER_CENT = 0x255, COLON = 0x256,
              HEART = 0x257, MENU = 0x25b;

// Lists of a word in the six languages
constexpr uint32_t OPTIONS = 0xc64c2, LEAVE = 0xc650a, SUBTITLES = 0xc653a, MUSIC = 0xc659a, EFFECTS = 0xc65ca,
                   SAVED = 0xc6432, EMPTY = 0xc644a, UNDEFINED = 0xc6462, OVERWRITE = 0xc647a, YES = 0xc6492,
                   NO = 0xc64aa, LOAD = 0xc6612;
constexpr uint32_t MAIN_ROWS = 0xc662a, SUBTITLE_ROWS = 0xc664e, LEAVE_ROWS = 0xc6646;  // lists of such lists
constexpr int ROWS = 7;
enum Row { SaveRow, LoadRow, SubtitlesRow, MusicRow, EffectsRow, LeaveRow, ReturnRow };

constexpr int ESCAPE = 1, UP = 72, DOWN = 80, ENTER = 28, RUB_OUT = 14, LETTER_Q = 16;
constexpr int FULL = 127, LONGEST = 19;
constexpr int SLOT_TOP = 52, LINE = 15;  // places on the screen

// What the keys type, by their numbers on a PC keyboard.
constexpr const char* TYPES = "\0\0" "1234567890" "\0\0\0\0" "QWERTYUIOP" "\0\0\0\0" "ASDFGHJKL" "\0\0\0\0\0" "ZXCVBNM"
                              "\0\0\0\0\0\0" " ";
constexpr int TYPING_KEYS = 58;

Bytes readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return in ? Bytes(std::istreambuf_iterator<char>(in), {}) : Bytes();
}

}  // namespace

Panel::Panel(World& w) : world_(w), writer_{sprites, w.program} {
    const GameData& d = w.stage.data;
    sprites.load(d, "GLOBAL/FONT.BIN", 0);
    sprites.load(d, "GRAPHICS/PANEL/PANEL.BIN", FRAME);
    sprites.load(d, "GRAPHICS/PANEL/SAVEGAME.BIN", MENU);
}

// ---- over the rooms ----

void Panel::number(Canvas& c, int digit, int x, int y) { c.draw(sprites.at(DIGITS + digit), x, y); }

void Panel::draw(Canvas& c) {
    const Player& p = world_.player;
    c.draw(sprites.at(FRAME), 2, 2);
    // Only a small piece of the line that shows the heart is seen; it runs to the left.
    if (--heart_ < -5) heart_ = 34;
    c.left = heart_ + 12;
    c.right = heart_ + 18;
    c.top = 8;
    c.bottom = 28;
    c.draw(sprites.at(HEART + life * 4 / 101), 12, 8);
    c.noClip();
    const int tens = life % 100 / 10;
    if (life / 100) number(c, life / 100, 19, 22);
    if (life / 100 || tens) number(c, tens, 26, 22);
    number(c, life % 10, 33, 22);
    c.draw(sprites.at(PER_CENT), 40, 22);

    int hand = 0;
    for (int i = 0; i < 6; i++)
        if (p.items & (unsigned)STAFF_HAND << i) hand = i + 1;
    if (hand) {
        c.draw(sprites.at(BADGE), 60, 7);
        c.draw(sprites.at(HANDS + hand), 72, 21);
    }
    if (p.items & AUDIO_KEY) {
        const AudioKey& k = *world_.audioKey;
        const bool blinks = k.touched && !k.on && k.touchedColour->code;
        if (!blinks || blink_ & 4) c.draw(sprites.at(KEY), 92, 4);
        if (blinks && --blink_ == 0) blink_ = 7;
    }
    if (p.time == -1) return;
    const int seconds = p.time / 15;
    c.draw(sprites.at(FRAME), 260, 2);
    number(c, seconds / 60, 276, 15);
    if (colon_ & 8) c.draw(sprites.at(COLON), 282, 15);
    if (--colon_ < 0) colon_ = 15;
    number(c, seconds % 60 / 10, 287, 15);
    number(c, seconds % 60 % 10, 294, 15);
}

// ---- the menu ----

void Panel::openMenu() {
    open_ = true;
    page_ = Main;
    leaveRow_ = 1;
    move_ = 0;
    const uint8_t* colours = world_.models.palette();
    bright_ = nearestOf128(colours, 0xe0, 0xe0, 0xe0);
    dark_ = nearestOf128(colours, 0x80, 0x80, 0x80);
    auto from100 = [](int v) { return (v * FULL + 99) / 100; };
    music_ = from100(world_.host.musicVolume);
    effects_ = from100(world_.host.soundVolume);
    world_.holdSounds(true);
}

void Panel::leaveMenu() {
    open_ = false;
    world_.paused = false;
}

void Panel::line(Canvas& c, uint32_t words, int y, bool bright) {
    const Program& p = world_.program;
    writer_.write(c, p.text((uint32_t)p.at(words, world_.stage.settings.language)), 160, y, Put::Centre,
                  bright ? bright_ : dark_);
}

// False as long as the key or the button that did the last thing is still down.
bool Panel::letGo() {
    if (heldKey_ && !world_.typed(heldKey_)) {
        world_.forgetKeys();
        heldKey_ = 0;
        chosen_ = false;
    }
    if (heldButton_) heldButton_ = chosen_ = world_.input().fire;
    return !heldKey_ && !heldButton_;
}

void Panel::lookAtInput(bool repeats) {
    heldButton_ = chosen_ = world_.input().fire;
    for (int key : {UP, DOWN})
        if (world_.typed(key)) {
            move_ = key == UP ? -1 : 1;
            if (!repeats) heldKey_ = key;
        }
    if (world_.typed(ENTER)) {
        chosen_ = true;
        heldKey_ = ENTER;
    }
}

void Panel::pickRow(int& row, int rows, bool around) {
    row += move_;
    move_ = 0;
    if (row < 0) row = around ? rows - 1 : 0;
    if (row >= rows) row = around ? 0 : rows - 1;
}

void Panel::hover(int& row, int rows, int top, int high) {
    const Input& in = world_.input();
    if (in.moved && in.y >= top && in.y < top + rows * high) row = (in.y - top) / high;
}

void Panel::menu(Canvas& c) {
    if (!open_) return;
    if (slots_ != NoSlots) return slotsMenu(c);
    c.draw(sprites.at(MENU), 6, 2);
    Host& host = world_.host;
    if (page_ == Music) volumeMenu(c, MUSIC, music_, host.musicVolume);
    else if (page_ == Effects) volumeMenu(c, EFFECTS, effects_, host.soundVolume);
    else listMenu(c);
    if (!letGo()) return;
    lookAtInput(page_ == Music || page_ == Effects);
    if (chosen_) choose();
}

void Panel::listMenu(Canvas& c) {
    struct List {
        uint32_t title, rows;
        int count, top;
        int& row;
    };
    const List list = page_ == Main        ? List{OPTIONS, MAIN_ROWS, ROWS, 62, row_}
                      : page_ == Subtitles ? List{SUBTITLES, SUBTITLE_ROWS, 2, 92, subtitlesRow_}
                                           : List{LEAVE, LEAVE_ROWS, 2, 92, leaveRow_};
    pickRow(list.row, list.count, page_ == Main);
    hover(list.row, list.count, list.top, LINE);
    if (page_ == Main && world_.typed(LETTER_Q)) list.row = LeaveRow;
    title(c, list.title, list.top - 20);
    for (int i = 0; i < list.count; i++)
        line(c, (uint32_t)world_.program.at(list.rows, i), list.top + i * LINE, i == list.row);
}

void Panel::volumeMenu(Canvas& c, uint32_t words, int& volume, int& per100) {
    const Input& in = world_.input();
    if (move_) volume -= move_ * 4;
    else if (in.moved) volume = (in.x - 40) * FULL / 240;
    move_ = 0;
    volume = std::clamp(volume, 0, FULL);
    if (const int now = volume * 100 / FULL; now != per100) {
        per100 = now;
        world_.host.applyVolumes();
    }
    title(c, words, 82);
    writer_.write(c, std::to_string(per100), 160, 102, Put::Centre, bright_);
}

void Panel::keep(bool subtitles) {
    if (world_.keepSettings) world_.keepSettings(subtitles);
    page_ = Main;
}

void Panel::choose() {
    switch (page_) {
        case Main:
            if (row_ == SaveRow) openSlots(Save);
            if (row_ == LoadRow) openSlots(Load);
            if (row_ == SubtitlesRow) page_ = Subtitles;
            if (row_ == MusicRow) page_ = Music;
            if (row_ == EffectsRow) page_ = Effects;
            if (row_ == LeaveRow) page_ = Leave;
            if (row_ == ReturnRow) {
                world_.holdSounds(false);
                leaveMenu();
            }
            break;
        case Subtitles:
            keep(subtitlesRow_ == 0);
            break;
        case Music:
        case Effects:
            keep(world_.stage.settings.subtitles);
            break;
        case Leave:
            page_ = Main;
            if (leaveRow_ == 0) {
                world_.left = true;
                world_.player.result = 2;
                open_ = false;
            }
            break;
    }
}

// ---- saved games ----

std::string Panel::fileName(int number) {
    std::string name = "GAME00.SCT";
    name[5] = (char)('0' + number);
    return name;
}

std::string Panel::path(int number) const { return world_.saveFolder + "/" + fileName(number); }

// The words after IDENTIFIER, in quotes. A backslash takes the next character as it is.
std::string Panel::nameIn(const Bytes& text) {
    auto blank = [](uint8_t c) { return c == ' ' || (c >= 9 && c <= 13); };
    std::string word;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '*' || text[i] == ';') {
            while (i < text.size() && text[i] != '\n') i++;
        } else if (!blank(text[i])) {
            word += (char)text[i];
        } else if (word == "IDENTIFIER") {
            while (i < text.size() && text[i] != '"') i++;
            std::string name;
            for (i++; i < text.size() && text[i] != '"'; i++) {
                if (text[i] == '\\' && i + 1 < text.size()) i++;
                name += (char)text[i];
            }
            return name;
        } else {
            word.clear();
        }
    }
    return {};
}

void Panel::openSlots(Slots what) {
    slots_ = what;
    step_ = Choosing;
    heldKey_ = ENTER;
    heldButton_ = true;
    for (int i = 0; i < SAVED_GAMES; i++) {
        const std::string file = path(i);
        std::error_code none;
        Slot& s = saved_[(size_t)i];
        s.used = !world_.saveFolder.empty() && std::filesystem::is_regular_file(file, none);
        s.name = s.used ? nameIn(readFile(file)).substr(0, LONGEST) : "";
    }
}

void Panel::closeSlots() {
    slots_ = NoSlots;
    step_ = Choosing;
    heldButton_ = true;
}

void Panel::drawSlots(Canvas& c) {
    c.draw(sprites.at(MENU), 6, 2);
    if (step_ == Asking) {
        title(c, slots_ == Save ? OVERWRITE : LOAD, 62);
        writer_.write(c, saved_[(size_t)slot_].name, 160, 81, Put::Centre, bright_);
        line(c, YES, 102, askRow_ == 0);
        line(c, NO, 117, askRow_ != 0);
        return;
    }
    title(c, SAVED, 29);
    for (int i = 0; i < SAVED_GAMES; i++) {
        const Slot& s = saved_[(size_t)i];
        const int y = SLOT_TOP + i * LINE;
        if (i == slot_ && step_ == Typing) {
            writer_.write(c, typed_ + (cursor_ & 8 ? "_" : " "), 160, y, Put::Centre, bright_);
            cursor_--;
        } else if (s.name.empty()) {
            line(c, s.used ? UNDEFINED : EMPTY, y, i == slot_);
        } else {
            writer_.write(c, s.name, 160, y, Put::Centre, i == slot_ ? bright_ : dark_);
        }
    }
}

void Panel::slotsMenu(Canvas& c) {
    drawSlots(c);
    if (!letGo()) return;
    if (world_.typedOnce(ESCAPE)) {
        if (step_ == Typing) {
            step_ = Choosing;
        } else {
            closeSlots();
            heldKey_ = ESCAPE;
        }
    }
    lookAtInput(false);
    if (step_ == Choosing) {
        pickRow(slot_, SAVED_GAMES, true);
        hover(slot_, SAVED_GAMES, SLOT_TOP, LINE);
    } else if (step_ == Asking) {
        pickRow(askRow_, 2, false);
        hover(askRow_, 2, 102, LINE);
    }
    move_ = 0;
    if (step_ == Typing) return type();
    if (!chosen_) return;
    heldButton_ = true;
    chooseSlot();
}

void Panel::chooseSlot() {
    const std::string& name = saved_[(size_t)slot_].name;
    if (step_ == Choosing) {
        if (name.empty() && slots_ != Save) return;
        step_ = name.empty() ? Typing : Asking;
        typed_ = name;
    } else if (askRow_ != 0) {
        step_ = Choosing;
    } else if (slots_ == Save) {
        step_ = Typing;
    } else {
        world_.loadThis = path(slot_);
        world_.player.result = 2;
        slots_ = NoSlots;
        open_ = false;
    }
}

void Panel::type() {
    if (world_.typed(ENTER)) {
        std::error_code none;
        std::filesystem::create_directories(world_.saveFolder, none);
        Level& level = world_.level;
        level.identifier = typed_;
        std::ofstream(path(slot_), std::ios::binary) << level.write();
        closeSlots();
    }
    if (world_.typed(RUB_OUT) && !typed_.empty()) typed_.pop_back();
    heldKey_ = world_.lastTyped();
    if (!heldKey_) return;
    if (typed_.size() < LONGEST && heldKey_ < TYPING_KEYS && TYPES[heldKey_]) typed_ += TYPES[heldKey_];
    world_.forgetKeys();
}

}  // namespace foot
