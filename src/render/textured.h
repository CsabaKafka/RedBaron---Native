// Textured airplane model (RBM) ready to draw: scaled to the size of the original model, texture with reduced levels,
// mapping to the 256 colors of the game.
#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "formats/model.h"
#include "formats/rbm.h"
#include "render/raster.h"

namespace rb {

// Texture with halved levels; level 0 is the full size.
class Texture {
public:
    Texture() = default;
    Texture(int width, int height, std::vector<Rgb> px);
    // u, v from 0 to 1, v upward; averaged between the four nearest texels.
    Rgb sample(double u, double v, int level) const;
    // Level at which a triangle of this area (UV) on this many pixels shows about one texel per pixel.
    int levelFor(double uvArea, double pixelArea) const;
    int levels() const { return static_cast<int>(mips_.size()); }

private:
    struct Level {
        int w = 0, h = 0;
        std::vector<Rgb> px;
    };
    std::vector<Level> mips_;
};

// Position of the moving parts; all 0 = rest position, as the model is stored in the file.
struct MotionState {
    double rotor = 0;     // angle of engine and propeller, radians, clockwise as seen by the pilot
    double blur = 0;      // 0: separate blades, 1: only the translucent disc
    double warp = 0;      // -1..1, 1 = roll right (wing warping)
    double elevator = 0;  // -1..1, 1 = pulled
    double rudder = 0;    // -1..1, 1 = right; pedals and cables move along
    double compass = 0;   // compass card, radians, clockwise seen from above
    double pressure = 0;  // pressure gauge, share of the scale (may tremble slightly)
    double altitude = 0;  // altimeter, share of the scale
    double flash = 0;     // muzzle flash of the gun, 1 = just fired, 0 = none
    std::uint32_t shot = 0; // number of the shot; gives the flash a different shape every time
    bool operator==(const MotionState&) const = default;
};

struct TexturedMesh {
    struct Group {
        std::size_t first = 0, count = 0; // into index
        Rgb color;
        bool textured = false;
        bool rotor = false; // belongs to engine or propeller
    };
    struct Wire {
        Vec3 a, b;
        Rgb color;
    };
    std::vector<Vec3> pos, nrm; // model units as in the original (x across, y toward the nose, z up)
    std::vector<std::array<float, 2>> uv;
    std::vector<float> light; // per corner: brightness factor from occlusion, 1 = in the open
    std::vector<std::uint32_t> index;
    std::vector<Group> groups;
    std::vector<Wire> wires;
    Texture texture;
    // Disc of the fast turning rotor: rings whose opacity is the share of the blades (or cylinders) in the
    // circumference, so the share of the time they spend there.
    struct SweptFace {
        std::array<Vec3, 3> p;
        Vec3 normal;    // to the front; seen from behind the opposite direction applies
        Rgb color;
        double alpha = 0;
    };
    std::vector<SweptFace> swept; // rear faces first
    double rotorBlur = 0;         // see MotionState::blur

    std::vector<Vec3> muzzles;    // Muzzles: foremost end of the parts "MG" or "MG_...", one part per gun
    std::vector<SweptFace> flash; // Muzzle flash in this position, glows by itself; empty = none

    bool hasRotor() const { return !swept.empty(); }
    // Puts pos, nrm and wires into the position s. Always computed from the rest position.
    void setMotion(const MotionState& s);
    // Position at rest; ground height and tilt come from it, so the airplane stands still while the controls move.
    const std::vector<Vec3>& restPos() const { return rest_.empty() ? pos : rest_; }

    double unitsPerMeter = 1;
    std::optional<Vec3> eye; // eye point of the pilot (part "Pilot_eye"), if the model has a cockpit

private:
    friend TexturedMesh fitToOriginal(const RbmModel& m, const Model& original);
    struct Turning {
        Vec3 pivot, axis;
        double sweep = 0;
        std::string name;
        std::vector<std::uint32_t> corners;
        std::vector<std::array<std::uint32_t, 3>> front; // triangles that face along the axis
    };
    struct Pose {
        struct Corner {
            std::uint32_t corner;
            Vec3 move;
        };
        struct WireEnds {
            std::uint32_t wire;
            Vec3 a, b;
        };
        std::vector<Corner> corners;
        std::vector<WireEnds> wires;
    };
    void buildSwept();
    void buildFlash(double strength, std::uint32_t shot);
    void applyPose(const Pose& p, double amount);

    std::vector<Vec3> rest_, restNrm_;
    std::vector<Wire> restWires_;
    std::vector<Turning> turning_;
    std::array<Pose, 6> poses_; // Warp +/-, Elevator +/-, Rudder +/-
};

// Size and position after the original model: same length, nose at the same spot, wheels at the same height. The model
// is not distorted; the wingspan may therefore differ from the game (our decision, see docs/OPEN.md).
TexturedMesh fitToOriginal(const RbmModel& m, const Model& original);

// Model for an object of the landscape: origin and axes like the original object, 64 units per meter as for the Fokker
// Eindecker (461 units for 7.2 m). ASSUMPTION: 1 model unit = 1 unit of the landscape.
inline constexpr double kSceneryUnitsPerMeter = 64;
TexturedMesh sceneryMesh(const RbmModel& m);

// Nearest color of the palette per RGB value (5 bits per channel), without the sky colors 48 to 63.
class ColorMatch {
public:
    explicit ColorMatch(const Palette& pal);
    std::uint8_t operator()(Rgb c) const { return table_[(c.r >> 3) << 10 | (c.g >> 3) << 5 | (c.b >> 3)]; }
    // With a fixed 4x4 dot pattern: mixes tones that the palette lacks (beige of the covering).
    std::uint8_t dithered(Rgb c, int x, int y) const {
        constexpr int bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        const int d = (2 * bayer[(y & 3) * 4 + (x & 3)] - 15) * kDither / 16;
        auto ch = [d](std::uint8_t v) { return static_cast<std::uint8_t>(std::clamp(v + d, 0, 255)); };
        return (*this)({ch(c.r), ch(c.g), ch(c.b)});
    }

    // Dot pattern for translucent faces: covers the share alpha of the pixels.
    static bool covers(double alpha, int x, int y) {
        constexpr int bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        return alpha * 16 > bayer[(y & 3) * 4 + (x & 3)] + 0.5;
    }

private:
    static constexpr int kDither = 20; // largest deflection per channel (ASSUMPTION, by eye)
    Bytes table_;
};

} // namespace rb
