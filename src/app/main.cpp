// Programmeinstieg: Fenster, Eingabe und Ausgabe mit SDL3.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>

#include "app/commands.h"
#include "app/config.h"
#include "app/ui.h"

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
    App app(g);
    app.graphicsFile = cfg.graphicsFile;
    app.setGraphics(loadGraphics(cfg.graphicsFile)); // zuletzt in GRAPHICS OPTIONS gewaehlt
    app.push(makeMainMenu(app));
    app.applyChanges();

    Canvas canvas;
    Uint64 last = SDL_GetTicksNS();
    bool cursorHidden = false;
    while (app.running()) {
        if (!app.animating()) SDL_WaitEventTimeout(nullptr, 100); // spart Rechenzeit im Leerlauf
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
        app.update(std::min(0.1, static_cast<double>(now - last) / 1e9));
        last = now;
        if (SDL_GetWindowFlags(win.window) & SDL_WINDOW_MINIMIZED) {
            SDL_Delay(50);
            continue;
        }
        if (app.drawsCursor() != cursorHidden) {
            cursorHidden = app.drawsCursor();
            cursorHidden ? SDL_HideCursor() : SDL_ShowCursor();
        }
        app.draw(canvas);
        win.present(canvas);
        SDL_Delay(1); // falls VSync nicht verfuegbar ist
    }
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + std::min(1, argc), argv + argc);
    try {
        const char* base = SDL_GetBasePath();
        const Config cfg = loadConfig(pathFromUtf8(base ? base : "."));
        const GameData game(cfg.dataDir);
        if (!args.empty()) return runCommand(args, game, printConsole);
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
