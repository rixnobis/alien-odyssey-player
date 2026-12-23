// Alien Odyssey player. Without an action it opens a window with a launcher; see usage() for the rest.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>

#include "forest.h"
#include "imgui.h"
#include "menu.h"
#include "mine.h"
#include "onfoot.h"
#include "robot.h"
#include "story.h"

#ifdef _WIN32
#include <io.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {

void usage(const char* self) {
    std::fprintf(stderr,
                 "usage: %s [--gamedata <folder or disc image>]... [action] [options]\n"
                 "actions\n"
                 "  (none)               open the launcher\n"
                 "  --play               the game from its first video, as far as it goes\n"
                 "  --credits            the credits\n"
                 "  --forest             the chase through the forest, with its opening and closing videos\n"
                 "  --mine               the ride through the mine, the same way\n"
                 "  --video <file>       one video, such as FOREST/VIDEO/FA01.BRP\n"
                 "  --foot <script>      a part on foot: commbunk, armoury, or a file\n"
                 "  --selftest           check what can be checked without the game\n"
                 "  --files              print what was found\n"
                 "options\n"
                 "  --expert             the harder of the two settings\n"
                 "  --language <0-5>     English, Dutch, German, French, Spanish, Italian\n"
                 "  --soundfont <file>   music on a SoundFont (.sf2) instead of the Sound Blaster\n"
                 "  --no-intro           start with the ride itself\n"
                 "  --seed <number>      of the game's random numbers\n"
                 "  --auto               no window: the player plays by itself\n"
                 "  --frames <number>    with --auto, stop after so many pictures\n"
                 "  --lose               with --auto, never fire\n"
                 "  --traitor            with --auto, shoot the ally\n"
                 "  --wild               with --auto, move, fire and hide at random\n"
                 "  --unhurt             with --auto, nobody of ours can die\n"
                 "  --watch              with --auto, see every video to its end\n"
                 "  --keys <file>        with --auto, the keys to press on foot, a line for each picture\n"
                 "  --saves <folder>     where the parts on foot keep saved games\n"
                 "  --log <file>         with --auto, write down what it does\n"
                 "  --savekeys <file>    with --auto, write down what it presses, for --keys\n"
                 "  --record <folder>    with --auto, save the pictures and the sound\n"
                 "  --every <number>     with --record, save only one picture in so many\n",
                 self);
}

// Runs on the build machines, which have no game files.
bool selfTest() {
    int bad = 0;
    auto check = [&](const char* what, bool ok) {
        std::printf("%-40s %s\n", what, ok ? "ok" : "FAILED");
        bad += !ok;
    };
    auto bytes = [](const char* s) { return Bytes(s, s + std::strlen(s)); };
    Script s;
    check("script", s.load(bytes("* a comment\nlimit ally 35\nlabel here\nrandom 2 19 33\ngoto here\nend\n")).empty() &&
                        s.commands.size() == 5 && s.commands[0].op == Script::Limit && s.commands[0].at(0) == 2 &&
                        s.commands[1].arg == std::vector<int>{19, 33} && s.commands[2].at(0) == 1);
    check("script with a mistake", !s.load(bytes("limit nobody 35\n")).empty());

    Canvas c;
    c.resize(8, 8);
    Sprite p{2, 2, {1, 0, 2, 3}};
    c.draw(p, 0, 0);
    c.draw(p, 7, 7);
    check("sprites", c.at(0, 0) == 1 && c.at(1, 0) == 0 && c.at(1, 1) == 3 && c.at(7, 7) == 1);

    const uint8_t mask[] = {1, 0, 0, 0, 2, 0, 0, 0, 10, 0, 20, 0, 8, 0, 1, 0, 0, 0, 0, 0, 0x81};
    Mask m;
    m.read(mask, sizeof mask);
    check("targets", m.at(10, 20) == 2 && m.at(11, 20) == -1 && m.at(17, 20) == 2 && m.at(18, 20) == -1);

    Palette from{}, to{};
    to.fill(63);
    Fader f;
    f.start(from, to);
    int steps = 0;
    while (f.step(from)) steps++;
    check("fades", steps == 8 && from == to);
    return bad == 0;
}

struct Saved : Settings {
    std::vector<std::string> folders;
    std::string soundFont, lastFont;  // the one in use, and the one to offer
    bool squarePixels = false;

    void load(const std::string& path) {
        std::ifstream in(path);
        for (std::string key, value; in >> key && std::getline(in >> std::ws, value);) {
            int n = std::atoi(value.c_str());
            if (key == "folder") folders.push_back(value);
            if (key == "soundfont") soundFont = lastFont = value;
            if (key == "soundfont-offer") lastFont = value;
            if (key == "sound") sound = std::clamp(n, 0, 100);
            if (key == "music") music = std::clamp(n, 0, 100);
            if (key == "square-pixels") squarePixels = n != 0;
            if (key == "language") language = std::clamp(n, 0, LANGUAGES - 1);
            if (key == "expert") hard = n != 0;
            if (key == "subtitles") subtitles = n != 0;
        }
    }

    void save(const std::string& path) const {
        std::ofstream out(path);
        for (const std::string& f : folders) out << "folder " << f << "\n";
        if (!lastFont.empty()) out << "soundfont-offer " << lastFont << "\n";
        if (!soundFont.empty()) out << "soundfont " << soundFont << "\n";
        out << "sound " << sound << "\nmusic " << music << "\nsquare-pixels " << squarePixels << "\nlanguage "
            << language << "\nexpert " << hard << "\nsubtitles " << subtitles << "\n";
    }
};

class Player {
  public:
    Player() : host(data, audio) {}

    GameData data;
    Audio audio;
    Host host;
    Saved settings;
    Ride* ride = nullptr;  // the one being played
    foot::World* onFoot = nullptr;  // the same for the parts on foot
    bool unhurt = false;

    void save() {
        settings.sound = host.soundVolume;
        settings.music = host.musicVolume;
        settings.squarePixels = host.squarePixels;
        if (!settingsPath_.empty()) settings.save(settingsPath_);
    }

    void apply() {
        host.soundVolume = settings.sound;
        host.musicVolume = settings.music;
        host.squarePixels = settings.squarePixels;
        host.applyVolumes();
        useFont(settings.soundFont);
    }

    // An empty path is the Sound Blaster. False when the file is not a SoundFont; then it is the Sound Blaster, too.
    bool useFont(const std::string& path) {
        std::unique_ptr<MusicSynth> synth = path.empty() ? nullptr : makeFontSynth(path);
        const bool font = synth != nullptr;
        if (!font) synth = makeFmSynth(data);
        settings.soundFont = font ? path : "";
        auto held = audio.lock();
        audio.music().setSynth(std::move(synth), !font);
        return font || path.empty();
    }

    bool window() {
        if (!host.openWindow()) return false;
        if (!audio.openDevice()) SDL_Log("no sound: %s", SDL_GetError());
        if (char* dir = SDL_GetPrefPath("rixnobis", "alien-odyssey-player")) {
            settingsPath_ = std::string(dir) + "settings.txt";
            SDL_free(dir);
            settings.load(settingsPath_);
            if (!data.any())
                for (const std::string& f : settings.folders) addFolder(f);
        }
        host.menus = [this] { menus(); };
        host.panels = [this] { panels(); };
        return true;
    }

    // Beside the settings. Tests may ask for another one; without a window and without that there is none.
    std::string savesHere;
    std::string saveFolder() const {
        if (!savesHere.empty()) return savesHere;
        const size_t name = settingsPath_.find_last_of("/\\");
        return name == std::string::npos ? "" : settingsPath_.substr(0, name + 1) + "savegame";
    }

    // Folders given in the launcher are remembered, those on the command line are not.
    void addFolder(const std::string& path, bool remember = false) {
        if (!data.addRoot(path)) {
            message_ = "No Alien Odyssey files in " + path;
            return;
        }
        message_.clear();
        if (remember && std::ranges::find(settings.folders, path) == settings.folders.end()) {
            settings.folders.push_back(path);
            save();
        }
    }

    bool ready() const { return data.exists(Forest::PROGRAM); }

    // One of the two shooting parts.
    template <class Part>
    Outcome shoot(bool intro, bool cannotLose = false) {
        Part part(host, settings);
        part.cannotLose = cannotLose;
        struct Shown {
            Ride*& p;
            Shown(Ride*& p, Ride* r) : p(p) { p = r; }
            ~Shown() { p = nullptr; }
        } shown(ride, &part);
        Outcome o = part.run(intro);
        static constexpr const char* NAMES[] = {"won", "lost", "left"};
        std::printf("%s: %s, %s, %d sequences to go\n", Part::PROGRAM, NAMES[(int)o], part.state().c_str(),
                    part.sequencesLeft);
        return o;
    }

    void playVideo(const std::string& name) {
        Stage s(host, settings);
        s.playFilm(name, {.ask = false});
    }

    OnFoot foot() {
        OnFoot part(host, settings);
        part.saveFolder = saveFolder();
        part.shown = &onFoot;
        part.unhurt = unhurt;
        part.keepSettings = [this](bool subtitles) {
            settings.subtitles = subtitles;
            save();
        };
        return part;
    }

    static Bytes read(const std::string& file) {
        std::ifstream in(file, std::ios::binary);
        if (!in) throw std::runtime_error("cannot read " + file);
        return Bytes(std::istreambuf_iterator<char>(in), {});
    }

    // A part on foot by its name, or a level or a saved game in a file.
    void walk(const std::string& what) {
        OnFoot part = foot();
        const bool named = what == "commbunk" || what == "armoury";
        const Bytes text = named ? part.needFile(OnFoot::levelScript(what == "armoury", settings.hard)) : read(what);
        static constexpr const char* NAMES[] = {"won", "lost", "left"};
        std::printf("%s\n", NAMES[(int)part.run(text)]);
    }

    void playGame() {
        for (bool show = true;;) {
            if (show && Opening(host, settings).run()) Credits(host, settings).run();
            Menu menu(host, settings, [this] { save(); });
            menu.saveFolder = saveFolder();
            const Menu::Choice c = menu.run();
            if (c == Menu::Choice::Exit) return;
            show = c == Menu::Choice::Idle;
            if (c == Menu::Choice::NewGame) playStory();
            if (c == Menu::Choice::Load) playStory(BUNKER, menu.loadPath);
            if (c == Menu::Choice::Level) playStory(std::array{FOREST, MINE, BUNKER, ARMOURY}[(size_t)menu.level]);
        }
    }

    enum Part { FOREST, VILLAGE_1, BUNKER, VILLAGE_2, MINE, ARMOURY, THE_END };

    // The story from its beginning, or from some part or a saved game on. A part that is not won ends it, and the menu
    // comes back.
    void playStory(Part from = FOREST, const std::string& saved = "") {
        for (int part = from; part != THE_END; part++) {
            Outcome o = Outcome::Won;
            if (part == FOREST) o = shoot<Forest>(true);
            else if (part == MINE) o = shoot<Mine>(true);
            else if (part == VILLAGE_1 || part == VILLAGE_2) o = Village(host, settings, part == VILLAGE_1 ? 1 : 2).run();
            else {
                OnFoot f = foot();
                const bool load = part == BUNKER && !saved.empty();
                o = f.run(load ? read(saved) : f.needFile(OnFoot::levelScript(part == ARMOURY, settings.hard)));
                part = f.armoury ? ARMOURY : BUNKER;
            }
            if (o != Outcome::Won) return;
        }
    }

    // The launcher: draws until something is picked, runs it, and comes back.
    void shell() {
        for (;;) {
            try {
                host.drawIdle();
                if (std::function<void()> job = std::move(job_)) {
                    job_ = nullptr;
                    message_.clear();
                    host.reset();
                    useFont(settings.soundFont);
                    host.scr = {};
                    job();
                    host.reset();
                }
            } catch (Leave) {
                host.reset();
                save();
            } catch (const std::runtime_error& e) {
                host.reset();
                message_ = e.what();
                std::fprintf(stderr, "%s\n", e.what());
            }
        }
    }

  private:
    std::string settingsPath_, message_;
    std::function<void()> job_;
    char folder_[1024] = "", video_[64] = "FOREST/VIDEO/FA01.BRP";
    std::mutex pickedLock_;
    std::string picked_, pickedFont_;

    static void SDLCALL onFont(void* self, const char* const* files, int) {
        auto* p = (Player*)self;
        std::lock_guard g(p->pickedLock_);
        if (files && files[0]) p->pickedFont_ = files[0];
    }

    static void SDLCALL onPicked(void* self, const char* const* files, int) {
        auto* p = (Player*)self;
        std::lock_guard g(p->pickedLock_);
        if (files && files[0]) p->picked_ = files[0];
    }

    void menus() {
        if (!ImGui::BeginMenu("Sound")) return;
        bool changed = ImGui::SliderInt("Sound", &host.soundVolume, 0, 100);
        changed |= ImGui::SliderInt("Music", &host.musicVolume, 0, 100);
        if (changed) {
            host.applyVolumes();
            save();
        }
        ImGui::SeparatorText("Music from the next tune on");
        auto name = [](const std::string& path) { return path.substr(path.find_last_of("/\\") + 1); };
        if (ImGui::MenuItem("Sound Blaster", nullptr, settings.soundFont.empty())) chooseFont("");
        if (!settings.lastFont.empty() &&
            ImGui::MenuItem(name(settings.lastFont).c_str(), nullptr, !settings.soundFont.empty()))
            chooseFont(settings.lastFont);
        if (ImGui::MenuItem("A SoundFont...")) {
            static constexpr SDL_DialogFileFilter kinds[] = {{"SoundFont", "sf2"}};
            SDL_ShowOpenFileDialog(onFont, this, nullptr, kinds, 1, nullptr, false);
        }
        ImGui::EndMenu();
    }

    void chooseFont(const std::string& path) {
        if (useFont(path)) {
            if (!path.empty()) settings.lastFont = path;
        } else {
            std::string text = "This is not a SoundFont the player can use:\n" + path;
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Alien Odyssey", text.c_str(), nullptr);
        }
        save();
    }

    void panels() {
        std::string picked, font;
        {
            std::lock_guard g(pickedLock_);
            std::swap(picked, picked_);
            std::swap(font, pickedFont_);
        }
        if (!font.empty()) chooseFont(font);
        if (!picked.empty()) addFolder(picked, true);
        if (!host.running()) launcher();
        if (host.showDebug) debug();
    }

    void launcher() {
        ImGuiViewport* v = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(v->GetWorkCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
        ImGui::Begin("Alien Odyssey", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        if (!ready())
            ImGui::TextUnformatted("This player needs the files of the game: its disc, as an image or as a folder.");
        ImGui::InputTextWithHint("##folder", "folder or disc image", folder_, sizeof folder_);
        ImGui::SameLine();
        if (ImGui::Button("Add") && folder_[0]) addFolder(folder_, true);
        ImGui::SameLine();
        if (ImGui::Button("Image..."))
            SDL_ShowOpenFileDialog(onPicked, this, nullptr, nullptr, 0, nullptr, false);
        ImGui::SameLine();
        if (ImGui::Button("Folder...")) SDL_ShowOpenFolderDialog(onPicked, this, nullptr, nullptr, false);
        if (!message_.empty()) ImGui::TextUnformatted(message_.c_str());
        if (ready()) {
            ImGui::SeparatorText("Play");
            if (ImGui::Button("Play the game")) job_ = [this] { playGame(); };
            for (auto& [name, part] : std::initializer_list<std::pair<const char*, int>>{
                     {"Opening", 0}, {"Credits", 5}, {"Forest", 1}, {"First village", 2}, {"Second village", 3}, {"Mine", 4}}) {
                ImGui::SameLine();
                if (!ImGui::Button(name)) continue;
                job_ = [this, part] {
                    if (part == 0) Opening(host, settings).run();
                    else if (part == 1) shoot<Forest>(true);
                    else if (part == 5) Credits(host, settings).run();
                    else if (part == 4) shoot<Mine>(true);
                    else Village(host, settings, part - 1).run();
                };
            }
            int hard = settings.hard;
            bool changed = ImGui::Combo("Difficulty", &hard, "Normal\0Expert\0");
            settings.hard = hard != 0;
            changed |= ImGui::Combo("Language", &settings.language, "English\0Dutch\0German\0French\0Spanish\0Italian\0");
            changed |= ImGui::Checkbox("Subtitles", &settings.subtitles);
            if (changed) save();
            ImGui::SeparatorText("Look around");
            ImGui::InputText("##video", video_, sizeof video_);
            ImGui::SameLine();
            if (ImGui::Button("Show the video")) job_ = [this] { playVideo(video_); };
        }
        ImGui::End();
    }

    void debug() {
        if (ImGui::Begin("Debug", &host.showDebug, ImGuiWindowFlags_AlwaysAutoResize)) {
            if (!ride) {
                ImGui::TextUnformatted("nothing is being played");
                ImGui::End();
                return;
            }
            Ride& r = *ride;
            ImGui::Text("sequence %d, %d of %d to go, picture %d of %d", r.sequence + 1, r.sequencesLeft,
                        r.sequencesAll, r.film.frame, r.film.frames);
            ImGui::Text("heat %d of %d, shield %d of %d", r.heat, r.heatMax, r.shield, r.shieldMax);
            ImGui::TextUnformatted(r.state().c_str());
            ImGui::Checkbox("Nobody of ours can die", &r.cannotLose);
        }
        ImGui::End();
    }
};

int run(int argc, char** argv) {
    std::string action, arg, recordFolder, logFile, keysFile, savedKeys, soundFont, saves;
    std::vector<std::string> roots;
    int language = -1, frames = 0, every = 1;
    uint32_t seed = 0;
    bool automatic = false, expert = false, intro = true, lose = false, unhurt = false, watch = false, wild = false,
         traitor = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 < argc) return argv[++i];
            usage(argv[0]);
            std::exit(2);
        };
        if (a == "--gamedata") roots.push_back(next());
        else if (a == "--play" || a == "--credits" || a == "--forest" || a == "--mine" || a == "--files" || a == "--selftest") action = a;
        else if (a == "--foot" || a == "--video") {
            action = a;
            arg = next();
        } else if (a == "--expert") expert = true;
        else if (a == "--language") language = std::clamp(std::atoi(next().c_str()), 0, LANGUAGES - 1);
        else if (a == "--soundfont") soundFont = std::filesystem::absolute(next()).string();
        else if (a == "--no-intro") intro = false;
        else if (a == "--seed") seed = (uint32_t)std::strtoul(next().c_str(), nullptr, 0);
        else if (a == "--auto") automatic = true;
        else if (a == "--frames") frames = std::atoi(next().c_str());
        else if (a == "--lose") lose = true;
        else if (a == "--unhurt") unhurt = true;
        else if (a == "--watch") watch = true;
        else if (a == "--wild") wild = true;
        else if (a == "--traitor") traitor = true;
        else if (a == "--record") recordFolder = next();
        else if (a == "--log") logFile = next();
        else if (a == "--savekeys") savedKeys = next();
        else if (a == "--keys") keysFile = next();
        else if (a == "--saves") saves = next();
        else if (a == "--every") every = std::max(std::atoi(next().c_str()), 1);
        else {
            usage(argv[0]);
            return a == "--help" || a == "-h" ? 0 : 2;
        }
    }
    if (action == "--selftest") return selfTest() ? 0 : 1;

    auto p = std::make_unique<Player>();
    for (const std::string& r : roots) p->addFolder(r);
    if ((!action.empty() || automatic) && !p->ready()) {
        std::fprintf(stderr, "No Alien Odyssey files found. Say where they are with --gamedata.\n");
        return 1;
    }
    if (action == "--files") {
        std::printf("%s", p->data.describe().c_str());
        return 0;
    }

    Recorder recorder;
    recorder.every = every;
    if (!recordFolder.empty() && !recorder.open(recordFolder)) {
        std::fprintf(stderr, "cannot write to %s\n", recordFolder.c_str());
        return 1;
    }
    AutoRobot robot(&p->ride, &p->onFoot, recordFolder.empty() ? nullptr : &recorder);
    robot.loser = lose;
    robot.watcher = watch;
    robot.wild = wild;
    robot.traitor = traitor;
    robot.limit = frames;
    if (!logFile.empty()) robot.log.open(logFile);
    if (!savedKeys.empty()) robot.saved.open(savedKeys);
    p->unhurt = unhurt;
    if (!keysFile.empty() && !robot.loadKeys(keysFile)) {
        std::fprintf(stderr, "no keys in %s\n", keysFile.c_str());
        return 1;
    }
    if (automatic) p->host.runHeadless(&robot);
    else if (!p->window()) return 1;
    p->savesHere = saves;
    if (language >= 0) p->settings.language = language;
    if (expert) p->settings.hard = true;
    p->host.seed(seed ? seed : automatic ? 1 : (uint32_t)SDL_GetPerformanceCounter());
    if (!soundFont.empty()) p->settings.soundFont = soundFont;
    p->apply();
    if (!soundFont.empty() && p->settings.soundFont.empty()) {
        std::fprintf(stderr, "not a SoundFont: %s\n", soundFont.c_str());
        return 1;
    }
    try {
        if (action == "--play") p->playGame();
        else if (action == "--credits") Credits(p->host, p->settings).run();
        else if (action == "--forest") p->shoot<Forest>(intro, unhurt);
        else if (action == "--mine") p->shoot<Mine>(intro, unhurt);
        else if (action == "--video") p->playVideo(arg);
        else if (action == "--foot") p->walk(arg);
        else if (!automatic) p->shell();
    } catch (Quit) {
    } catch (Leave) {
    } catch (const std::runtime_error& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
    if (automatic) std::printf("%d pictures, %.1f s\n", robot.frames, p->host.now() / 1000);
    p->save();
    if (!recorder.close()) {
        std::fprintf(stderr, "not everything could be written\n");
        return 1;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    // Built without a console of its own; text goes to the one it was started from, if any.
    if (_fileno(stdout) < 0 && AttachConsole(ATTACH_PARENT_PROCESS)) {
        std::freopen("CONOUT$", "w", stdout);
        std::freopen("CONOUT$", "w", stderr);
    }
#endif
    return run(argc, argv);
}
