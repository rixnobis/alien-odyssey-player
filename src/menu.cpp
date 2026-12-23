#include "menu.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace {

constexpr uint32_t EASY_WORDS = 0x8aa3c, HARD_WORDS = 0x8aa54, FX_VOLUME = 0x8a17c + 12 + 12, MUSIC_VOLUME = FX_VOLUME + 12;
constexpr uint32_t EMPTY_WORDS = 0x8b744, UNDEFINED_WORDS = 0x8b75c;
constexpr uint32_t CREDITS = 0x8a5a4, CREDITS_TIMES = 0x89d34;
constexpr uint32_t LETTERS = 0x8a350, SECRET_WORD = 0x8a348;
constexpr size_t FIRST_LETTER = 0x10, LAST_LETTER = 0x32;  // Q to M on the keyboard
constexpr double RETRACE = 1000.0 / 70, STEP = RETRACE * 2;  // one and two pictures of the original's screen
constexpr int LOUDEST = 127;                                 // a volume is shown as percent of it

}  // namespace

Menu::Menu(Host& host, Settings& settings, std::function<void()> save)
    : Stage(host, settings), edit_(settings), save_(std::move(save)) {
    needProgram(PROGRAM);
    needFont(font, "GLOBAL/FONT.BIN", 13);
    needShade("INTRO/DATA/OPTTRANS.BIN");
    loadBackground("INTRO/DATA/A.LBM");
    pages_ = {{{0x89d60, {0, 1, 2, 3, 4}},
               {0x89da8, {0, 1}},
               {0x89dcc, {0, 2, 3, 4}},
               {0x89e14, {0, 1, 2}},
               {0x89e44, {0, 1, 2, 3, 4, 5, 6}},
               {0x8a0b4, {0, 1, 2}},
               {0x8a17c, {1, 2, 3}},
               {0x8a104, {0, 1, 2, 3, 4, 5, 6, 7, 8}},
               {0x8a06c, {0, 1, 2, 3, 4}}}};
}

void Menu::loadBackground(const std::string& name) {
    readLbm(needFile(name), back_, colours_);
    screen_ = back_;
}

std::string Menu::words(uint32_t table) const { return program.text((uint32_t)program.at(table, settings.language)); }

// Written as GAME00.SCT; the original writes game00.sct, which a copy from DOS may have kept.
std::string Menu::savedGame(int slot) const {
    std::string name = "GAME00.SCT", lower = "game00.sct";
    name[5] = lower[5] = (char)('0' + slot);
    std::error_code none;
    const bool upper = std::filesystem::exists(saveFolder + "/" + name, none);
    return saveFolder + "/" + (upper || !std::filesystem::exists(saveFolder + "/" + lower, none) ? name : lower);
}

// For each saved game the name the player gave it, the words after IDENTIFIER in quotes.
void Menu::listSavedGames() {
    for (int i = 0; i < SAVED_GAMES; i++) {
        std::ifstream in(savedGame(i), std::ios::binary);
        if (saveFolder.empty() || !in) {
            slots_[(size_t)i] = words(EMPTY_WORDS);
            continue;
        }
        std::string word, name;
        for (char c; in.get(c);) {
            if (c == '*' || c == ';') {
                while (in.get(c) && c != '\n') {}
            } else if (!std::isspace((unsigned char)c)) {
                word += c;
            } else if (word == "IDENTIFIER") {
                while (in.get(c) && c != '"') {}
                while (in.get(c) && c != '"' && name.size() < 20) {
                    if (c == '\\') in.get(c);
                    name += c;
                }
                break;
            } else {
                word.clear();
            }
        }
        // A file without a name keeps what the row said before.
        if (!name.empty() || slots_[(size_t)i].empty()) slots_[(size_t)i] = name.empty() ? words(UNDEFINED_WORDS) : name;
    }
}

std::string Menu::rowText(int row) const {
    if (page_ == Load && row < SAVED_GAMES) return slots_[(size_t)row];
    return words((uint32_t)program.at(pages_[(size_t)page_].at + 12 + (uint32_t)row * 12));
}

int Menu::top(const Page& p) const { return program.shortAt(p.at, 3) + 20; }

void Menu::showScreen() { host.scr.px = {}, std::ranges::copy(screen_.px, host.scr.px.begin()); }

void Menu::draw(int leaving, int level) {
    const Page& p = pages_[(size_t)page_];
    screen_.px = back_.px;
    int y = top(p);
    drawText(screen_, font, words((uint32_t)program.at(p.at + 8)), 160, y - 20, Align::Centre, 255, shade, Shade::SOLID);
    for (int i = 0; i < (int)p.rows.size(); i++, y += 12)
        drawText(screen_, font, rowText(p.rows[(size_t)i]), 160, y,
                 Align::Centre, 255, shade, i == p.selected ? Shade::SOLID : i == leaving ? level : 2);
    showScreen();
}

void Menu::select(int row) {
    int& now = pages_[(size_t)page_].selected;
    if (row == now) return;
    const int before = std::exchange(now, row);
    for (int level : {4, 3}) {
        draw(before, level);
        host.show(STEP);
    }
    draw();
}

void Menu::open(int page, int row) {
    page_ = page;
    if (row >= 0) pages_[(size_t)page].selected = row;
    draw();
}

void Menu::readLetters(const std::bitset<128>& keys) {
    const std::string word = program.text((uint32_t)program.at(SECRET_WORD));
    for (size_t key = FIRST_LETTER; key <= LAST_LETTER; key++) {
        const char letter = (char)program.byteAt(LETTERS + (uint32_t)(key - FIRST_LETTER));
        if (keys[key] && !down_[key] && letter > 0) typed_ += letter;
    }
    down_ = keys;
    if (typed_.size() > word.size()) typed_.erase(0, typed_.size() - word.size());
    unlocked_ |= typed_ == word;
}

void Menu::say(uint32_t table) {
    screen_.px = back_.px;
    drawText(screen_, font, words(table), 160, 90, Align::Centre, 255, shade, Shade::SOLID);
    showScreen();
    host.show(1000);
}

void Menu::adjust(uint32_t title, int& value) {
    const int before = value;
    int loud = (value * LOUDEST + 99) / 100;
    bool held = true;
    for (;;) {
        screen_.px = back_.px;
        drawText(screen_, font, words((uint32_t)program.at(title)), 160, 85, Align::Centre, 255, shade, Shade::SOLID);
        drawText(screen_, font, std::to_string(value), 160, 100, Align::Centre, 255, shade, Shade::SOLID);
        showScreen();
        host.show(RETRACE);
        Input in = host.input();
        loud = std::clamp(loud - in.along, 0, LOUDEST);
        if (in.moved) loud = std::clamp((in.x - 40) * LOUDEST / 240, 0, LOUDEST);
        value = loud * 100 / LOUDEST;
        if (in.escape) value = before;
        host.soundVolume = edit_.sound;
        host.musicVolume = edit_.music;
        host.applyVolumes();
        if (in.escape || in.enter || (in.fire && !held)) return;
        held = in.fire;
    }
}

bool Menu::choose(Choice& result) {
    const Page& p = pages_[(size_t)page_];
    const int row = p.rows[(size_t)p.selected];
    switch (page_) {
        case Main:
            if (row == 0) open(Configuration);
            if (row == 1) open(Difficulty, edit_.hard);
            if (row == 3) {
                listSavedGames();
                open(Load);
            }
            if (row == 4) open(Leave, 1);
            if (row == 2 && unlocked_) {
                open(Levels);
                break;
            }
            result = Choice::NewGame;
            return row == 2;
        case Leave:
            result = Choice::Exit;
            if (row == 0) return true;
            open(Main);
            break;
        case Configuration:
            if (row == 0) open(Languages);
            if (row == 2) open(Sounds);
            if (row == 3) open(Subtitle);
            if (row == 4) open(Main);
            break;
        case Subtitle:
            if (row < 2) {
                edit_.subtitles = row == 0;
                save_();
            }
            open(row < 2 ? Configuration : Main);
            break;
        case Languages:
            if (row < LANGUAGES) {
                edit_.language = row;
                save_();
            }
            open(Configuration);
            break;
        case Levels:
            result = Choice::Level;
            level = row;
            if (row <= ARMOURY) return true;
            open(Main);
            break;
        case Difficulty:
            if (row < 2) {
                edit_.hard = row == 1;
                save_();
                say(row ? HARD_WORDS : EASY_WORDS);
            }
            open(Main);
            break;
        case Load:
            // A row is chosen by what it says, so a game called like an empty row cannot be loaded.
            if (row < SAVED_GAMES && slots_[(size_t)row] != words(EMPTY_WORDS)) {
                result = Choice::Load;
                loadPath = savedGame(row);
                return true;
            }
            if (row == SAVED_GAMES) open(Main);
            break;
        case Sounds:
            if (row < 3) {
                adjust(row == 1 ? FX_VOLUME : MUSIC_VOLUME, row == 1 ? edit_.sound : edit_.music);
                save_();
                draw();
            } else {
                open(Configuration);
            }
            break;
    }
    return false;
}

Menu::Choice Menu::run() {
    page_ = Main;
    fadeTo(black());
    draw();
    fadeTo(colours_);
    host.input();
    double touched = host.now();
    bool held = true, moving = false;
    Choice result = Choice::Idle;
    for (;;) {
        host.show(STEP);
        Input in = host.input();
        readLetters(in.keys);
        const int rows = (int)pages_[(size_t)page_].rows.size(), now = pages_[(size_t)page_].selected;
        if (in.moved || in.along || in.fire || in.enter || in.escape) touched = host.now();
        if (in.along && !moving) select((now + in.along + rows) % rows);
        moving = in.along != 0;
        const int under = in.y - top(pages_[(size_t)page_]);
        if (in.moved && under >= 0 && under < rows * 12) select(under / 12);
        if (in.escape) {
            open(entered_);
        } else if (in.enter || (in.fire && !held)) {
            if (in.enter) entered_ = page_;
            if (choose(result)) break;
            host.input();
            held = true;
            continue;
        }
        held = in.fire;
        if (host.now() - touched > 120000) break;
    }
    fadeTo(black());
    clearScreen();
    return result;
}

// ---- the credits ----

Credits::Credits(Host& host, const Settings& settings) : Stage(host, settings) {
    needProgram(Menu::PROGRAM);
    needFont(font, "INTRO/DATA/TITLFONT.BIN", 8);
}

// Three pages, each of which slides in and out again within five pictures.
void Credits::drawPage(Canvas& c, int page, int picture) {
    const int first = program.at(CREDITS_TIMES, page * 2), last = program.at(CREDITS_TIMES, page * 2 + 1);
    if (picture < first || picture > last) return;
    const int in = picture - first, left = last - picture;
    const int k = in < 5 ? in : left < 5 ? 10 - left : 5;
    const int x0 = page == 0 ? 320 - 64 * k : page == 1 ? -320 + 64 * k : 0, y0 = page == 0 ? 10 : page == 1 ? 7 : 152 - 30 * k;
    constexpr int TAB = 16;
    const std::string text = program.text((uint32_t)program.at(CREDITS, settings.language * 4 + page));
    int x = x0, y = y0;
    for (size_t i = 0; i < text.size(); i++) {
        const char ch = text[i];
        if (ch == '\n') {
            x = x0;
            y += i + 1 < text.size() && text[i + 1] == '\n' ? font.line - 3 : font.line;
        } else if (ch == '\t') {
            x = (x + TAB) & -TAB;
        } else if (const Sprite* g = font.glyph(ch)) {
            c.draw(*g, x, y);
            // One that is cut by the left edge only counts as wide as it is seen: the original's lines close up there.
            x += (x < 0 && x + g->w > 0 ? x + g->w : g->w) + 1;
        } else if (ch == ' ') {
            x += font.space;
        }
    }
}

void Credits::run() {
    int page = -1;
    fadeTo(black());
    clearScreen();
    host.show(500);
    playFilms("INTRO/DATA/FULLCRED.SCR", {.swapHalves = true,
                                          .ask = false,
                                          .over = [&](Canvas& c, const Film& f) {
                                              page += f.newPalette;
                                              if (page >= 0 && page < 3) drawPage(c, page, f.frame + 1);
                                          }});
    fadeTo(black());
    clearScreen();
}
