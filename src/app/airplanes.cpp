// VIEW AIRPLANES after the DOSBox screenshots ps_004 to ps_016. First the dialog VIEW WHOSE AIRPLANES? (ps_015, palette
// PS.PAL) asks for the side. List and texts come from FIGHTER.DAT and FTEXT.DAT, models from the TBL/CLG files, palette
// FIGHTER.PAL, ornaments from PARTS.BMP. Frame, bar, buttons and arrow diamond are measured in the screenshot and
// compared pixel by pixel in test_ui.cpp. The scene (camera, ground, shadow) is only an approximation (ASSUMPTION,
// docs/OPEN.md).
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "app/ui.h"
#include "app/aceliveries.h"
#include "app/cockpit.h"
#include "app/motion.h"
#include "formats/aces.h"
#include "formats/fighters.h"
#include "formats/model.h"
#include "formats/world.h"
#include "render/menustyle.h"
#include "render/mesh.h"
#include "render/raster.h"
#include "render/textured.h"

namespace rb {
namespace {

// ASSUMPTION: name -> model and side are assigned by name; the files do not refer to each other. Spaces are ignored in
// the comparison because FIGHTER.DAT in the volume says "D.H.2" and the loose file "D. H. 2".
struct Known {
    const char* name;
    const char* model;
    AirForce side;
};

// Livery zones 0..5 per model, measured in the normal view of every airplane (ps_075 to ps_096): camera fitted to
// outline and shadow, then for every zone the most frequent color under its pixels. The original shades every face
// (several tones of a color row per zone); here every zone carries its most frequent tone. ASSUMPTION: zones that are
// not visible carry the color with the most pixels. Zone 2 (upper side of the upper wing) and 5 lie in front of the
// background and were measured without masking it (see app/aceliveries.h).
struct Livery {
    const char* model;
    std::array<std::uint8_t, 6> zones;
};
constexpr Livery kLiveries[] = {
    {"FOKE3", {47, 47, 47, 47, 38, 47}}, // ps_075 Fokker Eindecker, zone 1, 3, 5 not visible
    {"HALBD2", {47, 38, 99, 94, 38, 38}}, // ps_076 Halberstadt D. II, zone 1, 5 not visible
    {"ALBA_D2", {23, 14, 79, 79, 14, 79}}, // ps_077 Albatros D. II, zone 5 not visible
    {"ALBA_D3", {79, 73, 23, 23, 72, 23}}, // ps_078 Albatros D. III, zone 5 not visible
    {"ALBA_D5", {23, 14, 79, 79, 12, 79}}, // ps_079 Albatros D. Va, zone 5 not visible
    {"PFALZ", {79, 73, 87, 79, 73, 79}}, // ps_080 Pfalz D. III, zone 5 not visible
    {"FOKDR1", {23, 79, 79, 79, 15, 79}}, // ps_081 Fokker Dr. I, zone 1, 5 not visible
    {"FOKD7", {111, 81, 111, 107, 102, 111}}, // ps_082 Fokker D. VII, zone 5 not visible
    {"SIEMENS", {43, 37, 95, 95, 38, 43}}, // ps_083 Siemens Schuckert, zone 5 not visible, zone 4 = fuselage side
    {"FOKD8", {95, 89, 95, 95, 89, 95}}, // ps_084 Fokker D. VIII, zone 3, 5 not visible, zone 4 = fuselage side
    {"NIEU11", {87, 87, 87, 87, 75, 87}}, // ps_085 Nieuport 11, zone 1, 5 not visible
    {"MORANE", {87, 87, 87, 87, 75, 87}}, // ps_086 Morane Bullet, zone 3, 5 not visible, zone 0, 1 only a few pixels at
                                          // the tail
    {"AIRCO", {75, 95, 99, 95, 90, 89}}, // ps_087 Airco D. H. 2, zone 1 not visible, zone 4 and 5 = nacelle
    {"SOPPUP", {99, 90, 99, 95, 90, 95}}, // ps_088 Sopwith Pup, zone 5 not visible
    {"NIEUPORT", {87, 87, 87, 79, 75, 87}}, // ps_089 Nieuport 17, zone 1, 5 not visible
    {"SPAD_7", {99, 96, 99, 99, 93, 99}}, // ps_090 Spad 7, zone 5 not visible
    {"SOPTRI", {99, 94, 99, 95, 88, 99}}, // ps_091 Sopwith Triplane, zone 5 not visible, zone 3 = middle wing
    {"SE5", {99, 90, 99, 95, 90, 90}}, // ps_092 S. E. 5a, zone 5 = cowling
    {"CAMEL", {99, 90, 99, 95, 99, 99}}, // ps_093 Sopwith Camel, zone 5 not visible
    {"SPAD_13", {99, 96, 99, 99, 93, 99}}, // ps_094 Spad 13, zone 5 not visible
    {"NIEU28", {99, 99, 99, 99, 88, 99}}, // ps_095 Nieuport 28, zone 1, 5 not visible
    {"SNIPE", {99, 90, 99, 95, 90, 95}}, // ps_096 Sopwith Snipe, zone 5 not visible
};

// Scene per side. Confirmed by playing the original: when paging, the background stays exactly the same, only the
// airplane changes; so horizon and initial rotation belong to the side, not to the airplane. heading: rotation of the
// initial view in radians, found by comparing outlines. horizon: row of the horizon.
struct Scene {
    double heading;
    int horizon;
};
// Confirmed (ps_075 to ps_096): both sides show the airplane with its nose to the left in front of hangar and flag, the
// German one with horizon 78 (ps_075 equals ps_006), the Allied one with 74. ps_004 and ps_005 show a rotated camera
// (the rotation is kept during the session). ASSUMPTION: the Allied side has the same initial rotation as the German
// one (outline comparison, deviation within the accuracy of the measurement).
constexpr Scene kCentralScene{-0.8455, 78}; // Fokker Eindecker, ps_006 and ps_075
constexpr Scene kAlliedScene{-0.8455, 74};  // ps_085 to ps_096
const Scene& sceneOf(AirForce f) { return f == AirForce::Central ? kCentralScene : kAlliedScene; }

constexpr Known kKnown[] = {
    {"MoraneBullet", "MORANE", AirForce::Allied},       {"AircoD.H.2", "AIRCO", AirForce::Allied},
    {"Nieuport17", "NIEUPORT", AirForce::Allied},       {"SopwithPup", "SOPPUP", AirForce::Allied},
    {"SopwithTriplane", "SOPTRI", AirForce::Allied},    {"Spad7", "SPAD_7", AirForce::Allied},
    {"S.E.5a", "SE5", AirForce::Allied},                {"SopwithCamel", "CAMEL", AirForce::Allied},
    {"Spad13", "SPAD_13", AirForce::Allied},            {"SopwithSnipe", "SNIPE", AirForce::Allied},
    {"Nieuport11", "NIEU11", AirForce::Allied},         {"Nieuport28", "NIEU28", AirForce::Allied},
    {"FokkerEindecker", "FOKE3", AirForce::Central},    {"AlbatrosD.II", "ALBA_D2", AirForce::Central},
    {"AlbatrosD.III", "ALBA_D3", AirForce::Central},    {"AlbatrosD.Va", "ALBA_D5", AirForce::Central},
    {"PfalzD.III", "PFALZ", AirForce::Central},         {"FokkerDr.I", "FOKDR1", AirForce::Central},
    {"FokkerD.VII", "FOKD7", AirForce::Central},        {"FokkerD.VIII", "FOKD8", AirForce::Central},
    {"HalberstadtD.II", "HALBD2", AirForce::Central},   {"SiemensSchuckert", "SIEMENS", AirForce::Central},
};

const Known* lookup(const std::string& name) {
    std::string key;
    for (char ch : name)
        if (ch != ' ') key += ch;
    for (const auto& k : kKnown)
        if (key == k.name) return &k;
    return nullptr;
}

// Arrow diamond: four diamonds with radius 7. Arrow masks relative to the center, read from ps_004 (pixels with color
// 246 or 252). The dots at the edge of a diamond come from the neighboring diamonds and are left out when drawing.
struct Arrow {
    int cx, cy;
    std::vector<std::pair<int, int>> mask;
};
const std::array<Arrow, 4>& arrows() {
    static const std::array<Arrow, 4> a{{
        {35, 151, {{0, -2}, {-1, -1}, {0, -1}, {1, -1}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 0}, {-3, 1}, {-2, 1},
                   {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1}, {-1, 2}, {0, 2}, {1, 2}, {-1, 3}, {0, 3}, {1, 3}}},
        {27, 159, {{0, -2}, {-1, -1}, {0, -1}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 0}, {-3, 1}, {-2, 1}, {-1, 1},
                   {0, 1}, {1, 1}, {2, 1}, {-2, 2}, {-1, 2}, {0, 2}, {1, 2}, {2, 2}, {-1, 3}, {0, 3}, {0, 4}}},
        {43, 159, {{0, -2}, {0, -1}, {1, -1}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 0}, {-2, 1}, {-1, 1}, {0, 1},
                   {1, 1}, {2, 1}, {3, 1}, {-2, 2}, {-1, 2}, {0, 2}, {1, 2}, {2, 2}, {0, 3}, {1, 3}, {0, 4}}},
        {35, 167, {{-1, -2}, {0, -2}, {1, -2}, {-1, -1}, {0, -1}, {1, -1}, {-3, 0}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0},
                   {2, 0}, {3, 0}, {-2, 1}, {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {-1, 2}, {0, 2}, {1, 2}, {0, 3}}},
    }};
    return a;
}
enum ArrowId { ArrowUp, ArrowLeft, ArrowRight, ArrowDown };

bool inDiamond(const Arrow& a, int x, int y) { return std::abs(x - a.cx) + std::abs(y - a.cy) <= 7; }

void drawArrow(Framebuffer& fb, const Arrow& a) {
    auto inMask = [&](int dx, int dy) {
        return std::find(a.mask.begin(), a.mask.end(), std::pair{dx, dy}) != a.mask.end();
    };
    for (int dy = -7; dy <= 7; ++dy)
        for (int dx = -7; dx <= 7; ++dx) {
            const int d = std::abs(dx) + std::abs(dy);
            if (d > 7) continue;
            std::uint8_t c;
            if (d == 7) {
                c = dy <= 0 ? 253 : 245;
            } else {
                const bool cur = inMask(dx, dy), below = inMask(dx, dy + 1);
                c = cur ? (below ? 246 : 252) : (below ? 243 : 249);
            }
            fb.put(a.cx + dx, a.cy + dy, c);
        }
}

struct Btn {
    Box box;
    const char* text;
};
// The three lower buttons as in ps_004. ROTATE is our addition, to the right of the text field, which is narrower for
// it; the arrow keys go around in this order.
constexpr std::array<Btn, 4> kButtons{{{{9, 178, 100, 195}, "PREVIOUS"},
                                       {{114, 178, 205, 195}, "NEXT"},
                                       {{219, 178, 310, 195}, "BACK"},
                                       {{258, 149, 310, 166}, "ROTATE"}}};
// If the airplane has a cockpit (textured model with an eye point), ROTATE and COCKPIT share the space next to the text
// field (our addition; the split is an ASSUMPTION).
constexpr std::array<Btn, 5> kCockpitButtons{{kButtons[0], kButtons[1], kButtons[2],
                                              {{258, 143, 310, 158}, "ROTATE"},
                                              {{258, 160, 310, 175}, "COCKPIT"}}};
enum ButtonId { Previous, Next, Continue, Rotate, Cockpit };

// Text field in the original (ps_004, ps_005): frame (64,149)-(306,172), text from (67,152) in color 248, line spacing
// 6, wrapping at 230 to 232 pixels (confirmed by both screenshots). Our deviation: the field is narrower to make room
// for the ROTATE button and one line taller in return; frame, colors and line spacing stay.
constexpr Box kTextBox{64, 143, 250, 172};
constexpr int kTextX = 67, kTextY = 146, kLineStep = 6;
constexpr int kWrapWidth = kTextBox.x1 - 2 - kTextX + 1; // to the inner edge

constexpr int kSceneBottom = 139;
constexpr double kLandscapeFocal = 132.3; // focal length of the landscape, see AirplaneViewer
// Arrow diamond in the original (ps_006 to ps_013, Fokker Eindecker): every click on left/right moves the camera around
// the airplane by about 7.3 degrees (measured: 3 clicks to the right = 7.1/13.8/21.9 degrees), the landscape turns
// along; up/down zoom (ps_011: down increases the distance by the factor 1.21). Our deviation, as in the first version:
// the camera glides as long as an arrow is held and the mouse pointer stays on it. Left/right moves it around the
// airplane, up/down moves it on an arc up or down while it keeps looking at the airplane; the horizon moves along. No
// zoom. ASSUMPTION (values of the first version): orbiting 1.5 radians per second, raising/lowering 0.5 radians per
// second from 0.1 below to 0.6 above the initial tilt. Confirmed by playing the original: the camera keeps its position
// even when VIEW AIRPLANES is opened again, the initial view only appears after starting the game
// (App::airplaneCamera).
constexpr double kTurnSpeed = 1.5;
// Zoom with the mouse wheel (our addition, not in the original): magnifies the image around the airplane. Step and
// limits are an ASSUMPTION; the step equals that of the cockpit view.
constexpr double kZoomMin = 0.6, kZoomMax = 6, kZoomStep = 1.15;
constexpr double kTiltMin = -0.1, kTiltMax = 0.6, kTiltSpeed = 0.5;

// Our choice: airplanes without evaluated screenshots carry the British green, measured on the ace airplanes Camel, Pup
// and Snipe (ps_060, ps_062, ps_064, ps_067, ps_071; S.E.5a is the same except for the invisible zone 2). ASSUMPTION:
// the ace livery equals the normal one; used for all sides for now.
constexpr std::array<std::uint8_t, 6> kDefaultZones{99, 90, 99, 95, 90, 90};

// Speed of the camera movement with ROTATE (button or R key), radians per second.
constexpr double kOrbitSpeed = 0.7;

// Our deviation: the sky is darker, like a real sky. The colors 48 to 63 (in FIGHTER.PAL a pale gradient from gray blue
// to gray) get a gradient from hazy light blue at the horizon (63) to deep blue at the top (48). The color numbers stay
// those of the original, only their RGB values change; airplanes, landscape and frames do not use 48 to 63 (checked on
// all airplane models and the rendered screens). The H key switches to the original sky.
void darkenSky(Palette& p) {
    constexpr Rgb horizon{162, 182, 204}, top{70, 114, 176};
    for (int i = 48; i <= 63; ++i) {
        const double t = std::pow((63 - i) / 15.0, 0.8); // 0 at the horizon, 1 at the top
        auto mix = [t](std::uint8_t a, std::uint8_t b) {
            return static_cast<std::uint8_t>(std::lround(a + (b - a) * t));
        };
        p[static_cast<std::size_t>(i)] = Rgb{mix(horizon.r, top.r), mix(horizon.g, top.g), mix(horizon.b, top.b)};
    }
}

Image loadCursor(const GameData& data) {
    const auto essentials = parseBmp(data.load("ESNTL.BMP"));
    if (essentials.empty()) throw FormatError("ESNTL.BMP: contains no mouse pointer");
    return essentials.front();
}

// One page of the viewer: entry in FIGHTER.DAT and the text below.
struct ViewerEntry {
    std::size_t fighter = 0;
    std::string text;
    std::optional<std::array<std::uint8_t, 6>> zones; // own livery (Famous Aces)
    int marking = -1; // marking group of the model (switch 2), -1 = none
};

class AirplaneViewer : public Screen {
public:
    // fighters: FIGHTER.DAT/FTEXT.DAT; shows the airplanes of the side force, sorted by introduction
    // (fighterListOrder). Confirmed (ps_075 to ps_096): German Air Service starts with the Fokker Eindecker, Royal
    // Flying Corps with the Nieuport 11.
    AirplaneViewer(App& app, std::vector<Fighter> fighters, AirForce force, const AirplaneOptions& opt,
                   std::vector<ViewerEntry> entries = {}, std::string title = {}, std::optional<Scene> scene = {})
        : font_(parseFont(app.data.load("FONT1.FNT"))), titleFont_(app.menuFont), textFont_(app.smallFont),
          pal_(parsePalette(app.data.load("FIGHTER.PAL"))), parts_(parseBmp(app.data.load("PARTS.BMP"))),
          fighters_(std::move(fighters)), data_(app.data), modelDir_(app.modelDir), options_(opt), force_(force), scene_(scene.value_or(sceneOf(force))),
          heading_(app.airplaneCamera.heading), tilt_(app.airplaneCamera.tilt), zoom_(app.airplaneCamera.zoom), high_(app.airplaneHighRes), originalSky_(app.originalSky), trueColor_(app.trueColor), detailed_(app.detailedModels), scenery_(app.detailedScenery), list_(std::move(entries)),
          fixedTitle_(std::move(title)) {
        if (parts_.size() < 16) throw FormatError("PARTS.BMP: too few images for VIEW AIRPLANES");
        // Without given entries: all airplanes of the side with their text from FTEXT.DAT.
        if (list_.empty()) {
            std::vector<std::size_t> side;
            for (std::size_t i = 0; i < fighters_.size(); ++i) {
                const Known* k = lookup(fighters_[i].name);
                if (k && k->side == force_) side.push_back(i);
            }
            for (std::size_t i : fighterListOrder(fighters_, std::move(side)))
                list_.push_back({i, fighters_[i].text, std::nullopt, -1});
        }
        for (const auto& e : list_)
            if (e.fighter >= fighters_.size()) throw FormatError("Airplane missing in FIGHTER.DAT");
        if (list_.empty()) throw FormatError("FIGHTER.DAT: no airplanes for this side");
        cursor_ = loadCursor(app.data);
        // Landscape: objects from PTPLANE.TBL, placed according to PTPLANE.WLD (hangars, flag, tower, trees, airfield,
        // hills). Switch 0 of the objects selects the side.
        landObjects_ = parseModelCollection(app.data.load("PTPLANE.TBL"));
        landWorld_ = parseWorld(app.data.load("PTPLANE.WLD"));
        landscape_.objects = &landObjects_;
        landscape_.world = &landWorld_;
        landscape_.side = force_ == AirForce::Central ? 0 : 1;
        // Textured models of our own, where they exist: models/PTPLANE-<object>-<side>.rbm for one side, otherwise
        // models/PTPLANE-<object>.rbm for both (objects that look the same on both sides, such as the tower).
        landTextured_.resize(landObjects_.size());
        for (std::size_t i = 0; i < landObjects_.size() && !modelDir_.empty(); ++i) {
            const std::string stem = "PTPLANE-" + std::to_string(i);
            for (const auto& name : {stem + "-" + std::to_string(landscape_.side) + ".rbm", stem + ".rbm"}) {
                const auto file = modelDir_ / name;
                if (!std::filesystem::exists(file)) continue;
                landTextured_[i] = sceneryMesh(parseRbm(readFile(file)));
                break;
            }
        }
        // Camera of the landscape, fitted to the background plates (most frequent pixel value per position) of ps_028
        // to ps_096: flagpole and flag, six treetops, the hilltop and 21 points on the edges of the ground areas are
        // off by less than 1 pixel on average (tip of the flag: 3 rows, see OPEN.md). Both sides show the same section,
        // only shifted by the horizon row (78 and 74). Pivot: fitted jointly to ps_008 to ps_010 (8.3/15.8/24.9
        // degrees) and ps_004/ps_005 (-88.7/-86.7 degrees); it lies 679 units in front of the eye on the viewing axis
        // (0.6 to the side), which is where the airplane stands. The airplane camera alone gives the same rotation for
        // ps_004 (88.9 degrees).
        landscape_.eyeX = 633.5;
        landscape_.eyeY = 319.8;
        landscape_.eyeZ = 136.2;
        landscape_.yaw = -2.3827;
        landscape_.focal = kLandscapeFocal;
        landscape_.pivot = 678.7;
        show(0);
    }

    // For tests and --render-screen: select an airplane by name.
    bool showByName(const std::string& name) {
        for (std::size_t i = 0; i < list_.size(); ++i)
            if (toUpper(fighters_[list_[i].fighter].name) == toUpper(name)) return show(static_cast<int>(i)), true;
        return false;
    }

    bool drawsCursor() const override { return true; }
    // Confirmed (ps_006 = ps_007 after 10 seconds): nothing moves in the original without input. Exceptions: raising or
    // lowering the camera while the arrow is held; a running engine (E key) and the controls.
    bool animating() const override { return rotating_ || heldArrow() >= 0 || (hasEngine() && motion_.moving()); }
    EngineTone engineTone() const override { return hasEngine() ? motion_.tone(true) : EngineTone{}; }

    void steer(const StickState& s) override {
        if (hasEngine()) motion_.steer(s);
    }

    void update(double s) override {
        if (rotating_) heading_ += s * kOrbitSpeed;
        if (textured_ && motion_.moving()) {
            motion_.update(s);
            textured_->setMotion(motion_.state());
        }
        switch (heldArrow()) {
        case ArrowLeft: heading_ += s * kTurnSpeed; break;
        case ArrowRight: heading_ -= s * kTurnSpeed; break;
        case ArrowUp: tilt_ = std::min(kTiltMax, tilt_ + s * kTiltSpeed); break;
        case ArrowDown: tilt_ = std::max(kTiltMin, tilt_ - s * kTiltSpeed); break;
        default: break;
        }
    }

    void input(const Input& in, App& app) override {
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            mouseX_ = static_cast<int>(std::floor(in.x));
            mouseY_ = static_cast<int>(std::floor(in.y));
            mouseSeen_ = true;
            hot_ = buttonAt(mouseX_, mouseY_); // highlighted as in the menu (our addition)
        }
        switch (in.type) {
        case Input::MouseLeave:
            mouseSeen_ = false;
            hot_ = -1;
            arrow_ = -1;
            break;
        case Input::MouseDown:
            if (in.button == 1) {
                pressed_ = hot_;
                arrow_ = arrowAt(mouseX_, mouseY_);
            }
            if (in.button == 3) pressedRight_ = true;
            break;
        case Input::MouseUp:
            if (in.button == 1) {
                arrow_ = -1;
                const bool same = pressed_ >= 0 && pressed_ == hot_;
                pressed_ = -1;
                if (same) choose(hot_, app);
            }
            if (in.button == 3 && pressedRight_) { // ASSUMPTION: one level back, as in the menu
                pressedRight_ = false;
                app.pop();
            }
            break;
        case Input::Wheel:
            zoom_ = std::clamp(zoom_ * std::pow(kZoomStep, std::clamp(in.wheel, -3.0, 3.0)), kZoomMin, kZoomMax);
            if (std::abs(zoom_ - 1) < 1e-6) zoom_ = 1; // forward and back yields exactly the old image
            break;
        case Input::KeyDown:
            switch (in.key) {
            // ASSUMPTION: arrow keys cycle through the buttons as in the menu.
            case Key::Left:
            case Key::Up: select(hot_ < 0 ? 0 : (hot_ + buttonCount() - 1) % buttonCount(), app); break;
            case Key::Right:
            case Key::Down: select(hot_ < 0 ? 0 : (hot_ + 1) % buttonCount(), app); break;
            case Key::Space:
                if (hasEngine()) { // gun as in the cockpit (our addition); buttons then only react to Enter
                    motion_.control(' ', true);
                    break;
                }
                [[fallthrough]];
            case Key::Enter:
                if (hot_ >= 0) choose(hot_, app);
                break;
            case Key::Escape: app.pop(); break; // ASSUMPTION: like BACK, return to the selection
            case Key::Home: zoom_ = 1; break;
            case Key::PageUp: choose(Previous, app); break;
            case Key::PageDown: choose(Next, app); break;
            case Key::Char:
                // Display (resolution, sky, colors, models): menu GRAPHICS OPTIONS, G key.
                if (in.ch == 'R') choose(Rotate, app); // A moves the stick
                if (in.ch == 'C' && hasCockpit()) choose(Cockpit, app);
                if (in.ch == 'E' && hasEngine()) motion_.toggleEngine(); // our addition
                if (hasEngine()) motion_.control(in.ch, true); // controls as in the cockpit (our addition)
                break;
            default: break;
            }
            break;
        case Input::KeyUp:
            if (in.key == Key::Char) motion_.control(in.ch, false);
            if (in.key == Key::Space) motion_.control(' ', false);
            break;
        default: break;
        }
    }

    void draw(Canvas& c) override {
        c.pal = pal_;
        if (!originalSky_) darkenSky(c.pal);
        auto& fb = c.fb;
        const bool color = trueColor_ && error_.empty();
        const int k = high_ && error_.empty() ? 4 : 1;
        fb.resize(320 * k, 200 * k);
        RgbImage scene;
        TrueColor tc;
        if (color) {
            scene.resize(320 * k, (kSceneBottom + 1) * k);
            tc.pal = &c.pal;
            tc.out = &scene;
            tc.haze = c.pal[63]; // sky at the horizon
        }
        drawScene(fb, color ? &tc : nullptr);
        if (k == 1 && !color) {
            drawFrame(fb);
            if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
            return;
        }
        // Frame, buttons, text and mouse pointer are the graphics of the original (magnified 4 times in high
        // resolution). What the frame lets through follows from two passes on different backgrounds.
        Framebuffer a(320, 200), b(320, 200);
        a.clear(0);
        b.clear(1);
        for (Framebuffer* ui : {&a, &b}) {
            drawFrame(*ui);
            if (mouseSeen_) drawSprite(*ui, cursor_, mouseX_, mouseY_);
        }
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                const auto i = a.index(x, y);
                if (a.px[i] == b.px[i]) fb.fillRect(x * k, y * k, k, k, a.px[i]);
            }
        if (!color) return;
        // True color: scene from the RGB image, everything else from the palette.
        c.rgb.resize(fb.px.size());
        auto pack = [](Rgb q) { return (std::uint32_t{q.r} << 16) | (std::uint32_t{q.g} << 8) | q.b; };
        for (int y = 0; y < fb.height; ++y)
            for (int x = 0; x < fb.width; ++x) {
                const auto i = fb.index(x, y);
                const auto u = a.index(x / k, y / k);
                const bool ui = a.px[u] == b.px[u];
                c.rgb[i] = !ui && y < scene.height ? pack(scene.px[i]) : pack(c.pal[fb.px[i]]);
            }
    }

private:
    const ViewerEntry& entry() const { return list_[static_cast<std::size_t>(current_)]; }
    const Fighter& fighter() const { return fighters_[entry().fighter]; }
    // Confirmed (ps_023 to ps_027): for an ace the title says "VON RICHTHOFEN'S PLANES".
    std::string title() const { return fixedTitle_.empty() ? fighter().name : fixedTitle_; }

    void show(int i) {
        current_ = i;
        // Confirmed by playing the original: when paging, it keeps the camera position (rotation and height) and the
        // background; the initial view only appears after starting the game.
        const Fighter& f = fighter();
        lines_ = wrapText(textFont_, entry().text, kWrapWidth);
        known_ = lookup(f.name);
        error_.clear();
        model_ = {};
        mesh_.reset();
        textured_.reset();
        motion_.reset();
        if (!known_) {
            error_ = "NO MODEL FOR " + toUpper(f.name);
            return;
        }
        zones_ = kDefaultZones;
        for (const auto& l : kLiveries)
            if (std::string_view(l.model) == known_->model) zones_ = l.zones;
        if (entry().zones) zones_ = *entry().zones;
        if (options_.zones) zones_ = *options_.zones;
        try {
            model_ = loadModel(data_, known_->model);
            // Textured model of our own (models/<name>.rbm), if there is one. It has fixed colors; with its own livery
            // (Famous Aces, --zones) the refined model is used instead.
            const auto file = modelDir_ / (std::string(known_->model) + ".rbm");
            if (!modelDir_.empty() && !entry().zones && !options_.zones && std::filesystem::exists(file))
                textured_ = fitToOriginal(parseRbm(readFile(file)), model_.model);
            else mesh_ = remodel(known_->model, model_.model);
        } catch (const FormatError& e) {
            error_ = e.what();
        }
    }

    bool hasEngine() const { return error_.empty() && detailed_ && textured_ && textured_->hasRotor(); }
    bool hasCockpit() const { return error_.empty() && detailed_ && textured_ && textured_->eye; }
    int buttonCount() const { return static_cast<int>(hasCockpit() ? kCockpitButtons.size() : kButtons.size()); }
    const Btn& button(int i) const {
        const auto n = static_cast<std::size_t>(i);
        return hasCockpit() ? kCockpitButtons[n] : kButtons[n];
    }

    int buttonAt(int x, int y) const {
        for (int i = 0; i < buttonCount(); ++i)
            if (button(i).box.contains(x, y)) return i;
        return -1;
    }

    static int arrowAt(int x, int y) {
        for (int i = 0; i < 4; ++i)
            if (inDiamond(arrows()[static_cast<std::size_t>(i)], x, y)) return i;
        return -1;
    }

    // Held arrow as long as the mouse pointer stays on it; otherwise -1.
    int heldArrow() const {
        if (!mouseSeen_ || arrow_ < 0 || arrowAt(mouseX_, mouseY_) != arrow_) return -1;
        return arrow_;
    }

    void select(int i, App& app) {
        hot_ = i;
        const Box& b = button(i).box;
        mouseX_ = (b.x0 + b.x1) / 2;
        mouseY_ = (b.y0 + b.y1) / 2;
        mouseSeen_ = true;
        app.warpMouse(mouseX_ + 0.5, mouseY_ + 0.5);
    }

    void choose(int i, App& app) {
        const int n = static_cast<int>(list_.size());
        // ASSUMPTION: the list wraps around. BACK (CONTINUE in the original) returns to the selection dialog (our
        // choice; to the main menu in the original).
        if (i == Previous) show((current_ + n - 1) % n);
        if (i == Next) show((current_ + 1) % n);
        if (i == Continue) app.pop();
        if (i == Rotate) rotating_ = !rotating_;
        if (i == Cockpit) openCockpit(app);
    }

    void openCockpit(App& app) {
        rotating_ = false;
        Palette dark = pal_;
        darkenSky(dark);
        GroundView v = camera();
        const Landscape land = landscape_;
        v.landscape = nullptr; // CockpitView inserts its own copy
        v.color = nullptr;
        app.push(makeCockpitView(app, {*textured_, motion_, model_.model, colorMatch_, pal_, dark, v, land, !options_.noLandscape}));
        // After returning, only the next mouse movement counts, not the old position.
        hot_ = pressed_ = arrow_ = -1;
        mouseSeen_ = false;
    }

    // fb: 320x200 or a multiple of it (high resolution).
    void drawScene(Framebuffer& fb, const TrueColor* tc) const {
        GroundView v = camera();
        zoomIn(v);
        const int k = fb.width / 320;
        paintBands(fb, static_cast<int>(std::lround(horizonRow(v))), kSceneBottom + 1);
        if (!error_.empty()) {
            drawText(fb, textFont_, error_, 160 - textWidth(textFont_, error_) / 2, 90, 248);
            return;
        }
        Framebuffer scene(320 * k, (kSceneBottom + 1) * k);
        scene.px.assign(fb.px.begin(), fb.px.begin() + static_cast<std::ptrdiff_t>(scene.px.size()));
        if (tc) {
            paintSkyAndGround(*tc, v, scene.height);
            v.color = tc;
        }
        renderGroundSceneParallel(scene, model_.model, v);
        std::copy(scene.px.begin(), scene.px.end(), fb.px.begin());
    }

    // ASSUMPTION: values found by comparing the outlines of airplane and shadow with ps_004 (Spad 7) and ps_005
    // (Nieuport 11), mean of both. Both match with almost the same values in model radii: the original apparently
    // places the camera in proportion to the size. Arrow diamond left/right and ROTATE move the camera around the
    // airplane, up/down raise or lower it (see kTurnSpeed). The projection center stays fixed, the eye height grows
    // with the tilt, so the airplane stays in view.
    GroundView camera() const {
        GroundView v;
        constexpr double pitch0 = 0.1639;
        const Scene& scene = scene_;
        const int horizon = options_.horizon.value_or(scene.horizon);
        v.heading = scene.heading + heading_;
        v.distance = 1.5624;
        v.side = -0.0100;
        v.focal = 148.64;
        v.centerX = 160;
        v.centerY = horizon + v.focal / v.pixelAspect * std::tan(pitch0);
        v.pitch = pitch0;
        v.height = 0.3246;
        v.sun = {0.1263, -0.1767, -1};
        if (const auto& k = options_.camera) { // to match screenshots (--camera)
            const auto& c = *k;
            v.heading = c[0] + heading_;
            v.distance = c[1];
            v.side = c[2];
            v.focal = c[5];
            v.centerY = horizon + v.focal / v.pixelAspect * std::tan(c[4]);
            v.pitch = c[4];
            v.height = c[3];
            v.sun = {c[6], c[7], -1};
        }
        const double pitchBase = v.pitch;
        v.pitch = pitchBase + tilt_;
        v.height += v.distance * (std::tan(v.pitch) - std::tan(pitchBase));
        // The camera orbits the airplane: the light turns along (the shadow stays with the airplane).
        const double ca = std::cos(heading_), sa = std::sin(heading_);
        v.sun = {v.sun.x * ca - v.sun.y * sa, v.sun.x * sa + v.sun.y * ca, v.sun.z};
        v.zoneColors = zones_;
        v.state[2] = options_.marking.value_or(entry().marking);
        landscape_.focal = kLandscapeFocal; // zoomIn changes both
        landscape_.originalCulling = true;
        landscape_.textured = scenery_ ? &landTextured_ : nullptr;
        landscape_.index = &colorMatch_;
        landscape_.turn = heading_;
        landscape_.tilt = tilt_;
        if (options_.world) {
            const auto& w = *options_.world;
            landscape_.eyeX = w[0];
            landscape_.eyeY = w[1];
            landscape_.eyeZ = w[2];
            landscape_.yaw = w[3];
            landscape_.focal = w[4];
            landscape_.pivot = w[5];
        }
        v.landscape = options_.noLandscape ? nullptr : &landscape_;
        if (options_.level) v.restOnTail = false;
        v.mesh = detailed_ && mesh_ ? &*mesh_ : nullptr;
        if (detailed_ && textured_) {
            v.textured = &*textured_;
            v.index = &colorMatch_;
        }
        return v;
    }

    // Magnifies the whole image around the center of the airplane. The camera position stays the same, and so does what
    // hides what; airplane, shadow and landscape keep matching.
    void zoomIn(GroundView& v) const {
        if (zoom_ == 1) return;
        constexpr double middle = 0.2; // height of the airplane center in model radii
        const double c = std::cos(v.pitch), s = std::sin(v.pitch), z = middle - v.height;
        const double row = v.centerY - v.focal / v.pixelAspect * (v.distance * s + z * c) / (v.distance * c - z * s);
        v.centerY = row + (v.centerY - row) * zoom_;
        v.focal *= zoom_;
        landscape_.focal *= zoom_;
        landscape_.originalCulling = false; // otherwise hangars would be missing at the edge when zooming out
    }

    void drawFrame(Framebuffer& fb) const {
        drawTitleBar(fb, parts_, force_ == AirForce::Central ? 15 : 14, titleFont_, title());

        // Lower bar
        drawRing(fb, {0, 140, 319, 199}, 224, 236, 234);
        drawRing(fb, {1, 141, 318, 198}, 226, 233, 232);
        fb.fillRect(2, 142, 316, 56, 228);
        drawRing(fb, kTextBox, 233, 224, 232);
        drawRing(fb, {kTextBox.x0 + 1, kTextBox.y0 + 1, kTextBox.x1 - 1, kTextBox.y1 - 1}, 236, 226, 234);
        const Box inner{kTextBox.x0 + 2, kTextBox.y0 + 2, kTextBox.x1 - 2, kTextBox.y1 - 2};
        fb.fillRect(inner.x0, inner.y0, inner.x1 - inner.x0 + 1, inner.y1 - inner.y0 + 1, 208);
        // Text is clipped to the field (ASSUMPTION: longer texts are not paged)
        Framebuffer text(inner.x1 - inner.x0 + 1, inner.y1 - inner.y0 + 1);
        text.clear(208);
        for (std::size_t i = 0; i < lines_.size(); ++i)
            drawText(text, textFont_, lines_[i], kTextX - inner.x0, kTextY - inner.y0 + kLineStep * static_cast<int>(i), 248);
        for (int y = 0; y < text.height; ++y)
            for (int x = 0; x < text.width; ++x) fb.put(inner.x0 + x, inner.y0 + y, text.px[text.index(x, y)]);

        for (int i = 0; i < buttonCount(); ++i) {
            const auto& b = button(i);
            // ASSUMPTION: when switched on, ROTATE looks like a selected button.
            drawButton(fb, font_, b.box, b.text, i == hot_ || (i == Rotate && rotating_));
        }
        for (const auto& a : arrows()) drawArrow(fb, a);
    }

    Font font_;             // FONT1.FNT, button font
    const Font& titleFont_; // FONT2.FNT
    const Font& textFont_;  // FONT3.FNT
    Palette pal_;
    std::vector<Image> parts_;
    std::vector<Fighter> fighters_;
    const GameData& data_;
    const std::filesystem::path modelDir_;
    Image cursor_;
    AirplaneOptions options_;
    AirForce force_;
    Scene scene_;
    double& heading_; // rotation by the player, belongs to the session (App::airplaneCamera)
    double& tilt_;    // tilt by the player, radians, positive = camera higher
    double& zoom_;    // magnification with the mouse wheel
    const bool& high_;      // high resolution, belongs to the session (App::airplaneHighRes)
    const bool& originalSky_; // sky colors of the original instead of darkenSky (App::originalSky)
    const bool& trueColor_;   // true color (App::trueColor)
    const bool& detailed_;    // refined models (App::detailedModels)
    const bool& scenery_;     // refined scenery (App::detailedScenery)
    std::vector<Model> landObjects_;
    std::vector<WorldObject> landWorld_;
    std::vector<TexturedMesh> landTextured_; // per object of the TBL, without vertices: original
    mutable Landscape landscape_;
    std::vector<ViewerEntry> list_;
    std::string fixedTitle_;

    int current_ = 0;
    const Known* known_ = nullptr;
    LoadedModel model_;
    std::optional<Mesh> mesh_; // refined model, if there is one
    std::optional<TexturedMesh> textured_; // textured model, takes precedence over the refined one
    AircraftMotion motion_;                // its engine and controls
    const ColorMatch colorMatch_{pal_};    // plus the nearest colors of the palette
    std::string error_;
    std::vector<std::string> lines_;
    std::array<std::uint8_t, 6> zones_ = kDefaultZones;
    bool rotating_ = false;

    int hot_ = -1, pressed_ = -1, arrow_ = -1; // arrow_: arrow on which the button was pressed
    bool pressedRight_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

std::vector<Fighter> loadFighters(const GameData& data) {
    auto f = parseFighters(data.load("FIGHTER.DAT"), data.load("FTEXT.DAT"));
    if (f.empty()) throw FormatError("FIGHTER.DAT: no airplanes");
    return f;
}

// Dialog VIEW WHOSE AIRPLANES? after ps_015: black background, palette PS.PAL, everything measured to the pixel
// (test_ui.cpp compares). Position of the title is an ASSUMPTION: in the screenshot it is not centered but 11 pixels
// from the left edge of the panel.
constexpr Box kChooserPanel{75, 57, 229, 154};
constexpr int kChooserTitleX = 86, kChooserTitleY = 61;
constexpr int kWideInset = 16; // inset of the label field of the wide buttons (ps_015)
struct ChooserButton {
    Box box;
    const char* text;
    int part = -1;           // national insignia in PARTS.BMP, on the left at x 85 and on the right at right
    int right = 0;           // on the right the insignia are not placed quite alike (ps_015: 206 and 207)
};
constexpr std::array<ChooserButton, 4> kChooserButtons{{
    {{82, 69, 222, 87}, "German Air Service", 17, 206},
    {{82, 90, 222, 108}, "Royal Flying Corps", 16, 207},
    {{82, 111, 222, 129}, "Famous Aces", 24, 207},
    {{119, 132, 179, 149}, "CANCEL"},
}};
enum ChooserId { German, Royal, Aces, Cancel };

class AirplaneChooser : public Screen {
public:
    explicit AirplaneChooser(App& app)
        : font_(parseFont(app.data.load("FONT1.FNT"))), titleFont_(app.smallFont),
          pal_(parsePalette(app.data.load("PS.PAL"))), parts_(parseBmp(app.data.load("PARTS.BMP"))),
          cursor_(loadCursor(app.data)) {
        for (const auto& b : kChooserButtons)
            if (b.part >= static_cast<int>(parts_.size()))
                throw FormatError("PARTS.BMP: image " + std::to_string(b.part) + " is missing");
    }

    bool drawsCursor() const override { return true; }

    void input(const Input& in, App& app) override {
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            mouseX_ = static_cast<int>(std::floor(in.x));
            mouseY_ = static_cast<int>(std::floor(in.y));
            mouseSeen_ = true;
        }
        if (in.type == Input::MouseLeave) {
            mouseSeen_ = false;
            hot_ = -1;
            return;
        }
        switch (in.type) {
        case Input::MouseMove:
        case Input::MouseDown:
        case Input::MouseUp:
            hot_ = buttonAt(mouseX_, mouseY_); // highlighted as in the menu (our addition)
            if (in.type == Input::MouseDown && in.button == 1) pressed_ = hot_;
            if (in.type == Input::MouseDown && in.button == 3) pressedRight_ = true;
            if (in.type == Input::MouseUp && in.button == 1) {
                const bool same = pressed_ >= 0 && pressed_ == hot_;
                pressed_ = -1;
                if (same) choose(hot_, app);
            }
            if (in.type == Input::MouseUp && in.button == 3 && pressedRight_) {
                pressedRight_ = false;
                app.pop(); // ASSUMPTION: one level back as in the menu, so like CANCEL
            }
            break;
        case Input::KeyDown: {
            const int n = static_cast<int>(kChooserButtons.size());
            switch (in.key) {
            // ASSUMPTION: arrow keys cycle through the buttons as in the menu, the mouse pointer follows.
            case Key::Left:
            case Key::Up: select(hot_ < 0 ? 0 : (hot_ + n - 1) % n, app); break;
            case Key::Right:
            case Key::Down: select(hot_ < 0 ? 0 : (hot_ + 1) % n, app); break;
            case Key::Enter:
            case Key::Space:
                if (hot_ >= 0) choose(hot_, app);
                break;
            case Key::Escape: app.pop(); break; // ASSUMPTION: like CANCEL
            default: break;
            }
            break;
        }
        default: break;
        }
    }

    void draw(Canvas& c) override {
        c.pal = pal_;
        auto& fb = c.fb;
        fb.resize(320, 200);
        fb.clear(0);
        drawDialogPanel(fb, kChooserPanel);
        drawEngravedText(fb, titleFont_, "VIEW WHOSE AIRPLANES?", kChooserTitleX, kChooserTitleY, true);
        for (int i = 0; i < static_cast<int>(kChooserButtons.size()); ++i) {
            const auto& b = kChooserButtons[static_cast<std::size_t>(i)];
            const bool hot = i == hot_;
            if (b.part < 0) {
                drawButton(fb, font_, b.box, b.text, hot);
                continue;
            }
            drawButton(fb, font_, b.box, b.text, hot, kWideInset);
            const auto& im = parts_[static_cast<std::size_t>(b.part)];
            drawSprite(fb, im, 85, b.box.y0 + 3);
            drawSprite(fb, im, b.right, b.box.y0 + 3);
        }
        if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
    }

private:
    static int buttonAt(int x, int y) {
        for (int i = 0; i < static_cast<int>(kChooserButtons.size()); ++i)
            if (kChooserButtons[static_cast<std::size_t>(i)].box.contains(x, y)) return i;
        return -1;
    }

    void select(int i, App& app) {
        hot_ = i;
        const Box& b = kChooserButtons[static_cast<std::size_t>(i)].box;
        mouseX_ = (b.x0 + b.x1) / 2;
        mouseY_ = (b.y0 + b.y1) / 2;
        mouseSeen_ = true;
        app.warpMouse(mouseX_ + 0.5, mouseY_ + 0.5);
    }

    // In the original CONTINUE leads from the viewer to the main menu (confirmed by playing it). Our deviation: the
    // dialog stays open below, BACK returns here. CANCEL leads to the main menu, the previous level.
    void choose(int i, App& app) {
        if (i == Cancel) return app.pop();
        if (i == Aces) {
            app.push(makeAceList(app));
        } else {
            AirplaneOptions o;
            o.force = i == German ? AirForce::Central : AirForce::Allied;
            app.push(makeAirplaneViewer(app, o));
        }
        // After returning, only the next mouse movement counts, not the old position.
        hot_ = pressed_ = -1;
        mouseSeen_ = false;
    }

    Font font_;             // FONT1.FNT, button font
    const Font& titleFont_; // FONT3.FNT
    Palette pal_;
    std::vector<Image> parts_;
    Image cursor_;
    int hot_ = -1, pressed_ = -1;
    bool pressedRight_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeAirplaneChooser(App& app) { return std::make_unique<AirplaneChooser>(app); }

std::unique_ptr<Screen> makeAirplaneViewer(App& app, const AirplaneOptions& opt) {
    auto fighters = loadFighters(app.data);
    AirForce force = opt.force;
    if (!opt.first.empty()) { // the side follows from the airplane
        const Known* k = nullptr;
        for (const auto& f : fighters)
            if (toUpper(f.name) == toUpper(opt.first)) k = lookup(f.name);
        if (!k) throw FormatError("Airplane not found: " + opt.first);
        force = k->side;
    }
    auto s = std::make_unique<AirplaneViewer>(app, std::move(fighters), force, opt);
    if (!opt.first.empty() && !s->showByName(opt.first)) throw FormatError("Airplane not found: " + opt.first);
    return s;
}

std::unique_ptr<Screen> makeAceViewer(App& app, std::size_t ace) {
    auto fighters = loadFighters(app.data);
    const auto aces = parseAces(app.data.load("ACE.DAT"), app.data.load("APLANE.DAT"));
    if (ace >= aces.size()) throw FormatError("ACE.DAT: Ass " + std::to_string(ace) + " is missing");
    const Ace& a = aces[ace];
    std::vector<ViewerEntry> entries;
    for (const auto& p : a.planes) {
        const int f = fighterIndex(p.type);
        if (f < 0 || f >= static_cast<int>(fighters.size()))
            throw FormatError("APLANE.DAT: unknown airplane " + std::to_string(p.type));
        std::string text;
        for (const auto& l : p.lines)
            if (!l.empty()) text += (text.empty() ? "" : " ") + l;
        ViewerEntry e{static_cast<std::size_t>(f), std::move(text), std::nullopt, -1};
        for (const auto& l : kAceLiveries)
            if (a.name == l.ace && p.type == l.type) {
                e.zones = l.zones;
                e.marking = l.marking;
            }
        entries.push_back(std::move(e));
    }
    // Confirmed (ps_023 to ps_074): all ace views show the airplane like German Air Service with its nose to the left,
    // even for the Allied aces; the horizon row depends on the ace. ASSUMPTION: apart from that the camera is the same
    // as for German Air Service (confirmed for Udet: ps_031 equals ps_006 except for the stripe). In the original the
    // framing differs slightly per airplane type, and so does the terrain (hangar, flag, trees); both follow with the
    // landscape.
    Scene scene = kCentralScene;
    for (const auto& s : kAceScenes)
        if (a.name == s.ace) scene.horizon = s.horizon;
    // Confirmed (ps_023 to ps_027): title "VON RICHTHOFEN'S PLANES" from the short name, insignia and landscape of the
    // ace's side.
    return std::make_unique<AirplaneViewer>(app, std::move(fighters), a.side == 0 ? AirForce::Central : AirForce::Allied,
                                            AirplaneOptions{}, std::move(entries), toUpper(a.shortName) + "'S PLANES", scene);
}

std::unique_ptr<Screen> makeAirplaneViewer(App& app, const std::string& first) {
    AirplaneOptions o;
    o.first = first;
    return makeAirplaneViewer(app, o);
}

} // namespace rb
