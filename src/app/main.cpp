// Programmeinstieg: Fenster, Eingabe und Ausgabe mit SDL3.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <span>

#include "app/commands.h"
#include "app/config.h"
#include "app/joystick.h"
#include "app/ui.h"
#include "audio/enginesound.h"

using namespace rb;

namespace {

// Das Programm hat keine eigene Konsole. Bei Aufruf aus einer Konsole oder mit Umleitung
// geht die Ausgabe trotzdem dorthin.
void printConsole(const std::string& s) {
#ifdef _WIN32
    static const HANDLE out = [] {
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        if (h && h != INVALID_HANDLE_VALUE) return h;
        if (!AttachConsole(ATTACH_PARENT_PROCESS)) return HANDLE{nullptr};
        SetConsoleOutputCP(CP_UTF8);
        return CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }();
    DWORD n = 0;
    if (out && out != INVALID_HANDLE_VALUE) WriteFile(out, s.data(), static_cast<DWORD>(s.size()), &n, nullptr);
#else
    SDL_Log("%s", s.c_str());
#endif
}

struct Window {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    int tw = 0, th = 0;

    ~Window() {
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }

    static void check(bool ok) {
        if (!ok) throw std::runtime_error(std::string("SDL: ") + SDL_GetError());
    }

    void open(bool fullscreen) {
        check(SDL_Init(SDL_INIT_VIDEO));
        int k = 3; // groesstes Vielfaches von 320x240, das auf den Bildschirm passt
        SDL_Rect r;
        if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &r)) k = std::max(1, std::min(r.w / 320, (r.h - 40) / 240));
        check(SDL_CreateWindowAndRenderer("Red Baron", 320 * k, 240 * k,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                              (fullscreen ? SDL_WINDOW_FULLSCREEN : 0),
                                          &window, &renderer));
        SDL_SetRenderVSync(renderer, 1);
    }

    // Groesstes 4:3-Rechteck im Fenster, zentriert.
    SDL_FRect target() const {
        int w = 0, h = 0;
        SDL_GetRenderOutputSize(renderer, &w, &h);
        const float tw43 = std::min(static_cast<float>(w), static_cast<float>(h) * 4 / 3);
        const float dw = std::floor(tw43), dh = std::floor(tw43 * 3 / 4);
        return {std::floor((static_cast<float>(w) - dw) / 2), std::floor((static_cast<float>(h) - dh) / 2), dw, dh};
    }

    void present(const Canvas& c) {
        if (tw != c.fb.width || th != c.fb.height) {
            SDL_DestroyTexture(texture);
            tw = c.fb.width;
            th = c.fb.height;
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, tw, th);
            check(texture != nullptr);
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        }
        void* pixels = nullptr;
        int pitch = 0;
        check(SDL_LockTexture(texture, nullptr, &pixels, &pitch));
        const bool direct = c.rgb.size() == c.fb.px.size();
        for (int y = 0; y < th; ++y) {
            auto* row = reinterpret_cast<Uint32*>(static_cast<Uint8*>(pixels) + static_cast<std::ptrdiff_t>(y) * pitch);
            for (int x = 0; x < tw; ++x) {
                const auto i = c.fb.index(x, y);
                if (direct) {
                    row[x] = c.rgb[i];
                    continue;
                }
                const Rgb q = c.pal[c.fb.px[i]];
                row[x] = (Uint32{q.r} << 16) | (Uint32{q.g} << 8) | q.b;
            }
        }
        SDL_UnlockTexture(texture);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        const auto dst = target();
        SDL_RenderTexture(renderer, texture, nullptr, &dst);
        SDL_RenderPresent(renderer);
    }
};

// Tonausgabe. Ohne Tongeraet oder ohne lesbare Klangdaten bleibt das Spiel stumm.
struct Sound {
    std::unique_ptr<EngineSound> engine;
    SDL_AudioStream* stream = nullptr;

    explicit Sound(const GameData& g) {
        try {
            engine = std::make_unique<EngineSound>(g);
        } catch (const FormatError& e) {
            SDL_Log("Kein Ton: %s", e.what());
            return;
        }
        const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, EngineSound::kRate};
        if (SDL_InitSubSystem(SDL_INIT_AUDIO))
            stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Sound::fill, engine.get());
        if (!stream || !SDL_ResumeAudioStreamDevice(stream)) SDL_Log("Kein Ton: %s", SDL_GetError());
    }
    ~Sound() { SDL_DestroyAudioStream(stream); }
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;

    void set(const EngineTone& t) {
        if (engine) engine->set(t);
    }

    static void SDLCALL fill(void* engine, SDL_AudioStream* stream, int bytes, int) {
        std::array<std::int16_t, 512> part;
        while (bytes > 0) {
            const int n = std::min(static_cast<int>(part.size()), (bytes + 1) / 2);
            static_cast<EngineSound*>(engine)->render(std::span(part).first(static_cast<std::size_t>(n)));
            SDL_PutAudioStreamData(stream, part.data(), n * 2);
            bytes -= n * 2;
        }
    }
};

// Joysticks und Pedale, auch waehrend des Spiels an- und abgesteckt. Ohne Geraet bleibt die Tastatur.
struct Joysticks {
    std::vector<SDL_Joystick*> open;

    Joysticks() {
        if (!SDL_InitSubSystem(SDL_INIT_JOYSTICK)) SDL_Log("Kein Joystick: %s", SDL_GetError());
        // Die Achsen werden abgefragt. Ihre Ereignisse wuerden das Fenster auch ohne Bewegung dauernd wecken.
        for (Uint32 t : {SDL_EVENT_JOYSTICK_AXIS_MOTION, SDL_EVENT_JOYSTICK_BALL_MOTION, SDL_EVENT_JOYSTICK_HAT_MOTION,
                         SDL_EVENT_JOYSTICK_BUTTON_DOWN, SDL_EVENT_JOYSTICK_BUTTON_UP, SDL_EVENT_JOYSTICK_UPDATE_COMPLETE})
            SDL_SetEventEnabled(t, false);
    }
    ~Joysticks() {
        for (auto* j : open) SDL_CloseJoystick(j);
    }
    Joysticks(const Joysticks&) = delete;
    Joysticks& operator=(const Joysticks&) = delete;

    void added(SDL_JoystickID id) {
        SDL_Joystick* j = SDL_OpenJoystick(id);
        if (!j) SDL_Log("Joystick: %s", SDL_GetError());
        else if (std::find(open.begin(), open.end(), j) != open.end()) SDL_CloseJoystick(j); // zaehlt nur die Verweise
        else open.push_back(j);
    }
    void removed(SDL_JoystickID id) {
        std::erase_if(open, [&](SDL_Joystick* j) {
            if (SDL_GetJoystickID(j) != id) return false;
            SDL_CloseJoystick(j);
            return true;
        });
    }
    StickState read(const JoystickSettings& s) const {
        SDL_UpdateJoysticks();
        std::vector<JoystickDevice> devices;
        for (auto* j : open) {
            JoystickDevice d{SDL_GetJoystickVendor(j), SDL_GetJoystickProduct(j), {}, {}};
            for (int i = 0; i < SDL_GetNumJoystickAxes(j); ++i)
                d.axes.push_back(std::max(-1.0, SDL_GetJoystickAxis(j, i) / 32767.0));
            for (int i = 0; i < SDL_GetNumJoystickButtons(j); ++i) d.buttons.push_back(SDL_GetJoystickButton(j, i));
            devices.push_back(std::move(d));
        }
        return readSticks(devices, s);
    }
};

Input keyInput(const SDL_KeyboardEvent& e) {
    Input in;
    switch (e.key) {
    case SDLK_LEFT: in.key = Key::Left; break;
    case SDLK_RIGHT: in.key = Key::Right; break;
    case SDLK_UP: in.key = Key::Up; break;
    case SDLK_DOWN: in.key = Key::Down; break;
    case SDLK_PAGEUP: in.key = Key::PageUp; break;
    case SDLK_PAGEDOWN: in.key = Key::PageDown; break;
    case SDLK_HOME: in.key = Key::Home; break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: in.key = Key::Enter; break;
    case SDLK_ESCAPE: in.key = Key::Escape; break;
    case SDLK_SPACE: in.key = Key::Space; break;
    case SDLK_BACKSPACE: in.key = Key::Backspace; break;
    case SDLK_F2: in.key = Key::F2; break;
    case SDLK_F3: in.key = Key::F3; break;
    default:
        if ((e.key >= 'a' && e.key <= 'z') || (e.key >= '0' && e.key <= '9')) {
            in.key = Key::Char;
            in.ch = toUpper(std::string(1, static_cast<char>(e.key)))[0];
        }
    }
    return in;
}

void runWindow(const GameData& g, const Config& cfg) {
    Window win;
    win.open(cfg.fullscreen);
    Sound sound(g);
    Joysticks joysticks;
    App app(g);
    app.graphicsFile = cfg.graphicsFile;
    app.modelDir = cfg.modelDir;
    app.setGraphics(loadGraphics(cfg.graphicsFile)); // zuletzt in GRAPHICS OPTIONS gewaehlt
    app.push(makeMainMenu(app));
    app.applyChanges();

    Canvas canvas;
    Uint64 last = SDL_GetTicksNS();
    bool cursorHidden = false;
    while (app.running()) {
        const bool idle = !app.animating();
        if (idle) { // spart Rechenzeit; ein bewegter Stick weckt nach hoechstens 10 ms
            const int wait = joysticks.open.empty() ? 100 : 10;
            for (int ms = 0; ms < 100 && !app.animating() && !SDL_WaitEventTimeout(nullptr, wait); ms += wait)
                app.steer(joysticks.read(cfg.joystick));
        }
        SDL_Event e;
        while (app.running() && SDL_PollEvent(&e)) {
            const Uint32 type = e.type;
            SDL_ConvertEventToRenderCoordinates(win.renderer, &e); // Fenster- in Pixelkoordinaten
            const auto t = win.target();
            auto logicalX = [&](float x) { return (x - t.x) * 320.0 / std::max(1.0f, t.w); };
            auto logicalY = [&](float y) { return (y - t.y) * 200.0 / std::max(1.0f, t.h); };
            Input in;
            if (type == SDL_EVENT_QUIT) {
                app.quit();
            } else if (type == SDL_EVENT_JOYSTICK_ADDED) {
                joysticks.added(e.jdevice.which);
            } else if (type == SDL_EVENT_JOYSTICK_REMOVED) {
                joysticks.removed(e.jdevice.which);
            } else if (type == SDL_EVENT_KEY_DOWN) {
                if (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)) {
                    if (!e.key.repeat)
                        SDL_SetWindowFullscreen(win.window, !(SDL_GetWindowFlags(win.window) & SDL_WINDOW_FULLSCREEN));
                    continue;
                }
                in = keyInput(e.key);
                // Dauerdruck nur beim Blaettern, nicht bei Schaltern und Esc.
                const bool repeatable = in.key >= Key::Left && in.key <= Key::PageDown;
                if (in.key != Key::None && (!e.key.repeat || repeatable)) app.input(in);
            } else if (type == SDL_EVENT_KEY_UP) { // SDL meldet es auch, wenn das Fenster den Fokus verliert
                in = keyInput(e.key);
                in.type = Input::KeyUp;
                if (in.key != Key::None) app.input(in);
            } else if (type == SDL_EVENT_MOUSE_MOTION) {
                in.type = Input::MouseMove;
                in.x = logicalX(e.motion.x);
                in.y = logicalY(e.motion.y);
                in.dx = e.motion.xrel * 320.0 / std::max(1.0f, t.w);
                in.dy = e.motion.yrel * 200.0 / std::max(1.0f, t.h);
                app.input(in);
            } else if (type == SDL_EVENT_MOUSE_BUTTON_DOWN || type == SDL_EVENT_MOUSE_BUTTON_UP) {
                in.type = type == SDL_EVENT_MOUSE_BUTTON_DOWN ? Input::MouseDown : Input::MouseUp;
                in.button = e.button.button;
                in.x = logicalX(e.button.x);
                in.y = logicalY(e.button.y);
                app.input(in);
            } else if (type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
                in.type = Input::MouseLeave;
                app.input(in);
            } else if (type == SDL_EVENT_MOUSE_WHEEL && e.wheel.y != 0) {
                in.type = Input::Wheel;
                in.wheel = e.wheel.y;
                app.input(in);
            }
        }
        if (!app.running()) break;
        if (const auto w = app.takeMouseWarp()) { // Raster 320x200 -> Fensterkoordinaten
            const auto t = win.target();
            float wx = 0, wy = 0;
            SDL_RenderCoordinatesToWindow(win.renderer, t.x + static_cast<float>(w->first) * t.w / 320.0f,
                                          t.y + static_cast<float>(w->second) * t.h / 200.0f, &wx, &wy);
            SDL_WarpMouseInWindow(win.window, wx, wy);
        }
        const Uint64 now = SDL_GetTicksNS();
        app.steer(joysticks.read(cfg.joystick));
        // Nach dem Leerlauf beginnt eine Bewegung mit einem Bild, nicht mit der ganzen Wartezeit (sonst ein Sprung).
        const double longest = idle && app.animating() ? 1 / 60.0 : 0.1;
        app.update(std::min(longest, static_cast<double>(now - last) / 1e9));
        last = now;
        const bool minimized = SDL_GetWindowFlags(win.window) & SDL_WINDOW_MINIMIZED;
        sound.set(minimized ? EngineTone{} : app.engineTone());
        if (minimized) {
            SDL_Delay(50);
            continue;
        }
        if (app.drawsCursor() != cursorHidden) {
            cursorHidden = app.drawsCursor();
            cursorHidden ? SDL_HideCursor() : SDL_ShowCursor();
        }
        app.draw(canvas);
        win.present(canvas);
        // Hoechstens rund 60 Bilder je Sekunde, auch an schnelleren Bildschirmen und ohne VSync. Etwas unter
        // 1/60 s, damit bei 60 Hz kein Bild ausfaellt.
        constexpr Uint64 kFrame = 14'000'000;
        const Uint64 spent = SDL_GetTicksNS() - now;
        SDL_DelayNS(app.animating() && spent < kFrame ? kFrame - spent : 1'000'000);
    }
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + std::min(1, argc), argv + argc);
    try {
        const char* base = SDL_GetBasePath();
        const Config cfg = loadConfig(pathFromUtf8(base ? base : "."));
        const GameData game(cfg.dataDir);
        if (!args.empty()) return runCommand(args, game, printConsole, cfg.modelDir);
        runWindow(game, cfg);
        return 0;
    } catch (const std::exception& e) {
        if (!args.empty()) {
            printConsole(std::string("FEHLER: ") + e.what() + "\n");
        } else {
            const auto text = std::string(e.what()) + "\n\nDer Datenpfad steht in redbaron.ini neben dem Programm.";
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Red Baron", text.c_str(), nullptr);
        }
        return 1;
    }
}
