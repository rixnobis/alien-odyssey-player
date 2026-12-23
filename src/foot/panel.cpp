#include "panel.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

#include "audiokey.h"

namespace foot {

namespace {

// Sprites
constexpr int FRAME = 0x23e, BADGE = 0x23f, KEY = 0x240, HANDS = 0x241, DIGITS = 0x24b, PER_CENT = 0x255, COLON = 0x256,
              HEART = 0x257, MENU = 0x25b, AUDIO_KEY_ART = 0x25c;

// Lists of a word in the six languages
constexpr uint32_t OPTIONS = 0xc64c2, LEAVE = 0xc650a, SUBTITLES = 0xc653a, MUSIC = 0xc659a, EFFECTS = 0xc65ca,
                   SAVED = 0xc6432, EMPTY = 0xc644a, UNDEFINED = 0xc6462, OVERWRITE = 0xc647a, YES = 0xc6492,
                   NO = 0xc64aa, LOAD = 0xc6612;
constexpr uint32_t MAIN_ROWS = 0xc662a, SUBTITLE_ROWS = 0xc664e, LEAVE_ROWS = 0xc6646;  // lists of such lists
constexpr int ROWS = 7;
enum Row { SaveRow, LoadRow, SubtitlesRow, MusicRow, EffectsRow, LeaveRow, ReturnRow };

constexpr int ESCAPE = 1, UP = 72, DOWN = 80, ENTER = 28, RUB_OUT = 14, LETTER_Q = 16;
constexpr int FULL = 127, LONGEST = 19;
constexpr int LINE = 15;
constexpr uint32_t SLOT_PLACES = 0xc6362 + 0x15, SLOT_SIZE = 25;  // where the slots are, among what the program keeps of them
constexpr size_t LONGEST_READ = 24;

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
    sprites.load(d, "GRAPHICS/AUDIOKEY/AUDIOKEY.BIN", AUDIO_KEY_ART);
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
    opened_ = false;
}

void Panel::line(Canvas& c, uint32_t words, int y, bool bright) {
    const Program& p = world_.program;
    writer_.write(c, p.text((uint32_t)p.at(words, world_.stage.settings.language)), 160, y, Put::Centre,
                  bright ? bright_ : dark_);
}

// The pointer has moved a row up or down when it has gone far enough from the middle; then it is put back there.
void Panel::pickRow(int& row, int last, bool around) {
    int& y = world_.pointerY;
    if (y < 92) row = row > 0 ? row - 1 : around ? last : 0;
    if (y > 108) row = row < last ? row + 1 : around ? 0 : last;
    if (y < 92 || y > 108) y = 100;
}

// While the key or the button that did the last thing is down, nothing else happens.
bool Panel::waits() {
    if (!heldKey_ && !heldButton_) return false;
    if (!world_.typed(heldKey_)) {
        world_.forgetKeys();
        chosen_ = false;
        heldKey_ = 0;
    }
    if (heldButton_) heldButton_ = chosen_ = world_.readPointer();
    return heldKey_ || heldButton_;
}

// Whether something was chosen. `repeats`: the arrows act for as long as they are down.
bool Panel::lookAtInput(bool repeats) {
    if (waits()) return false;
    heldButton_ = chosen_ = world_.readPointer();
    if (world_.typedOnce(ESCAPE)) {  // the way back, which the original has only for the saved games
        if (page_ != Main) {
            page_ = Main;
            return false;
        }
        const int row = row_;
        row_ = ReturnRow;
        choose();
        row_ = row;
        return false;
    }
    if (world_.typed(UP)) {
        world_.pointerY = 90;
        if (!repeats) heldKey_ = UP;
    }
    if (world_.typed(DOWN)) {
        world_.pointerY = 110;
        if (!repeats) heldKey_ = DOWN;
    }
    if (world_.typed(ENTER)) {
        chosen_ = true;
        heldKey_ = ENTER;
    }
    return chosen_;
}

void Panel::menu(Canvas& c) {
    if (!open_) return;
    if (!opened_) {
        opened_ = true;
        const uint8_t* colours = world_.models.palette();
        bright_ = nearestOf128(colours, 0xe0, 0xe0, 0xe0);
        dark_ = nearestOf128(colours, 0x80, 0x80, 0x80);
        world_.readPointer();
        world_.pointerY = 100;
        page_ = Main;
        leaveRow_ = 1;
        auto from100 = [](int v) { return (v * FULL + 99) / 100; };
        music_ = from100(world_.host.musicVolume);
        effects_ = from100(world_.host.soundVolume);
        world_.holdSounds(true);
    }
    if (slots_ != NoSlots) return slotsMenu(c);
    c.draw(sprites.at(MENU), 6, 2);
    Host& host = world_.host;
    switch (page_) {
        case Main:
            mainMenu(c);
            break;
        case Subtitles:
            listMenu(c, SUBTITLES, SUBTITLE_ROWS, 72, subtitlesRow_);
            break;
        case Music:
            volumeMenu(c, MUSIC, music_, host.musicVolume);
            break;
        case Effects:
            volumeMenu(c, EFFECTS, effects_, host.soundVolume);
            break;
        case Leave:
            listMenu(c, LEAVE, LEAVE_ROWS, 72, leaveRow_);
            break;
    }
}

void Panel::mainMenu(Canvas& c) {
    pickRow(row_, ROWS - 1, true);
    if (world_.typed(LETTER_Q)) row_ = LeaveRow;
    line(c, OPTIONS, 42, true);
    for (int i = 0; i < ROWS; i++) line(c, (uint32_t)world_.program.at(MAIN_ROWS, i), 62 + i * LINE, i == row_);
    if (lookAtInput(false)) choose();
}

void Panel::listMenu(Canvas& c, uint32_t title, uint32_t rows, int top, int& row) {
    pickRow(row, 1, false);
    line(c, title, top, true);
    for (int i = 0; i < 2; i++) line(c, (uint32_t)world_.program.at(rows, i), top + 20 + i * LINE, i == row);
    if (lookAtInput(false)) choose();
}

// Up is louder.
void Panel::volumeMenu(Canvas& c, uint32_t title, int& volume, int& percent) {
    int& y = world_.pointerY;
    if (y < 92) volume = std::min(volume + 4, FULL);
    if (y > 108) volume = std::max(volume - 4, 0);
    if (y < 92 || y > 108) {
        y = 100;
        percent = volume * 100 / FULL;
        world_.host.applyVolumes();
    }
    line(c, title, 82, true);
    writer_.write(c, std::to_string(volume * 100 / FULL), 160, 102, Put::Centre, bright_);
    if (lookAtInput(true)) choose();
}

void Panel::choose() {
    Settings& settings = const_cast<Settings&>(world_.stage.settings);
    auto keep = [&] {
        if (world_.keepSettings) world_.keepSettings(settings.subtitles);
        page_ = Main;
    };
    switch (page_) {
        case Main:
            if (row_ == SaveRow) slots_ = Save;
            if (row_ == LoadRow) slots_ = Load;
            if (row_ == SubtitlesRow) page_ = Subtitles;
            if (row_ == MusicRow) page_ = Music;
            if (row_ == EffectsRow) page_ = Effects;
            if (row_ == LeaveRow) page_ = Leave;
            if (row_ == ReturnRow) {
                world_.holdSounds(false);
                open_ = false;
                world_.paused = false;
            }
            break;
        case Subtitles:
            settings.subtitles = subtitlesRow_ == 0;
            keep();
            break;
        case Music:
        case Effects:
            keep();
            break;
        case Leave:
            page_ = Main;
            if (leaveRow_ == 0) {
                world_.player.result = 2;
                world_.left = true;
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

// Written as GAME00.SCT; the original writes game00.sct, which a copy from DOS may have kept.
std::string Panel::path(int number) const {
    const std::string name = world_.saveFolder + "/" + fileName(number);
    std::string lower = fileName(number);
    for (char& c : lower) c = (char)std::tolower((unsigned char)c);
    std::error_code none;
    return std::filesystem::exists(name, none) || !std::filesystem::exists(world_.saveFolder + "/" + lower, none)
               ? name
               : world_.saveFolder + "/" + lower;
}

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
            for (i++; i < text.size() && text[i] != '"' && name.size() < LONGEST_READ; i++) {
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

// A slot keeps the name it had when its file has none.
void Panel::readSlots() {
    for (int i = 0; i < SAVED_GAMES; i++) {
        Slot& s = saved_[(size_t)i];
        std::error_code none;
        s.used = !world_.saveFolder.empty() && std::filesystem::is_regular_file(path(i), none);
        if (!s.used) s.name.clear();
        else if (const std::string name = nameIn(readFile(path(i))); !name.empty() || s.name.empty()) s.name = name;
    }
}

void Panel::slotsMenu(Canvas& c) {
    if (!slotsOpened_) {
        slotsOpened_ = true;
        readSlots();
        step_ = Choosing;
        heldKey_ = ENTER;
        heldButton_ = true;
    }
    drawSlots(c);
    if (!waits()) slotInput();
    world_.host.typing = slots_ != NoSlots && step_ == Typing;
}

void Panel::drawSlots(Canvas& c) {
    c.draw(sprites.at(MENU), 6, 2);
    const Program& p = world_.program;
    if (step_ == Asking) {
        line(c, slots_ == Save ? OVERWRITE : LOAD, 62, true);
        writer_.write(c, saved_[(size_t)slot_].name, 160, 81, Put::Centre, bright_);
        line(c, YES, 102, askRow_ == 0);
        line(c, NO, 117, askRow_ != 0);
        return;
    }
    line(c, SAVED, 29, true);
    for (int i = 0; i < SAVED_GAMES; i++) {
        const Slot& s = saved_[(size_t)i];
        const int y = p.shortAt(SLOT_PLACES + (uint32_t)i * SLOT_SIZE) + 3;
        if (i == slot_ && step_ == Typing) {
            writer_.write(c, typed_ + (cursor_ & 8 ? "_" : " "), 160, y, Put::Centre, bright_);
            cursor_ = (int16_t)(cursor_ - 1);
        } else if (s.name.empty()) {
            line(c, s.used ? UNDEFINED : EMPTY, y, i == slot_);
        } else {
            writer_.write(c, s.name, 160, y, Put::Centre, i == slot_ ? bright_ : dark_);
        }
    }
}

void Panel::slotInput() {
    if (world_.typed(ESCAPE)) {
        world_.forgetKeys();
        if (step_ == Typing) {
            step_ = Choosing;
        } else {
            slots_ = NoSlots;
            slotsOpened_ = false;
            heldKey_ = ESCAPE;
            heldButton_ = true;
        }
    }
    chosen_ = world_.readPointer();
    if (world_.typed(UP)) {
        world_.pointerY = 90;
        heldKey_ = UP;
    }
    if (world_.typed(DOWN)) {
        world_.pointerY = 110;
        heldKey_ = DOWN;
    }
    if (world_.typed(ENTER)) {
        chosen_ = true;
        heldKey_ = ENTER;
    }
    if (step_ == Choosing) pickRow(slot_, SAVED_GAMES - 1, true);
    else if (step_ == Asking) pickRow(askRow_, 1, false);
    else world_.pointerY = 100;
    if (step_ == Typing) return type();
    if (!chosen_) return;
    heldButton_ = true;
    chooseSlot();
}

void Panel::chooseSlot() {
    const std::string& name = saved_[(size_t)slot_].name;
    if (step_ == Choosing) {
        if (name.empty() && slots_ == Save) {
            step_ = Typing;
            typed_.clear();
        } else if (!name.empty()) {
            step_ = Asking;
            typed_ = name;
        }
    } else if (askRow_ != 0) {
        step_ = Choosing;
    } else if (slots_ == Save) {
        step_ = Typing;
    } else {
        world_.loadThis = path(slot_);
        world_.forgetSubtitle();
        world_.player.result = 2;
        slots_ = NoSlots;
        slotsOpened_ = false;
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
        slots_ = NoSlots;
        slotsOpened_ = false;
        step_ = Choosing;
        heldKey_ = ENTER;
        heldButton_ = true;
    }
    if (world_.typed(RUB_OUT) && !typed_.empty()) {
        typed_.pop_back();
        heldKey_ = RUB_OUT;
    }
    heldKey_ = world_.lastTyped();
    if (heldKey_ && typed_.size() < LONGEST && heldKey_ < TYPING_KEYS && TYPES[heldKey_]) typed_ += TYPES[heldKey_];
    world_.forgetKeys();
}

}  // namespace foot
