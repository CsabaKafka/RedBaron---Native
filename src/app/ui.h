// Screens of the user interface. Deliberately without SDL so they can be tested without a window.
#pragma once
#include <array>
#include <memory>
#include <optional>
#include <utility>
#include <string>
#include <vector>

#include "app/config.h"
#include "app/joystick.h"
#include "audio/enginesound.h"
#include "formats/archive.h"
#include "formats/font.h"
#include "formats/image.h"
#include "render/framebuffer.h"
#include "render/raster.h"

namespace rb {

enum class Key { None, Left, Right, Up, Down, PageUp, PageDown, Home, Enter, Escape, Space, Backspace, Char, F2, F3 };

struct Input {
    enum Type { KeyDown, KeyUp, MouseMove, MouseDown, MouseUp, Wheel, MouseLeave } type = KeyDown;
    Key key = Key::None;
    char ch = 0;            // for Key::Char, upper case letter or digit
    double x = 0, y = 0;    // mouse position in the 320x200 grid
    double dx = 0, dy = 0;  // mouse movement in the same grid
    int button = 0;         // 1 = left, 3 = right
    double wheel = 0;       // positive = forward
};

// Output of a screen: 320x200 or 1280x800 with palette.
struct Canvas {
    Framebuffer fb;
    Palette pal{};
    // True color 0x00RRGGBB, as large as fb; empty = colors from pal. Even with true color the color numbers in fb stay
    // those of the palette output (tests compare them with the screenshots).
    std::vector<std::uint32_t> rgb;
    int scale() const { return fb.width / 320; }
};

class App;

class Screen {
public:
    virtual ~Screen() = default;
    virtual void input(const Input& in, App& app) = 0;
    virtual void update(double /*seconds*/) {}
    // Position of joystick and pedals, before every update; only the topmost screen gets it.
    virtual void steer(const StickState&) {}
    // true: redraw continuously. Otherwise it is enough after inputs and about 10 times per second.
    virtual bool animating() const { return false; }
    // Engine sound while this screen is on top.
    virtual EngineTone engineTone() const { return {}; }
    // true: draws the mouse pointer of the original itself, the system pointer is hidden.
    virtual bool drawsCursor() const { return false; }
    // true only for the menu GRAPHICS OPTIONS (the G key closes it again).
    virtual bool isGraphicsMenu() const { return false; }
    virtual void draw(Canvas& c) = 0;
};

class App {
public:
    explicit App(const GameData& g);

    const GameData& data;
    Font menuFont; // FONT2.FNT
    Font smallFont; // FONT3.FNT

    // Camera of VIEW AIRPLANES. Confirmed by playing the original: it is kept when paging, the initial view only
    // appears after restarting the game. So it belongs to the session.
    struct AirplaneCamera {
        double heading = 0; // rotation by arrow diamond and ROTATE, radians
        double tilt = 0;    // tilt by the arrow diamond, radians, positive = camera higher
        double zoom = 1;    // magnification with the mouse wheel (our addition)
    } airplaneCamera;
    // View in the cockpit (C key in VIEW AIRPLANES), empty = initial view.
    std::optional<CockpitLook> cockpitLook;
    // Display, set in the menu GRAPHICS OPTIONS (G key, our addition); applies to VIEW AIRPLANES and Famous Aces; saved
    // in graphics.ini when running in the window. High resolution 1280x800 (the original only knows 320x200).
    bool airplaneHighRes = false;
    // Sky colors of the original. Otherwise the sky is darker (our choice).
    bool originalSky = false;
    // True color; otherwise 256 colors as in the original.
    bool trueColor = true;
    // Refined airplane models (so far the German ones), otherwise the models of the original.
    bool detailedModels = true;
    // Textured models in the landscape (so far one hangar), otherwise the objects of the original.
    bool detailedScenery = true;
    // Folder of the textured models (models next to the EXE); empty: none (tests of the other images).
    std::filesystem::path modelDir;
    // File in which GRAPHICS OPTIONS saves the display after every change (graphics.ini next to the EXE, only set in
    // the window); empty: do not save (commands and tests).
    std::filesystem::path graphicsFile;
    GraphicsSettings graphics() const { return {airplaneHighRes, originalSky, trueColor, detailedModels, detailedScenery}; }
    void setGraphics(const GraphicsSettings& s) {
        airplaneHighRes = s.highRes, originalSky = s.originalSky, trueColor = s.trueColor, detailedModels = s.detailedModels,
        detailedScenery = s.detailedScenery;
    }
    void graphicsChanged() const { saveGraphics(graphicsFile, graphics()); }

    void push(std::unique_ptr<Screen> s) { pending_ = std::move(s); }
    void pop() { popRequested_ = true; }
    // Closes GRAPHICS OPTIONS; the screen below is told the current mouse position.
    void closeGraphicsMenu() { popRequested_ = true; resume_ = true; }
    void quit() { stack_.clear(); pending_.reset(); popRequested_ = false; quit_ = true; }
    std::size_t depth() const { return stack_.size(); } // open screens on top of each other
    bool running() const { return !quit_ && !stack_.empty(); }

    void input(const Input& in);
    void update(double seconds) { if (running()) stack_.back()->update(seconds); }
    void steer(const StickState& s) { if (running()) stack_.back()->steer(s); }
    bool animating() const { return running() && stack_.back()->animating(); }
    EngineTone engineTone() const { return running() ? stack_.back()->engineTone() : EngineTone{}; }
    bool drawsCursor() const { return running() && stack_.back()->drawsCursor(); }
    // Screens set the mouse pointer (320x200 grid); the window picks up the request.
    void warpMouse(double x, double y) { warp_ = std::pair{x, y}; }
    std::optional<std::pair<double, double>> takeMouseWarp() { return std::exchange(warp_, std::nullopt); }
    void draw(Canvas& c) {
        c.rgb.clear();
        if (running()) stack_.back()->draw(c);
    }
    void applyChanges();

private:
    std::vector<std::unique_ptr<Screen>> stack_;
    std::unique_ptr<Screen> pending_;
    bool popRequested_ = false, quit_ = false, resume_ = false;
    std::optional<std::pair<double, double>> warp_;
    std::optional<std::pair<double, double>> mouse_; // last mouse position, empty = outside the window
};

// Text with shadow; coordinates in the 320x200 grid.
void label(Canvas& c, const Font& f, const std::string& s, int x, int y, Rgb color);
// Lines of text on a dark bar at the bottom of the image.
void footer(Canvas& c, const Font& f, const std::vector<std::string>& lines);

std::unique_ptr<Screen> makeMainMenu(App& app);
std::unique_ptr<Screen> makeSingleMissionMenu(App& app);
// GRAPHICS OPTIONS (our addition): radio buttons for the display, opens with the G key.
std::unique_ptr<Screen> makeGraphicsMenu(App& app);
std::unique_ptr<Screen> makeImageViewer(App& app, const std::string& first = {});
std::unique_ptr<Screen> makeModelViewer(App& app, const std::string& first = {});
// VIEW AIRPLANES as in the original: first the dialog VIEW WHOSE AIRPLANES? (ps_015).
std::unique_ptr<Screen> makeAirplaneChooser(App& app);
enum class AirForce { Central, Allied }; // German Air Service, Royal Flying Corps
// Airplanes of one side; first = name from FIGHTER.DAT, e.g. "Spad 7", also selects the side.
std::unique_ptr<Screen> makeAirplaneViewer(App& app, const std::string& first = {});
// To match screenshots: set livery zones and camera.
struct AirplaneOptions {
    AirForce force = AirForce::Central; // only counts without first
    std::string first;
    std::optional<std::array<std::uint8_t, 6>> zones;
    // rotation, distance, sideways, eye height (model radii), tilt, focal length, light x, light y
    std::optional<std::array<double, 8>> camera;
    std::optional<int> horizon; // horizon row instead of the scene of the side
    std::optional<int> marking; // marking group (switch 2), -1 = none
    std::optional<std::array<double, 6>> world; // landscape camera: eye x, y, z, heading, focal length, pivot distance
    bool noLandscape = false;   // without scenery (to match the airplane camera)
    bool level = false;         // level instead of on the tail skid (to match three-view drawings)
};
std::unique_ptr<Screen> makeAirplaneViewer(App& app, const AirplaneOptions& opt);
// Famous Aces: list of aces (ps_017 to ps_022) and the airplanes of an ace (ps_023 to ps_027); ace = number in ACE.DAT.
std::unique_ptr<Screen> makeAceList(App& app);
std::unique_ptr<Screen> makeAceViewer(App& app, std::size_t ace);

} // namespace rb
