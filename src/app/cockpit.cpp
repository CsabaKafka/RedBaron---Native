// View from the pilot's seat, filling the screen: cockpit with dials, behind it the landscape of VIEW AIRPLANES. Our
// addition for textured models with an eye point (so far the Fokker Eindecker). The airplane stands on the ground;
// there is no flying here. Engine, needles, compass card, stick, pedals and control surfaces move (app/motion.h).
// Operation, field of view and limits are freely chosen (ASSUMPTION, docs/OPEN.md).
#include "app/cockpit.h"

#include <algorithm>
#include <cmath>

#include "render/menustyle.h"
#include "render/textured.h"

namespace rb {
namespace {

constexpr double kDeg = 3.14159265358979323846 / 180;
// Initial view: forward and far enough down to have sight and instruments in the image.
constexpr CockpitLook kStart{0, -20 * kDeg, 160}; // 160 pixels: 90 degrees across the image
constexpr double kYawMax = 165 * kDeg, kPitchMin = -75 * kDeg, kPitchMax = 60 * kDeg;
constexpr double kFocalMin = 120, kFocalMax = 960; // 106 to 19 degrees across the image
constexpr double kStep = 4 * kDeg;                 // per key press
constexpr double kZoomStep = 1.15;

class CockpitView : public Screen {
public:
    CockpitView(App& app, const CockpitSetup& s)
        : app_(app), s_(s), look_(app.cockpitLook.value_or(kStart)) {
        const auto essentials = parseBmp(app.data.load("ESNTL.BMP"));
        if (essentials.empty()) throw FormatError("ESNTL.BMP: contains no mouse pointer");
        cursor_ = essentials.front();
    }

    bool drawsCursor() const override { return true; }
    bool animating() const override { return s_.motion.moving(); }
    EngineTone engineTone() const override { return s_.motion.tone(false); }

    void steer(const StickState& s) override { s_.motion.steer(s); }

    void update(double seconds) override {
        if (!s_.motion.moving()) return;
        s_.motion.update(seconds);
        s_.mesh.setMotion(s_.motion.state());
    }

    void input(const Input& in, App& app) override {
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            mouseX_ = static_cast<int>(std::floor(in.x));
            mouseY_ = static_cast<int>(std::floor(in.y));
            mouseSeen_ = true;
        }
        switch (in.type) {
        case Input::MouseDown:
            if (in.button == 1) dragging_ = true;
            if (in.button == 3) pressedRight_ = true;
            break;
        case Input::MouseUp:
            if (in.button == 1) dragging_ = false;
            if (in.button == 3 && pressedRight_) app.pop();
            break;
        case Input::MouseLeave: mouseSeen_ = dragging_ = pressedRight_ = false; break;
        case Input::MouseMove:
            // The surroundings follow the dragged mouse.
            if (dragging_) turn(in.dx / look_.focal, in.dy * 1.2 / look_.focal);
            break;
        case Input::Wheel: zoom(in.wheel > 0 ? kZoomStep : 1 / kZoomStep); break;
        case Input::KeyDown:
            switch (in.key) {
            case Key::Left: turn(kStep, 0); break;
            case Key::Right: turn(-kStep, 0); break;
            case Key::Up: turn(0, kStep); break;
            case Key::Down: turn(0, -kStep); break;
            case Key::PageUp: zoom(kZoomStep); break;
            case Key::PageDown: zoom(1 / kZoomStep); break;
            case Key::Home: look_ = kStart; break;
            case Key::Escape: app.pop(); break;
            case Key::Space: s_.motion.control(' ', true); break; // gun as in the original (manual p. C-10)
            case Key::Char:
                if (in.ch == 'C') app.pop();
                if (in.ch == 'E') s_.motion.toggleEngine();
                s_.motion.control(in.ch, true);
                break;
            default: break;
            }
            break;
        case Input::KeyUp:
            if (in.key == Key::Char) s_.motion.control(in.ch, false);
            if (in.key == Key::Space) s_.motion.control(' ', false);
            break;
        }
        app.cockpitLook = look_; // kept for the session, like the camera of the outside view
    }

    void draw(Canvas& c) override {
        c.pal = app_.originalSky ? s_.pal : s_.darkSky;
        const int k = app_.airplaneHighRes ? 4 : 1;
        const bool color = app_.trueColor;
        // Do not render again without a change: the window redraws continuously even when nothing moves.
        const State now{look_.yaw, look_.pitch, look_.focal, k, color, app_.originalSky, s_.motion.state()};
        if (now != drawn_) {
            render(c.pal, k, color);
            drawn_ = now;
        }
        c.fb = scene_;
        if (color) {
            c.rgb.resize(rgb_.px.size());
            std::transform(rgb_.px.begin(), rgb_.px.end(), c.rgb.begin(), pack);
        }
        if (mouseSeen_) drawCursor(c, k, color);
    }

private:
    struct State {
        double yaw = 0, pitch = 0, focal = 0;
        int k = 0;
        bool color = false, sky = false;
        MotionState motion;
        bool operator==(const State&) const = default;
    };
    static std::uint32_t pack(Rgb q) { return (std::uint32_t{q.r} << 16) | (std::uint32_t{q.g} << 8) | q.b; }

    void turn(double yaw, double pitch) {
        look_.yaw = std::clamp(look_.yaw + yaw, -kYawMax, kYawMax);
        look_.pitch = std::clamp(look_.pitch + pitch, kPitchMin, kPitchMax);
    }
    void zoom(double f) { look_.focal = std::clamp(look_.focal * f, kFocalMin, kFocalMax); }

    void render(const Palette& pal, int k, bool color) {
        scene_.resize(320 * k, 200 * k);
        GroundView v = s_.outside;
        v.landscape = &s_.landscape;
        Landscape land;
        v = cockpitView(s_.mesh, s_.model, look_, v, land);
        if (!s_.showLandscape) land.objects = nullptr; // ground and horizon stay
        v.textured = &s_.mesh;
        v.index = &s_.index;
        paintBands(scene_, static_cast<int>(std::clamp(std::lround(horizonRow(v)), -1000L, 1000L)), 200);
        TrueColor tc;
        if (color) {
            rgb_.resize(320 * k, 200 * k);
            tc.pal = &pal;
            tc.out = &rgb_;
            tc.haze = pal[63];
            paintSkyAndGround(tc, v, 200 * k);
            v.color = &tc;
        }
        renderGroundSceneParallel(scene_, s_.model, v);
    }

    // Mouse pointer of the original, magnified 4 times in high resolution as in VIEW AIRPLANES.
    void drawCursor(Canvas& c, int k, bool color) const {
        for (int y = 0; y < cursor_.height; ++y)
            for (int x = 0; x < cursor_.width; ++x) {
                const auto p = cursor_.pixels[static_cast<std::size_t>(y * cursor_.width + x)];
                const int px = mouseX_ + x, py = mouseY_ + y;
                if (!p || px < 0 || py < 0 || px >= 320 || py >= 200) continue;
                c.fb.fillRect(px * k, py * k, k, k, p);
                if (!color) continue;
                for (int j = 0; j < k; ++j)
                    for (int i = 0; i < k; ++i) c.rgb[c.fb.index(px * k + i, py * k + j)] = pack(c.pal[p]);
            }
    }

    App& app_;
    const CockpitSetup s_;
    CockpitLook look_;
    Image cursor_;
    Framebuffer scene_{320, 200};
    RgbImage rgb_;
    State drawn_;
    bool dragging_ = false, pressedRight_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeCockpitView(App& app, const CockpitSetup& s) { return std::make_unique<CockpitView>(app, s); }

} // namespace rb
