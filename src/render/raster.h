// Software rasterizer: plain-colored faces with a z-buffer. The output is palette colors, optionally true color as well
// (TrueColor).
#pragma once
#include <array>
#include <optional>
#include <vector>

#include "formats/image.h"
#include "formats/model.h"
#include "formats/world.h"
#include "render/framebuffer.h"

namespace rb {

struct Vec3 {
    double x = 0, y = 0, z = 0;
};
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator*(Vec3 a, double f) { return {a.x * f, a.y * f, a.z * f}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 normalized(Vec3 a); // length 1, the zero vector stays
struct Mesh;
struct TexturedMesh;
class Texture;
class ColorMatch;

// True color (deliberate change from the original, see docs/OPEN.md): besides the color numbers an RGB image is
// created. Faces get brighter or darker with the incoming light, the landscape fades into haze with distance, the
// shadow darkens the ground instead of painting it black. All values are freely chosen (ASSUMPTION), tuned by eye.
struct RgbImage {
    int width = 0, height = 0;
    std::vector<Rgb> px;
    void resize(int w, int h) {
        width = w;
        height = h;
        px.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), Rgb{});
    }
};

struct TrueColor {
    const Palette* pal = nullptr;
    RgbImage* out = nullptr;     // same size as the framebuffer of the scene
    double ambient = 0.82;       // brightness of a face without sunlight
    double diffuse = 0.38;       // added with the sun straight above it
    double lineLight = 0.95;     // lines and circles (without a normal)
    double shadow = 0.5;         // brightness of the ground in the shadow
    Rgb haze{};                  // color of the haze (sky at the horizon)
    // Share of haze hazeMax * (1 - exp(-depth / hazeDistance)), depth in units of the landscape. Limited so that the
    // very distant hills (scale 2^7) stay visible.
    double hazeDistance = 60000, hazeMax = 0.4;
    // Ground: color 125 nearby, 119 far away (the original shows 119 in the 3 rows at the horizon, which is about 6000
    // units and more), transition between these distances.
    double farGroundFrom = 3500, farGroundTo = 6000;
};

Rgb scaled(Rgb c, double f);
Rgb mixed(Rgb a, Rgb b, double t); // t = 0: a, 1: b

// Points in camera coordinates: x right, y viewing direction, z up.
class Raster {
public:
    // pixelAspect: height of a pixel divided by its width (1.2 in the original). Projection center (cx, cy) in pixels;
    // the center of the image if not given. Only the rows rowFrom to rowTo - 1 are drawn.
    Raster(Framebuffer& fb, double focal, double pixelAspect = 1.2, double cx = -1, double cy = -1, int rowFrom = 0,
           int rowTo = 1 << 30);
    // Does the triangle surely lie completely outside the drawn rows or behind the eye?
    bool misses(Vec3 a, Vec3 b, Vec3 c) const;

    // New part: insignia are only raised on faces of the same part.
    double decalBias = 0;
    void beginPart() { owners_.push_back({}); partStart_ = owners_.size(); }

    // bias in model units: a face drawn later may lie this far behind the existing one and still cover it. For almost
    // parallel faces of the same part decalBias applies (insignia on slightly cambered wings). normals: normal per
    // corner in camera coordinates (true color: smooth shading), otherwise flat.
    void polygon(const std::vector<Vec3>& pts, std::uint8_t color, double bias, const std::vector<Vec3>* normals = nullptr);
    void line(Vec3 a, Vec3 b, std::uint8_t color, double bias, int thickness);
    // Is the polygon narrower than a pixel in the image, so seen edge-on?
    bool isSliver(const std::vector<Vec3>& pts) const;
    void disc(Vec3 center, double radius, std::uint8_t color, double bias);

    // Switch on true color. light: direction to the sun in camera coordinates (length 1); haze: haze by depth (0 =
    // none).
    void setTrueColor(const TrueColor* tc, Vec3 light, double haze);
    // Triangle with texture or color and smooth brightness per corner, for the textured models. Closed solids,
    // therefore without depth offset. index: color number for every RGB value.
    struct Corner {
        Vec3 p;
        double u = 0, v = 0;
        double b = 1; // brightness
    };
    // alpha < 1: translucent, does not cover what is drawn later (so draw it last); as a dot pattern with palette
    // colors.
    void triangle(const std::array<Corner, 3>& t, const Texture* tex, Rgb color, const ColorMatch& index, double alpha = 1);
    // bias as for the palette version: the line may lie this far behind what is drawn and still cover it
    void line(Vec3 a, Vec3 b, Rgb color, const ColorMatch& index, int thickness, double bias = 0);
    // Shadow: in true color the ground is darkened once per pixel.
    bool shadowMode = false;

private:
    struct P2 {
        double x, y, w; // w = 1/depth
        double b = 1;   // brightness (true color)
    };
    P2 project(Vec3 v, double b = 1) const;
    void lineBody(Vec3 a, Vec3 b, std::uint8_t color, double bias, int thickness);
    void plot(int x, int y, double w, std::uint8_t c, double bias, double b);

    Framebuffer& fb_;
    std::vector<float> depth_;
    std::vector<std::uint32_t> owner_; // index into owners_ per pixel, 0 = none
    std::vector<Vec3> owners_{Vec3{}};  // normal of every face, pointing toward the viewer
    std::size_t partStart_ = 1;
    double fx_, fy_, cx_, cy_;
    int row0_, row1_;   // drawn rows; the buffers hold only these
    std::size_t first_; // pixel at which the buffers start
    const TrueColor* tc_ = nullptr;
    Vec3 light_;
    double haze_ = 0;
    Rgb faceBase_;
    std::vector<std::uint8_t> shaded_; // already darkened in the shadow
};

struct ModelView {
    double yaw = 0, pitch = 0; // radians
    double distance = 4;       // in model radii
    std::size_t detail = 0;
    // chosen alternative per switch: propeller phase, airframe, markings
    std::array<int, 3> state{0, 0, 0};
    bool wireframe = false;
    double pixelAspect = 1.2;  // 1.0 for output with square pixels
    std::array<std::uint8_t, 6> zoneColors = kZonePlaceholder;
};

void renderModel(Framebuffer& fb, const Model& m, const ModelView& v);

// Airplane on the ground with shadow, as in VIEW AIRPLANES. World coordinates as in the model (z up), the ground lies
// at the height of the lowest model points. The caller draws sky and ground (horizonRow). All camera values are
// ASSUMPTIONS, tuned to the screenshot referenz/ps_004. Landscape behind the airplane (PTPLANE.TBL/.WLD). World: x, y
// horizontal, z up, ground at z = 0, units as in the WLD. The landscape has its own camera; the airplane does not stand
// in it.
struct Landscape {
    const std::vector<Model>* objects = nullptr;    // directory of the TBL
    const std::vector<WorldObject>* world = nullptr; // placement from the WLD
    int side = 0;        // switch 0 of the objects: 0 = German, 1 = Allied (hangars, flag)
    double eyeX = 0, eyeY = 0, eyeZ = 0; // eye point
    double yaw = 0;      // viewing direction, radians, 0 = +x, counterclockwise
    double focal = 0;    // focal length in pixels (320x200 grid), 0 = as for the airplane
    double pivot = 0;    // distance from the eye to the pivot in viewing direction (ROTATE)
    double turn = 0;     // rotation by the player, radians (as GroundView::heading)
    double tilt = 0;     // tilt by the player, radians, positive = down
    // Textured models (render/textured.h) in place of the objects with the same number (deliberate change from the
    // original); without corners: original. index belongs to them and matches the palette of the scene.
    const std::vector<TexturedMesh>* textured = nullptr;
    const ColorMatch* index = nullptr;
    // Rule of the original for leaving out objects (see drawLandscape). In the cockpit view the eye is in the middle of
    // the landscape; nearby objects would disappear when looking around.
    bool originalCulling = true;
};

struct GroundView {
    const Landscape* landscape = nullptr;
    double heading = 0;           // rotation of the airplane about the vertical axis, radians
    // ASSUMPTION: the airplane stands on wheels and tail skid (ps_004): the nose is raised until the first point behind
    // the lowest point touches the ground.
    bool restOnTail = true;
    double distance = 3;          // camera in front of the model center (horizontally), in model radii
    double side = 0;              // camera shifted sideways, in model radii
    double height = 0.5;          // eye height above the ground, in model radii
    double pitch = 0.1;           // view downward, radians
    std::optional<Vec3> eye;      // cockpit view: eye point in the model instead of distance, side and height
    double focal = 320;           // focal length in pixels of the 320x200 grid
    double centerX = 160, centerY = 100; // projection center in the 320x200 grid
    Vec3 sun{-0.4, -0.5, -1};     // direction of the light (downward), fixed in the world, the airplane turns
    std::uint8_t shadowColor = 64;
    std::size_t detail = 99;      // larger than available = finest level
    std::array<int, 3> state{0, 0, 0};
    std::array<std::uint8_t, 6> zoneColors = kZonePlaceholder;
    double pixelAspect = 1.2;
    const TrueColor* color = nullptr; // true color, otherwise only color numbers
    // Refined model (render/mesh.h): replaces the detail level for drawing and for the shadow; ground height and tilt
    // still come from the original model.
    const Mesh* mesh = nullptr;
    // Textured model (render/textured.h): takes precedence over mesh and stands on its own wheels and its own tail
    // skid. index belongs to it and matches the palette of the scene.
    const TexturedMesh* textured = nullptr;
    const ColorMatch* index = nullptr;
    int rowFrom = 0, rowTo = 1 << 30; // draw only these rows of the output (see renderGroundSceneParallel)
};

// Cockpit view (our addition): view from the pilot's seat, measured in the airplane. yaw positive = to the left, pitch
// positive = up (radians), focal in pixels of the 320x200 grid.
struct CockpitLook {
    double yaw = 0, pitch = 0, focal = 160;
};
// The scene for it. outside: outside view in which the same airplane stands (rotation, light, landscape); land takes
// the camera of the landscape and has to exist as long as the result. The head stays upright: when looking sideways the
// horizon is level and the airplane standing on its tail skid is slanted. ASSUMPTION: 1 model unit = 1 unit of the
// landscape (camera distance and height of airplane and landscape agree within 7 % in the outside view); the airplane
// stands at the pivot of the landscape.
GroundView cockpitView(const TexturedMesh& t, const Model& m, const CockpitLook& look, const GroundView& outside, Landscape& land);

// Sky in bands of 4 rows and plain ground, color numbers of the original (rows rows in the 320x200 grid).
void paintBands(Framebuffer& fb, int horizon, int rows);
// Row of the horizon in the 320x200 grid (infinitely distant points of the ground).
double horizonRow(const GroundView& v);
void renderGroundScene(Framebuffer& fb, const Model& m, const GroundView& v);
// The same image, split into horizontal strips across several threads (cockpit view: the whole image is close).
void renderGroundSceneParallel(Framebuffer& fb, const Model& m, const GroundView& v);
// True color: sky as a continuous gradient through the colors 63 (horizon) to 48, ground by distance from 125 to 119
// and into the haze. Rows 0 to rows-1 of tc.out.
void paintSkyAndGround(const TrueColor& tc, const GroundView& v, int rows);

} // namespace rb
