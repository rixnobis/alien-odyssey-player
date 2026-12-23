#include "host.h"

#include <algorithm>
#include <cstdio>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

namespace {

uint8_t wide(uint8_t v) { return (uint8_t)(v << 2 | v >> 4); }

}  // namespace

bool Host::openWindow() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return false;
    }
    float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (!SDL_CreateWindowAndRenderer("Alien Odyssey", 960, 740, SDL_WINDOW_RESIZABLE, &win_, &ren_)) {
        SDL_Log("SDL_CreateWindowAndRenderer: %s", SDL_GetError());
        return false;
    }
    SDL_SetRenderVSync(ren_, 1);
    tex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, Screen::W, Screen::H);
#if SDL_VERSION_ATLEAST(3, 4, 0)
    SDL_SetTextureScaleMode(tex_, SDL_SCALEMODE_PIXELART);
#else
    SDL_SetTextureScaleMode(tex_, SDL_SCALEMODE_NEAREST);
#endif

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NoMouseCursorChange;
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImGui::GetStyle().FontScaleDpi = scale;
    ImGui_ImplSDL3_InitForSDLRenderer(win_, ren_);
    ImGui_ImplSDLRenderer3_Init(ren_);
    return true;
}

Host::~Host() {
    if (ImGui::GetCurrentContext()) {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }
    if (tex_) SDL_DestroyTexture(tex_);
    if (ren_) SDL_DestroyRenderer(ren_);
    if (win_) SDL_DestroyWindow(win_);
}

int Host::random() {
    rng_ = rng_ * 0x41c64e6d + 0x3039;
    return rng_ >> 16 & 0x7fff;
}

// ---- events ----

void Host::placeMouse(float x, float y) {
    if (imgW_ <= 0) return;
    now_.x = std::clamp((int)((x - imgX_) / imgW_ * Screen::W), 0, Screen::W - 1);
    now_.y = std::clamp((int)((y - imgY_) / imgH_ * Screen::H), 0, Screen::H - 1);
    now_.moved = true;
}

// The number of a key on the PC's first keyboards, which the game's settings and saved games use; 0 when it had no such
// key. The right one of two keys counts as the left one, and the arrows as those of the number block.
static size_t pcKey(SDL_Scancode k) {
    static constexpr SDL_Scancode KEYS[] = {
        SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4,
        SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0,
        SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_TAB, SDL_SCANCODE_Q,
        SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R, SDL_SCANCODE_T, SDL_SCANCODE_Y, SDL_SCANCODE_U, SDL_SCANCODE_I,
        SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_RETURN,
        SDL_SCANCODE_LCTRL, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_F, SDL_SCANCODE_G,
        SDL_SCANCODE_H, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L, SDL_SCANCODE_SEMICOLON,
        SDL_SCANCODE_APOSTROPHE, SDL_SCANCODE_GRAVE, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_Z,
        SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V, SDL_SCANCODE_B, SDL_SCANCODE_N, SDL_SCANCODE_M,
        SDL_SCANCODE_COMMA, SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_KP_MULTIPLY,
        SDL_SCANCODE_LALT, SDL_SCANCODE_SPACE};
    for (size_t i = 1; i < std::size(KEYS); i++)
        if (KEYS[i] == k) return i;
    switch (k) {
        case SDL_SCANCODE_UP: case SDL_SCANCODE_KP_8: return 72;
        case SDL_SCANCODE_DOWN: case SDL_SCANCODE_KP_2: return 80;
        case SDL_SCANCODE_LEFT: case SDL_SCANCODE_KP_4: return 75;
        case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_KP_6: return 77;
        case SDL_SCANCODE_RCTRL: return 29;
        case SDL_SCANCODE_RALT: return 56;
        case SDL_SCANCODE_KP_ENTER: return 28;
        case SDL_SCANCODE_DELETE: return 83;
        default: return 0;
    }
}

void Host::pump() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        ImGui_ImplSDL3_ProcessEvent(&e);
        bool inside = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.x >= imgX_ && e.button.y >= imgY_ &&
                      e.button.x < imgX_ + imgW_ && e.button.y < imgY_ + imgH_;
        bool ui = ImGui::GetIO().WantCaptureMouse && !(windowed_ && inside);
        switch (e.type) {
            case SDL_EVENT_QUIT:
                quitting_ = true;
                break;
            case SDL_EVENT_MOUSE_MOTION:
                placeMouse(e.motion.x, e.motion.y);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (ui) break;
                if (e.button.button == SDL_BUTTON_LEFT) now_.fire = latched_.fire = true;
                if (e.button.button == SDL_BUTTON_RIGHT) now_.shield = latched_.shield = true;
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (e.button.button == SDL_BUTTON_LEFT) now_.fire = false;
                if (e.button.button == SDL_BUTTON_RIGHT) now_.shield = false;
                break;
            case SDL_EVENT_KEY_DOWN: {
                if (e.key.repeat || ImGui::GetIO().WantTextInput) break;
                if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT))) {
                    SDL_SetWindowFullscreen(win_, !(SDL_GetWindowFlags(win_) & SDL_WINDOW_FULLSCREEN));
                    break;
                }
                switch (e.key.key) {
                    case SDLK_ESCAPE:
                        latched_.escape = true;
                        break;
                    case SDLK_RETURN:
                        latched_.enter = true;
                        break;
                    case SDLK_P:
                        if (!typing) pauseKey_ = !pauseKey_;
                        break;
                }
                latched_.keys.set(pcKey(e.key.scancode));
                if (e.key.scancode == SDL_SCANCODE_LCTRL || e.key.key == SDLK_SPACE) latched_.fire = true;
                if (e.key.scancode == SDL_SCANCODE_LSHIFT) latched_.shield = true;
                if (e.key.scancode == SDL_SCANCODE_LEFT) latched_.across = -1;
                if (e.key.scancode == SDL_SCANCODE_RIGHT) latched_.across = 1;
                if (e.key.scancode == SDL_SCANCODE_UP) latched_.along = -1;
                if (e.key.scancode == SDL_SCANCODE_DOWN) latched_.along = 1;
                break;
            }
        }
    }
}

Input Host::input() {
    Input i = now_;
    if (win_ && !robot_) {
        const bool* keys = SDL_GetKeyboardState(nullptr);
        for (int k = 0; k < SDL_SCANCODE_COUNT; k++)
            if (keys[k]) i.keys.set(pcKey((SDL_Scancode)k));
        i.fire |= keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_SPACE];
        i.shield |= keys[SDL_SCANCODE_LSHIFT];
        i.bankLeft = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_N];
        i.bankRight = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_M];
        i.across = keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT];
        i.along = keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP];
    }
    i.keys |= latched_.keys;
    i.keys.reset(0);
    i.fire |= latched_.fire;
    i.shield |= latched_.shield;
    i.escape |= latched_.escape;
    i.enter |= latched_.enter;
    if (!i.across) i.across = latched_.across;
    if (!i.along) i.along = latched_.along;
    latched_ = {};
    now_.moved = false;
    return i;
}

void Host::flushInput() { latched_ = {}; }

void Host::applyVolumes() { audio.setVolumes(soundVolume, musicVolume); }

// ---- time ----

void Host::waitUntil(double t) {
    if (!win_) {
        clock_ = std::max(clock_, t);
        return;
    }
    // Keeps drawing the interface at the display's own rate until the time comes.
    do {
        drawFrame(true);
        clock_ = (double)SDL_GetTicksNS() / 1e6;
        if (pauseKey_) {
            audio.pause(true);
            while (pauseKey_ && !quitting_ && !leaving_) drawFrame(true);
            audio.pause(false);
            double now = (double)SDL_GetTicksNS() / 1e6;
            t += now - clock_;
            paused_ += now - clock_;
            clock_ = now;
        }
        if (quitting_ || leaving_) break;
        double left = t - clock_;
        if (left > 0 && left < 4) {
            SDL_DelayNS((Uint64)(left * 1e6));
            clock_ = t;
        }
    } while (clock_ < t);
    clock_ = (double)SDL_GetTicksNS() / 1e6;
}

void Host::showUntil(double t) {
    if (robot_) robot_->frame(*this, now_);
    waitUntil(t + paused_);
    if (quitting_) throw Quit{};
    if (leaving_) {
        leaving_ = false;
        throw Leave{};
    }
}

// ---- drawing ----

void Host::drawFrame(bool game) {
    pump();
    game_ = game;

    if (game) {
        void* pixels;
        int pitch;
        if (SDL_LockTexture(tex_, nullptr, &pixels, &pitch)) {
            uint8_t rgb[256][3];
            for (int i = 0; i < 256; i++)
                for (int c = 0; c < 3; c++) rgb[i][c] = wide(scr.dac[(size_t)i * 3 + c]);
            for (int y = 0; y < Screen::H; y++) {
                uint8_t* to = (uint8_t*)pixels + y * pitch;
                for (int x = 0; x < Screen::W; x++, to += 4) {
                    const uint8_t* c = rgb[scr.px[(size_t)y * Screen::W + x]];
                    to[0] = c[0];
                    to[1] = c[1];
                    to[2] = c[2];
                    to[3] = 255;
                }
            }
            SDL_UnlockTexture(tex_);
        }
    }

    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    bool full = SDL_GetWindowFlags(win_) & SDL_WINDOW_FULLSCREEN;
    float mouseY = ImGui::GetIO().MousePos.y;
    barHeight_ = 0;
    // In full screen the bar comes down when the mouse touches the top edge, and stays while it is on it.
    float reach = barShown_ ? ImGui::GetFrameHeight() : 3;
    barShown_ = false;
    if (!full || (mouseY >= 0 && mouseY < reach) || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) {
        if (ImGui::BeginMainMenuBar()) {
            barShown_ = true;
            if (ImGui::BeginMenu("System")) {
                ImGui::MenuItem("Pause", "P", &pauseKey_, game);
                if (ImGui::MenuItem("Full screen", "F11", full)) SDL_SetWindowFullscreen(win_, !full);
                ImGui::MenuItem("Game in window", nullptr, &windowed_);
                ImGui::MenuItem("Square pixels", nullptr, &squarePixels);
                ImGui::MenuItem("Debug window", nullptr, &showDebug);
                ImGui::Separator();
                if (ImGui::MenuItem("Back to the launcher", nullptr, false, game)) leaving_ = true;
                if (ImGui::MenuItem("Quit")) quitting_ = true;
                ImGui::EndMenu();
            }
            if (menus) menus();
            if (game && pauseKey_) ImGui::TextUnformatted("Paused");
            if (!full) barHeight_ = ImGui::GetWindowHeight();
            ImGui::EndMainMenuBar();
        }
    }
    if (panels) panels();

    // The original picture is 320x200 on a 4:3 screen, so its pixels are taller than wide.
    float aspect = squarePixels ? 1.6f : 4.0f / 3.0f;
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(win_, &ww, &wh);
    float density = SDL_GetWindowPixelDensity(win_);
    if (density <= 0) density = 1;
    auto fit = [&](float x, float y, float w, float h) {
        float iw = w, ih = w / aspect;
        if (ih > h) {
            ih = h;
            iw = h * aspect;
        }
        imgX_ = x + (w - iw) / 2;
        imgY_ = y + (h - ih) / 2;
        imgW_ = iw;
        imgH_ = ih;
    };
    if (windowed_ && game) {
        ImGui::SetNextWindowSize(ImVec2(660, 540), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Game")) {
            ImVec2 pos = ImGui::GetCursorScreenPos(), avail = ImGui::GetContentRegionAvail();
            fit(pos.x, pos.y, avail.x, avail.y);
            ImGui::SetCursorScreenPos(ImVec2(imgX_, imgY_));
            ImGui::Image((ImTextureID)(intptr_t)tex_, ImVec2(imgW_, imgH_));
        }
        ImGui::End();
    } else {
        fit(0, barHeight_, (float)ww / density, (float)wh / density - barHeight_);
    }

    ImGui::Render();
    SDL_SetRenderDrawColor(ren_, 0, 0, 0, 255);
    SDL_RenderClear(ren_);
    if (game && !windowed_) {
        SDL_FRect r = {imgX_ * density, imgY_ * density, imgW_ * density, imgH_ * density};
        SDL_RenderTexture(ren_, tex_, nullptr, &r);
    }
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), ren_);
    SDL_RenderPresent(ren_);
    bool overGame = game && !ImGui::GetIO().WantCaptureMouse;
    if (overGame)
        SDL_HideCursor();
    else
        SDL_ShowCursor();
}

void Host::reset() {
    pauseKey_ = false;
    flushInput();
    audio.stopSounds();
    audio.stopFilm();
    {
        auto held = audio.lock();
        audio.music().stop();
    }
    audio.pause(false);
}

void Host::drawIdle() {
    drawFrame(false);
    clock_ = (double)SDL_GetTicksNS() / 1e6;
    leaving_ = false;
    if (quitting_) throw Quit{};
}

bool Host::savePicture(const std::string& path) const {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", Screen::W, Screen::H);
    for (uint8_t i : scr.px)
        for (int c = 0; c < 3; c++) std::fputc(wide(scr.dac[(size_t)i * 3 + c]), f);
    bool ok = !std::ferror(f);
    return std::fclose(f) == 0 && ok;
}
