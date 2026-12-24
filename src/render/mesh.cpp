#include "render/mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <tuple>

namespace rb {

namespace {

constexpr double kPi = 3.14159265358979323846;

// ASSUMPTION (freely chosen by eye): cross section of the fuselage as a superellipse |x/w|^n + |z/h|^n = 1, roundness
// n, corners per ring, largest distance between the rings; airfoil NACA 4 digit.
constexpr double kRoundness = 2.4;
constexpr int kRing = 24;
constexpr double kStationStep = 8;
constexpr double kSmoothing = 18;  // half the window width, smooths the fuselage along its length
constexpr int kChord = 10;          // airfoil points per side
constexpr double kSpanStep = 10;
constexpr double kWingThickness = 0.09, kWingCamber = 0.035, kCamberAt = 0.4;
constexpr double kTailThickness = 0.07;
constexpr double kDecalLift = 0.5, kDecalEdge = 5;
// Wheels, propeller and bracing wires (ASSUMPTION, freely chosen): tire as a torus with 22 % of the radius, wheel disc
// slightly domed; the tire is dark gray (67) because the black of the original (192) shows no roundness in true color.
// Two-blade propeller made of wood (color 40), largest blade chord 13 % of the radius, pitch angle 20 degrees at three
// quarters of the radius, blade 55 degrees off the vertical (enough distance to the ground). Bracing wires in color 65,
// always 1 pixel wide.
constexpr double kTireTube = 0.22;
constexpr std::uint8_t kTireColor = 67, kWoodColor = 40, kWireColor = 65;
// Struts (ASSUMPTION): streamlined section 7 units deep, 35 % of that thick, leading edge in the direction of flight.
constexpr double kStrutChord = 7, kStrutThickness = 0.35;
constexpr double kNarrowChord = 12; // narrower flat faces are struts (section as above)
constexpr double kBladeChord = 0.13, kBladePitch = 20 * kPi / 180, kBladeAngle = 55 * kPi / 180;

// Templates (three-view drawings in referenz/flugzeuge/<MODEL>/): size and position stay as in the game, the shapes
// come from the drawing.

// Fuselage section as a rectangle (half width, upper and lower edge as in the original) with elliptically rounded upper
// and lower corners; semi-axes as shares of the half width (top 1 / 1 = semicircle, all 0 = box). Linear between the
// stations.
struct CrossSection {
    double y, topX, topZ, botX, botZ;
};
// Halberstadt D. II (HALBD2), three-view drawing (December 22, 2026). Scale: tip of the nose (y 86) to the trailing
// edge of the rudder (y -358) 2305 pixels, 0.193 units per pixel; this puts A-A at y 78, B-B at -92, C-C at -230 and
// the end of the stringers on the back (side view) at -208. A-A measured: at the top half an ellipse across the whole
// width, 0.6 half widths high; at the bottom quarter circles with 0.45 half widths. B-B: semicircle at the top (0.9
// half widths high), sharp corners at the bottom. C-C: rectangle with sharp corners. ASSUMPTION: shape A-A from the
// nose to the cockpit (overlying face of the original, y 3..-50), along the cockpit linear to B-B; from B-B to the end
// of the stringers linear to the box.
constexpr CrossSection kHalbD2Sections[] = {
    {86, 1, 0.6, 0.45, 0.45}, {3, 1, 0.6, 0.45, 0.45}, {-50, 1, 0.9, 0, 0}, {-92, 1, 0.9, 0, 0}, {-208, 0, 0, 0, 0}};

// Inline engine at the top of the nose (coarse): above the edge of the fuselage stand the cylinders (separate, wider at
// the bottom than at the top, so the sides are slanted), above them a continuous band of cylinder heads; from it one
// stub per cylinder leads up into the collector. At the front the collector bends straight down into the fuselage, it
// rises toward the rear and carries the flat chimney, which rises up and outward. Lengths in units of the game, heights
// absolute.
struct InlineEngine {
    int cylinders;
    double yFront, yBack, cylLength;           // row of cylinders lengthwise, length of one cylinder
    double halfBottom, halfTop, cylTop;        // half width at the bottom (edge of the fuselage) and at the top, upper
                                               // edge
    double core;                               // core between the cylinders, share of the width
    double headFront, headTop;                 // band of heads: front end at headFront, from cylTop to headTop
    double stubR, x, pipeR;                    // stubs, collector: sideways position and radius
    double bendY, frontY, frontZ, rearY, rearZ; // downpipe at the front at bendY; axis through (frontY, frontZ),
                                                // (rearY, rearZ)
    double stackYFront, stackYBack, stackTopYFront, stackTopYBack, stackTopZ, stackTopX, stackThick;
    std::uint8_t cylinderColor, headColor, exhaustColor;
    double zAt(double y) const { return frontZ + (y - frontY) * (rearZ - frontZ) / (rearY - frontY); }
};
// Halberstadt D. II (Mercedes D. II, six cylinders), side, top and front view of the drawing, 0.193 units per pixel,
// heights additionally times 0.88 (height of the upper wing: game z 50, drawing 57 units above the propeller axis).
// Cylinders in the top view from 45 to 225 pixels behind the tip of the nose (y 77.3..42.6), each 0.83 of the spacing
// long; in the side view they stand from the edge of the fuselage up to 149 pixels above the axis (z 25.3), above them
// the band of heads up to 169 pixels (z 28.7), its front end 24 pixels behind the tip of the nose (y 81.4). Front view:
// block 98 pixels wide (half width 8.5 to 10.4, ASSUMPTION: centered with half width 8 at the edge of the fuselage and
// 6 at the top, the slanted sides of the drawing); the ribs to its left (carburetor?) are missing. Collector in the
// side view: center 200 pixels above the axis 24 pixels behind the tip of the nose (y 81.4, z 33.8), 224 pixels above
// the axis 160 pixels behind it (y 55.1, z 37.9), about 15 pixels thick (radius 1.4); downpipe 9 pixels behind the tip
// of the nose (y 84.3); stubs about 12 pixels wide (radius 1.1). Chimney: at the bottom as long as in the side view
// (120 pixels, 23 units), at the top 50 pixels (10), upper edge 410 pixels above the axis (z 70), in the front view 75
// pixels to the right of the center (x 14.5) and 30 pixels thick (5.8). In the drawing it stands in front of the
// leading edge of the upper wing; placed lengthwise relative to that edge (leading edge in the game y 50, in the
// drawing y 40.6: 9.4 forward). ASSUMPTION: collector and stubs at x 3.5, stubs straight instead of bent, collector to
// the last stub at the rear; colors from the gray gradient of the palette: cylinders 77, band of heads 74, exhaust 67;
// cylinders sunk 1 unit below the lowest spot of the fuselage under them; between the cylinders a core with 75 % of the
// width (gaps 1 unit wide, 2 deep).
constexpr InlineEngine kMercedesD2{6,   77.3, 42.6, 4.8,  8,    6,    25.3, 0.75, 81.4, 28.7, 1.1, 3.5, 1.4,
                                  84.3, 81.4, 33.8, 55.1, 37.9, 73.4, 50.4, 61.4, 52.4, 70,  14.5, 5.8, 77, 74, 67};

// Attached parts after the drawing (coarse): box with lower and upper edge at both ends (front y1, rear y0); lower edge
// kDownToFuselage: to 1 unit below the surface of the fuselage. Half width hwTop at the top (0: as at the bottom). Pipe
// straight from a to b.
constexpr double kDownToFuselage = -1e4;
// Field on a wing (radiator inside the wing): rectangle x0..x1, y0..y1 in the plane z of the original face, laid onto
// the upper and lower side of the airfoil.
struct WingField {
    double x0, x1, y0, y1, z;
    std::uint8_t color;
};
struct AttachedBox {
    double xc, hw, y0, y1, zb0, zb1, zt0, zt1, hwTop;
    std::uint8_t color;
};
struct AttachedPipe {
    double x0, y0, z0, x1, y1, z1, r;
    std::uint8_t color;
};

struct Template {
    const char* name;
    // Airfoil as a NACA 4 digit approximation of the drawn section: thickness, camber, position of the largest camber
    // (shares of the chord).
    double wingThickness, wingCamber, camberAt;
    double tailThickness;
    // Fuselage: round cross section (circle, flat at the bottom) to y = roundTo, then linear to the box of the
    // original, from y = boxFrom on fully box.
    double roundTo, boxFrom;
    int mgPart; // part of the original that shows the machine gun (-1: none)
    // Propeller without spinner: distance of the blade center in front of the fuselage after the drawing (0: like the
    // arc strokes of the original).
    double propAhead;
    // Outline of the tail: corners rounded up to 45 % of the shorter edge, at most cornerCap units.
    double cornerCap;
    // Fuselage as a sequence of cross sections (instead of roundTo/boxFrom); shaded flat behind flatBelow.
    const CrossSection* sections = nullptr;
    std::size_t sectionCount = 0;
    double flatBelow = 0;
    // Hub after the drawing (hubRadius > 0): cylinder from the fuselage to hubFront in front of the blade center, the
    // nut in front of it; otherwise shaft and hub after kShaft/kHub... .
    double hubRadius = 0, hubFront = 0, nutRadius = 0, nutLength = 0;
    const InlineEngine* motor = nullptr;
    // Machine gun without a part in the original (mgPart -1): sideways position, rear end and length after the drawing
    // (mgLength > 0), shapes as on the Eindecker (kMg...), color mgColor. mgDia > 0: diameter of the cooling jacket
    // after the drawing instead of kMgJacketDia; mgBracket > 0: at the front a bracket running horizontally from the
    // jacket to the engine block, up to this distance from the center.
    double mgX = 0, mgYBack = 0, mgLength = 0, mgDia = 0, mgBracket = 0;
    std::uint8_t mgColor = 0;
    // mgTwin: second gun mirrored at -mgX; mgZ != 0: center of the jacket after the drawing instead of on the fuselage;
    // mgJacket > 0: share of the jacket in the length instead of kMgJacket.
    bool mgTwin = false;
    double mgZ = 0, mgJacket = 0;
    // Spinner as a point r ~ (distance from the tip)^spinnerPower (0: half ellipsoid to the ring of the original; < 0:
    // blunt half ellipsoid to the tip of the original)
    double spinnerPower = 0;
    const AttachedBox* boxes = nullptr;
    std::size_t boxCount = 0;
    const AttachedPipe* pipes = nullptr;
    std::size_t pipeCount = 0;
    // spinnerBase > 0: base ring of the spinner as a share of the front fuselage ring; in between the ring of the
    // cowling stays as the front face.
    double spinnerBase = 0;
    const WingField* fields = nullptr;
    std::size_t fieldCount = 0;
};
// Fokker Eindecker (FOKE3), three-view drawing (December 21, 2026): airfoil D-D measured: thickness 5.2 % at 25-40 %,
// camber 4 % at 40 %, lower side almost straight (deviation of the NACA approximation at most 0.6 % of the chord, only
// at the nose). Section A-A behind the cowling: circle, flat at the bottom 0.45 radii below the center (0.9 radii wide
// there); the cowling has the same shape in the front view. B-B rectangle, C-C flat rectangle: there the section of the
// original applies. Tail drawn as a flat steel tube frame with fabric. ASSUMPTION: thickness 3 % of the chord. Round to
// the end of the sheet metal (side view, y = -30). ASSUMPTION: transition to the box up to y = -94, where the slanted
// upper edge ends in the original. Machine gun (coarse): ASSUMPTION that part 12 of the original is the gun (dark strip
// in color 69 on top of the fuselage, y 28..-31, x -3..0; the drawing shows the gun at this spot). Length and position
// from the strip, shapes from the drawing (see kMg...). Propeller (our choice: shorter shaft, after the side view):
// blade center 33.5 pixels in front of the cowling, at 0.19 units per pixel (mean of the total length from cowling to
// rudder and the length of the gun) 6.4 units. Deviation from the game, whose arc strokes lie 7..10 units in front of
// the cowling. Halberstadt D. II, continued (see kHalbD2Sections): airfoil D-D measured: thickness 4.3 % at 20-30 %,
// camber 4.3 % at 40 %. Tail flat (steel tube). ASSUMPTION: thickness 3 % as on the Eindecker. Corners of the
// horizontal tail rounded with a radius of about 30 pixels in the top view: at most 6 units. Propeller: blade center 42
// pixels in front of the tip of the nose, 8.1 units (the arc strokes of the game lie at the tip of the nose). Hub:
// cylinder from the tip of the nose to 55 pixels in front of it (10.6 units, so 2.5 in front of the blade center), 57
// pixels high (radius 5.5); in front of it the nut, 33 pixels high (radius 3.2) and 14 pixels long (2.7). Albatros D.
// II, three-view drawing (December 21, 2026, referenz/flugzeuge/ALBA_D2/): side view from the tip of the spinner (game
// y 117) to the trailing edge of the rudder (y -340) 2245 pixels, 0.2036 units per pixel; heights without correction
// (upper wing: drawing z 60, game 65; front of the cowling: drawing z 30.5 like the upper edge of the fuselage in the
// game). Sections measured (half widths): A-A (y 93) circle; B-B (y -96) half an ellipse 0.9 high at the top, straight
// sides, flat arc 0.4 high at the bottom; C-C (y -227) the same. ASSUMPTION: linear in between, circle in front of A-A,
// behind C-C as C-C; smooth shading everywhere.
constexpr CrossSection kAlbaD2Sections[] = {{90, 1, 1, 1, 1}, {-96, 1, 0.9, 1, 0.4}, {-227, 1, 0.9, 1, 0.4}};
// Attached parts of the Albatros D. II (coarse, shapes and positions from the drawing). Sideways positions (x) from the
// front and top view are stretched with kAlbaD2Widen: the fuselage is +-30.5 wide in the drawing and +-36 in the game
// (heights and lengths match without correction). ASSUMPTION: everything on the fuselage gets wider with it. Engine
// between the guns: top view cylinder heads y 84.4..34.5 in the center; as a block x +-6 from the fuselage to z 44.5
// (lower edge of the tank), color 77. Tank above the engine (side view: roof from z 47.5 at y 90 via 55.2 at y 59.5 to
// 50 at y 33 on a line z 44.5, cap to z 59 at y 60.2..55.5; the front view, measured again because a wide block would
// take away the pilot's view, shows only a narrow structure, edges x -3.7 and 2.0 with the center line at -0.6, so x
// +-2.85 between z 46 and 54; the 11 units of the first measurement included the arc of the engine below it).
// ASSUMPTION: water tank, color 74; cap x +-1.8. The thin vertical pipe to port next to it is missing. Radiators on
// both sides of the fuselage (front view hatched x 29.5..44.8, z -8..20.4, inside flush with the side of the fuselage;
// side view y -7.6..14.8, z -6.1..20.4). ASSUMPTION: color 70. Exhaust to starboard (top view: stubs bend outward from
// the cylinders to 75 pixels beside the center, x 15; front view: pipe horizontal at z 33 to x 25, then down to x 49, z
// 26 there, about 27 pixels thick). ASSUMPTION: collector lengthwise at x 14, z 33 (radius 2.2) from y 84 to 28, six
// straight stubs (radius 1.1) from the engine at the height of the cylinders, outlet at y 28 (below the leading edge of
// the upper wing, hidden in the top view) toward the outside (radius 2.7), color 67.
constexpr double kAlbaD2Widen = 36 / 30.5;
constexpr double kAlbaD2Radiator = (29.5 + 44.8) / 2 * kAlbaD2Widen, kAlbaD2RadiatorB = (44.8 - 29.5) / 2 * kAlbaD2Widen;
constexpr AttachedBox kAlbaD2Boxes[] = {
    {0, 6 * kAlbaD2Widen, 33, 88, kDownToFuselage, kDownToFuselage, 44.5, 44.5, 0, 77},
    {0, 2.85 * kAlbaD2Widen, 59.5, 88, 44.5, 44.5, 55.2, 48, 0, 74},
    {0, 2.85 * kAlbaD2Widen, 33, 59.5, 44.5, 44.5, 50, 55.2, 0, 74},
    {0, 1.8 * kAlbaD2Widen, 55.5, 60.2, 54, 54, 59, 59, 0, 74},
    {kAlbaD2Radiator, kAlbaD2RadiatorB, -7.6, 14.8, -6.1, -6.1, 20.4, 20.4, 0, 70},
    {-kAlbaD2Radiator, kAlbaD2RadiatorB, -7.6, 14.8, -6.1, -6.1, 20.4, 20.4, 0, 70},
};
constexpr double kAlbaD2Collector = 14 * kAlbaD2Widen, kAlbaD2Stubs = 5 * kAlbaD2Widen;
constexpr AttachedPipe kAlbaD2Pipes[] = {
    {kAlbaD2Collector, 84, 33, kAlbaD2Collector, 28, 33, 2.2, 67},
    {kAlbaD2Collector, 28, 33, 25 * kAlbaD2Widen, 28, 33, 2.7, 67},
    {25 * kAlbaD2Widen, 28, 33, 49 * kAlbaD2Widen, 28, 26, 2.7, 67},
    {kAlbaD2Stubs, 80.2, 33, kAlbaD2Collector, 80.2, 33, 1.1, 67},
    {kAlbaD2Stubs, 71.9, 33, kAlbaD2Collector, 71.9, 33, 1.1, 67},
    {kAlbaD2Stubs, 63.6, 33, kAlbaD2Collector, 63.6, 33, 1.1, 67},
    {kAlbaD2Stubs, 55.4, 33, kAlbaD2Collector, 55.4, 33, 1.1, 67},
    {kAlbaD2Stubs, 47.1, 33, kAlbaD2Collector, 47.1, 33, 1.1, 67},
    {kAlbaD2Stubs, 38.7, 33, kAlbaD2Collector, 38.7, 33, 1.1, 67},
};
// Albatros D. III, three-view drawing (December 21, 2026, referenz/flugzeuge/ALBA_D3/, 973 x 1024 pixels): side view
// from the tip of the spinner to the trailing edge of the rudder 450 pixels; heights 1.0156 units per pixel above the
// axis (center of the spinner z 3; distance between the wings in the front view 94 pixels, 95 in the game). The spinner
// of the drawing is 18 long, that of the game 27: lengths are therefore stretched from the front edge of the cowling
// (drawing y 99, game 90) to the trailing edge of the rudder (-340) (y = -340 + (y_drawing + 340) * 0.9795). Sideways
// positions times 36/31 = 1.16 (fuselage +-31 in the front view, +-36 in the game), ASSUMPTION as for the D. II.
// Sections at the seven marks (half widths): circle at y 72 (open at the top for the engine); 14 ellipse 0.73 high at
// the top, straight sides, arc 0.35 at the bottom; -49 top 0.9, bottom 0.3; -99 top 0.95, bottom 0.55; -166 top 0.8,
// bottom 0.55; -233 top 0.7, bottom 0.4 (the seventh section is the tail skid with fins). ASSUMPTION: linear in
// between, circle at the front, like the last one at the rear. No airfoil section drawn: ASSUMPTION airfoil as D. II
// (4.5 % thick, 4.7 % camber at 40 %). Front view: spinner radius 21 inside the ring of the cowling up to 25.5 (base
// ring 0.82 of the fuselage ring), no radiators on the fuselage; side view: spinner blunt, half an ellipse (measured
// 0.39 / 0.5 / 0.73 / 0.96 of the base radius at 6 / 17 / 28 / 44 % of the length behind the tip; ellipse 0.33 / 0.55 /
// 0.69 / 0.83). Length as in the game (y 90 to 117). Two guns: front view balls at x +-11.4 (stretched 13.2), side view
// jacket with slots z 39.5..46.1 (center 42.8) from y 85.5 to 19.1. ASSUMPTION: jacket 79 % of the length as on the D.
// II, so 84 long, rear end at y 1.5; 5.5 thick. Engine: top view six cylinder heads y 25.6..81.1 in the center;
// ASSUMPTION block x +-5 (stretched 5.8) from the fuselage to z 41, on it the band of heads x +-3.5 to z 43.5 (side
// view rocker arms z 40..43.5). Exhaust to starboard (top view stubs to a collector next to the engine, front view pipe
// horizontal at z 30..35 to x 25, then outward to x 49.5 at z 29). ASSUMPTION as D. II: collector at x 18 (stretched
// 20.9), z 33 from y 81 to 24, six straight stubs, outlet at y 24 (top view: rear end of the collector y 23) with a
// bend at x 29 to x 57.4, z 27; color 67. Water pipe (side view slanted from y 70.4 / z 44.8 to the lower side of the
// upper wing at y 18.8 / z 63.4; front view vertical in the center), radius 1.2 (ASSUMPTION), color 67. Radiator in the
// upper wing (top view black rectangle to starboard x 19.3..45.7, stretched 22.4..53; 17.5 % to 55.7 % of the chord
// behind the leading edge, in the game y 31..-14.8), color 65. The filler neck in front of it (front view 10 high above
// the wing) is missing: it would rise 12 units above the highest spot of the original (z 65), and the extent of the
// game shall stay.
constexpr CrossSection kAlbaD3Sections[] = {{72.4, 1, 1, 1, 1},      {14.0, 1, 0.73, 1, 0.35}, {-49.4, 1, 0.9, 1, 0.3},
                                           {-98.5, 1, 0.95, 1, 0.55}, {-166, 1, 0.8, 1, 0.55}, {-232.7, 1, 0.7, 1, 0.4}};
constexpr double kAlbaD3Widen = 36 / 31.0;
constexpr AttachedBox kAlbaD3Boxes[] = {
    {0, 5 * kAlbaD3Widen, 25.6, 81.1, kDownToFuselage, kDownToFuselage, 41, 41, 0, 77},
    {0, 3.5 * kAlbaD3Widen, 25.6, 81.1, 41, 41, 43.5, 43.5, 0, 74},
};
constexpr double kAlbaD3Collector = 18 * kAlbaD3Widen, kAlbaD3Stubs = 5 * kAlbaD3Widen;
constexpr AttachedPipe kAlbaD3Pipes[] = {
    {kAlbaD3Collector, 81, 33, kAlbaD3Collector, 24, 33, 2.2, 67},
    {kAlbaD3Collector, 24, 33, 25 * kAlbaD3Widen, 24, 33, 2.7, 67},
    {25 * kAlbaD3Widen, 24, 33, 49.5 * kAlbaD3Widen, 24, 27, 2.7, 67},
    {kAlbaD3Stubs, 76.5, 33, kAlbaD3Collector, 76.5, 33, 1.1, 67},
    {kAlbaD3Stubs, 67.2, 33, kAlbaD3Collector, 67.2, 33, 1.1, 67},
    {kAlbaD3Stubs, 58.0, 33, kAlbaD3Collector, 58.0, 33, 1.1, 67},
    {kAlbaD3Stubs, 48.7, 33, kAlbaD3Collector, 48.7, 33, 1.1, 67},
    {kAlbaD3Stubs, 39.5, 33, kAlbaD3Collector, 39.5, 33, 1.1, 67},
    {kAlbaD3Stubs, 30.2, 33, kAlbaD3Collector, 30.2, 33, 1.1, 67},
    {0, 70.4, 44.8, 0, 18.8, 63.4, 1.2, 67},
};
constexpr WingField kAlbaD3Fields[] = {{19.3 * kAlbaD3Widen, 45.7 * kAlbaD3Widen, -14.8, 31, 65, 65}};
constexpr Template kTemplates[] = {
    {"FOKE3", 0.052, 0.04, 0.4, 0.03, -30, -94, 12, 6.4, 1e9},
    {"HALBD2", 0.043, 0.043, 0.4, 0.03, 0, 0, -1, 8.1, 6, kHalbD2Sections, std::size(kHalbD2Sections), -208, 5.5, 2.5, 3.2, 2.7, &kMercedesD2,
     15.8, 10.7, 64.3, 3.9, 5, 69},
    // Albatros D. II: airfoil D-D 4.5 % thick, 4.7 % camber at 40 %; tail flat (ASSUMPTION 3 %), round (corners up to
    // 45 % of the shorter edge); spinner pointed (r ~ distance^0.48); front view: spinner radius 21, around it the ring
    // of the cowling up to 26 (base ring 0.81 of the front fuselage ring); two guns (front view: muzzles x +-10.6, z
    // 40.7; side view: jacket with slots z 38..44.5 from y 87.5 to 33.7). ASSUMPTION: gun 68 units long (LMG 08/15, 1.1
    // m at 62 units per meter after the length of the fuselage), rear end at y 19.5, jacket 79 % of the length, 5.5
    // thick.
    {"ALBA_D2", 0.045, 0.047, 0.4, 0.03, 0, 0, -1, 0, 1e9, kAlbaD2Sections, std::size(kAlbaD2Sections), -1e4, 0, 0, 0, 0, nullptr,
     10.6 * kAlbaD2Widen, 19.5, 68, 5.5, 0, 69, true, 41, 0.79, 0.48, kAlbaD2Boxes, std::size(kAlbaD2Boxes), kAlbaD2Pipes,
     std::size(kAlbaD2Pipes), 21.0 / 26},
    {"ALBA_D3", 0.045, 0.047, 0.4, 0.03, 0, 0, -1, 0, 1e9, kAlbaD3Sections, std::size(kAlbaD3Sections), -1e4, 0, 0, 0, 0, nullptr,
     11.4 * kAlbaD3Widen, 1.5, 84, 5.5, 0, 69, true, 42.8, 0.79, -1, kAlbaD3Boxes, std::size(kAlbaD3Boxes), kAlbaD3Pipes,
     std::size(kAlbaD3Pipes), 21.0 / 25.5, kAlbaD3Fields, std::size(kAlbaD3Fields)}};
// Machine gun after the side and top view of the Eindecker, as shares of the length of the original strip: at the front
// the cooling jacket (60 %, diameter 11 %), behind it the receiver (40 %, 8 % high, 8 % wide), at the very front the
// muzzle sticks out by 6 % (diameter 3 %). ASSUMPTION: receiver sunk 1 unit into the fuselage.
constexpr double kMgJacket = 0.60, kMgJacketDia = 0.11, kMgBoxHeight = 0.08, kMgBoxWidth = 0.08;
constexpr double kMgMuzzle = 0.06, kMgMuzzleDia = 0.03;
// Propeller shaft without spinner (our choice): shaft from the fuselage to the hub, hub with a nut at the front.
// ASSUMPTION (freely chosen): shaft radius 3 % and hub radius 12 % of the propeller radius, hub 8 % long, nut half as
// thick and 5 % long; metal color 65 like the bracing wires.
constexpr double kShaft = 0.03, kHubRadius = 0.12, kHubLength = 0.08, kNutLength = 0.05;
constexpr std::uint8_t kMetalColor = 65;
constexpr double kBraceTube = 1.4; // tail struts of the Halberstadt (drawing: 15 pixels, 0.193 units per pixel)
constexpr double kCutDepth = 0.436; // A-A: circle to 0.436 radii below the center (width 0.9 radii)

const Template* templateOf(const std::string& name) {
    for (const Template& v : kTemplates)
        if (name == v.name) return &v;
    return nullptr;
}

Vec3 pointOf(const Part& p, std::size_t i) {
    const Point3& q = p.points.at(i);
    return {double(q.x), double(q.y), double(q.z)};
}

Vec3 newell(const std::vector<Vec3>& pts) {
    Vec3 n;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Vec3 a = pts[i], b = pts[(i + 1) % pts.size()];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    return n;
}

double spow(double v, double e) { return v < 0 ? -std::pow(-v, e) : std::pow(v, e); }

struct Builder {
    Mesh m;
    std::function<bool(Vec3)> flatAt; // set: grid shades faces with this center flat

    std::uint32_t add(Vec3 p) {
        m.pos.push_back(p);
        m.nrm.push_back({});
        return static_cast<std::uint32_t>(m.pos.size() - 1);
    }

    // Face oriented toward hint; smooth: the normal counts for the corners.
    void face(std::vector<std::uint32_t> v, Vec3 hint, const MeshFace& style, bool smooth) {
        std::vector<Vec3> pts;
        for (auto i : v) pts.push_back(m.pos[i]);
        Vec3 n = newell(pts);
        if (dot(n, hint) < 0) {
            std::reverse(v.begin(), v.end());
            n = -n;
        }
        MeshFace f = style;
        f.v = std::move(v);
        f.facing = normalized(n);
        f.smooth = smooth;
        if (smooth)
            for (auto i : f.v) m.nrm[i] = m.nrm[i] + n; // weighted by area
        m.faces.push_back(std::move(f));
    }

    // Quads between neighboring rows and columns of a grid of corners.
    template <class Hint, class Style>
    void grid(const std::vector<std::vector<std::uint32_t>>& g, bool wrap, Hint hint, Style style) {
        for (std::size_t r = 0; r + 1 < g.size(); ++r) {
            const std::size_t cols = g[r].size();
            for (std::size_t c = 0; c < (wrap ? cols : cols - 1); ++c) {
                const std::size_t c1 = (c + 1) % cols;
                std::vector<std::uint32_t> v{g[r][c], g[r][c1], g[r + 1][c1], g[r + 1][c]};
                Vec3 centre;
                for (auto i : v) centre = centre + m.pos[i] * 0.25;
                const bool smooth = !flatAt || !flatAt(centre);
                face(std::move(v), hint(centre, r, c), style(centre), smooth);
            }
        }
    }

    Mesh finish() {
        for (auto& n : m.nrm) n = normalized(n);
        return std::move(m);
    }
};

// --- Fuselage ------------------------------------------------------------------------------------

using Point2 = std::pair<double, double>; // x, z of a fuselage section

struct Station {
    double y = 0, w = 0, top = 0, bot = 0;
    // Box fuselage: outline of the section as a ring (x, z), the same number of corners at every station, corner k in
    // direction 2*pi*k/n from the axis (0, zc), 0 = up, then to the right. Empty = superellipse.
    std::vector<Point2> ring;
    double zc() const { return (top + bot) / 2; }
    double hz() const { return (top - bot) / 2; }
};

// Course along the length: stations in descending y (nose first), linear in between.
struct Profile {
    std::vector<Station> st;
    Station at(double y) const {
        if (y >= st.front().y) return st.front();
        if (y <= st.back().y) return st.back();
        for (std::size_t i = 0; i + 1 < st.size(); ++i)
            if (y <= st[i].y && y >= st[i + 1].y) {
                const Station &a = st[i], &b = st[i + 1];
                const double t = a.y == b.y ? 0 : (a.y - y) / (a.y - b.y);
                Station s{y, a.w + t * (b.w - a.w), a.top + t * (b.top - a.top), a.bot + t * (b.bot - a.bot), {}};
                if (a.ring.size() == b.ring.size())
                    for (std::size_t k = 0; k < a.ring.size(); ++k)
                        s.ring.push_back({a.ring[k].first + t * (b.ring[k].first - a.ring[k].first),
                                          a.ring[k].second + t * (b.ring[k].second - a.ring[k].second)});
                return s;
            }
        return st.back();
    }
};

Vec3 ringPoint(const Station& s, double theta) {
    return {s.w * spow(std::sin(theta), 2 / kRoundness), s.y, s.zc() + s.hz() * spow(std::cos(theta), 2 / kRoundness)};
}

// Distance from the point (cx, cz) in direction (dx, dz) (length 1) to the edge of the ring; -1 without a hit.
double rayRing(const std::vector<Point2>& ring, double cx, double cz, double dx, double dz) {
    double best = -1;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const auto [ax, az] = ring[i];
        const auto [bx, bz] = ring[(i + 1) % ring.size()];
        const double ex = bx - ax, ez = bz - az, den = dx * ez - dz * ex;
        if (std::abs(den) < 1e-12) continue;
        const double t = ((ax - cx) * ez - (az - cz) * ex) / den, u = ((ax - cx) * dz - (az - cz) * dx) / den;
        if (t >= 0 && u >= -1e-9 && u <= 1 + 1e-9 && t > best) best = t;
    }
    return best;
}

// Point of the new fuselage surface in the direction of the original point p, seen from the fuselage axis.
Vec3 onFuselage(const Profile& pr, Vec3 p, double lift) {
    const Station s = pr.at(p.y);
    const double dx = p.x, dz = p.z - s.zc();
    if (s.w < 0.5 || s.hz() < 0.5 || (std::abs(dx) < 1e-9 && std::abs(dz) < 1e-9)) return p;
    const Vec3 d = normalized({dx, 0, dz});
    if (!s.ring.empty()) {
        const double t = rayRing(s.ring, 0, s.zc(), d.x, d.z);
        if (t < 0) return p;
        return {d.x * (t + lift), p.y, s.zc() + d.z * (t + lift)};
    }
    const double r = std::pow(std::pow(std::abs(dx / s.w), kRoundness) + std::pow(std::abs(dz / s.hz()), kRoundness), -1 / kRoundness);
    return {dx * r + d.x * lift, p.y, s.zc() + dz * r + d.z * lift};
}

// Top of the fuselage above the spot x (straight from above); beside the fuselage its center height.
double hullTopAt(const Profile& pr, double x, double y) {
    const Station s = pr.at(y);
    if (s.ring.empty()) {
        const double u = std::abs(x) / std::max(s.w, 1e-9);
        if (u >= 1) return s.zc();
        return s.zc() + s.hz() * std::pow(1 - std::pow(u, kRoundness), 1 / kRoundness);
    }
    double z = -1e30;
    for (std::size_t i = 0; i < s.ring.size(); ++i) {
        const auto [ax, az] = s.ring[i];
        const auto [bx, bz] = s.ring[(i + 1) % s.ring.size()];
        if ((ax - x) * (bx - x) > 0 || ax == bx) continue;
        z = std::max(z, az + (bz - az) * (x - ax) / (bx - ax));
    }
    return z > -1e29 ? z : s.zc();
}

// Side wall of the fuselage at height z (side +1 right, -1 left).
Vec3 fuselageSide(const Profile& pr, double y, double z, double side) {
    const Station s = pr.at(y);
    if (!s.ring.empty()) {
        double x = 0;
        for (std::size_t i = 0; i < s.ring.size(); ++i) {
            const auto [ax, az] = s.ring[i];
            const auto [bx, bz] = s.ring[(i + 1) % s.ring.size()];
            if ((az - z) * (bz - z) > 0 || az == bz) continue;
            x = std::max(x, side * (ax + (bx - ax) * (z - az) / (bz - az)));
        }
        return {side * x, y, z};
    }
    const double dz = std::min(1.0, std::abs(z - s.zc()) / std::max(s.hz(), 1e-6));
    return {side * s.w * std::pow(1 - std::pow(dz, kRoundness), 1 / kRoundness), y, z};
}

// Ring of a superellipse (round cowling in front of a box fuselage), corners as in Station::ring.
std::vector<Point2> roundRing(const Station& s, int n) {
    std::vector<Point2> r;
    for (int k = 0; k < n; ++k) {
        const double th = 2 * kPi * k / n, sx = std::sin(th), cz = std::cos(th);
        double d = 0;
        if (s.w >= 0.5 && s.hz() >= 0.5)
            d = std::pow(std::pow(std::abs(sx / s.w), kRoundness) + std::pow(std::abs(cz / s.hz()), kRoundness), -1 / kRoundness);
        r.push_back({sx * d, s.zc() + cz * d});
    }
    return r;
}

// Ring after section A-A of the Eindecker: circle with radius w, flush with top at the top; below the center it
// continues down to kCutDepth radii, below that vertical (ASSUMPTION for taller sections), flat at bot at the bottom.
// Sampled like Station::ring.
std::vector<Point2> cutCircleRing(const Station& s, int n) {
    const double R = s.w, zm = s.top - R;
    if (R < 0.5 || s.top - s.bot < 1) return roundRing(s, n);
    std::vector<Point2> right; // right half from top to bottom
    constexpr int steps = 48;
    const double phiCut = std::acos(-kCutDepth);
    const double phiEnd = s.bot >= zm - kCutDepth * R ? std::acos(std::clamp((s.bot - zm) / R, -1.0, 1.0)) : phiCut;
    for (int k = 0; k <= steps; ++k) {
        const double phi = phiEnd * k / steps;
        right.push_back({R * std::sin(phi), zm + R * std::cos(phi)});
    }
    if (right.back().second > s.bot + 1e-9) right.push_back({right.back().first, s.bot});
    std::vector<Point2> outline = right;
    for (std::size_t i = right.size(); i-- > 1;) outline.push_back({-right[i].first, right[i].second});
    std::vector<Point2> r;
    for (int j = 0; j < n; ++j) {
        const double th = 2 * kPi * j / n, dx = std::sin(th), dz = std::cos(th);
        const double t = rayRing(outline, 0, s.zc(), dx, dz);
        if (t < 0) return roundRing(s, n);
        r.push_back({dx * t, s.zc() + dz * t});
    }
    return r;
}

// Ring of a rectangle with elliptically rounded corners (cross section), sampled like Station::ring.
std::vector<Point2> roundedRectRing(const Station& s, const CrossSection& q, int n) {
    const double w = s.w, h = s.top - s.bot;
    if (w < 0.5 || h < 1) return roundRing(s, n);
    double tx = std::min(q.topX * w, w), tz = q.topZ * w, bx = std::min(q.botX * w, w), bz = q.botZ * w;
    if (tz + bz > h) { // too high for the section: shrink both roundings alike
        const double k = h / (tz + bz);
        tz *= k, bz *= k;
    }
    std::vector<Point2> right; // right half from top to bottom
    constexpr int steps = 16;
    for (int k = 0; k <= steps; ++k) {
        const double phi = kPi / 2 * k / steps;
        right.push_back({w - tx + tx * std::sin(phi), s.top - tz + tz * std::cos(phi)});
    }
    for (int k = 0; k <= steps; ++k) {
        const double phi = kPi / 2 + kPi / 2 * k / steps;
        right.push_back({w - bx + bx * std::sin(phi), s.bot + bz + bz * std::cos(phi)});
    }
    std::vector<Point2> outline;
    if (right.front().first > 1e-9) outline.push_back({0, s.top});
    outline.insert(outline.end(), right.begin(), right.end());
    if (right.back().first > 1e-9) outline.push_back({0, s.bot});
    for (std::size_t i = outline.size(); i-- > 0;)
        if (outline[i].first > 1e-9) outline.push_back({-outline[i].first, outline[i].second});
    std::vector<Point2> r;
    for (int j = 0; j < n; ++j) {
        const double th = 2 * kPi * j / n, dx = std::sin(th), dz = std::cos(th);
        const double t = rayRing(outline, 0, s.zc(), dx, dz);
        if (t < 0) return roundRing(s, n);
        r.push_back({dx * t, s.zc() + dz * t});
    }
    return r;
}

CrossSection crossSectionAt(const CrossSection* q, std::size_t n, double y) {
    if (y >= q[0].y) return q[0];
    for (std::size_t i = 0; i + 1 < n; ++i)
        if (y >= q[i + 1].y) {
            const double t = (q[i].y - y) / (q[i].y - q[i + 1].y);
            auto mix = [&](double a, double b) { return a + t * (b - a); };
            return {y, mix(q[i].topX, q[i + 1].topX), mix(q[i].topZ, q[i + 1].topZ), mix(q[i].botX, q[i + 1].botX), mix(q[i].botZ, q[i + 1].botZ)};
        }
    return q[n - 1];
}

// Ring from the section of the original: convex hull of the section points (mirrored to both sides, the models are
// symmetric), sampled in n directions from (0, zc).
std::vector<Point2> polygonRing(std::vector<Point2> pts, double zc, int n) {
    const std::size_t m = pts.size();
    for (std::size_t i = 0; i < m; ++i) pts.push_back({-pts[i].first, pts[i].second});
    std::sort(pts.begin(), pts.end());
    pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
    if (pts.size() < 3) return {};
    auto cross = [](Point2 o, Point2 a, Point2 b) {
        return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first);
    };
    std::vector<Point2> h(2 * pts.size());
    std::size_t k = 0;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], pts[i]) <= 0) --k;
        h[k++] = pts[i];
    }
    for (std::size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross(h[k - 2], h[k - 1], pts[i - 1]) <= 0) --k;
        h[k++] = pts[i - 1];
    }
    h.resize(k - 1);
    if (h.size() < 3) return {};
    std::vector<Point2> r;
    for (int j = 0; j < n; ++j) {
        const double th = 2 * kPi * j / n, dx = std::sin(th), dz = std::cos(th);
        const double t = rayRing(h, 0, zc, dx, dz);
        if (t < 0) return {};
        r.push_back({dx * t, zc + dz * t});
    }
    return r;
}

bool insidePolygon2(const std::vector<std::pair<double, double>>& poly, double x, double y, double tol) {
    bool in = false;
    double best = 1e30;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const auto [xi, yi] = poly[i];
        const auto [xj, yj] = poly[j];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
        const double ex = xj - xi, ey = yj - yi, l2 = ex * ex + ey * ey;
        const double t = l2 > 0 ? std::clamp(((x - xi) * ex + (y - yi) * ey) / l2, 0.0, 1.0) : 0;
        best = std::min(best, std::hypot(x - xi - t * ex, y - yi - t * ey));
    }
    return in || best <= tol;
}

// Does x lie on the flat polygon (within tol)? Returns the distance to the plane or -1.
double onPolygon(const std::vector<Vec3>& poly, Vec3 x, double tol) {
    const Vec3 n = normalized(newell(poly));
    const double dist = std::abs(dot(n, x - poly[0]));
    // Project into the plane with the least distortion.
    const double ax = std::abs(n.x), ay = std::abs(n.y), az = std::abs(n.z);
    auto proj = [&](Vec3 p) {
        if (ax >= ay && ax >= az) return std::pair{p.y, p.z};
        if (ay >= az) return std::pair{p.x, p.z};
        return std::pair{p.x, p.y};
    };
    std::vector<std::pair<double, double>> q;
    for (const auto& p : poly) q.push_back(proj(p));
    const auto [px, py] = proj(x);
    return insidePolygon2(q, px, py, tol) ? dist : -1;
}

// Intersection of a ray with a flat polygon: t or -1.
double rayPolygon(const std::vector<Vec3>& poly, Vec3 a, Vec3 d) {
    const Vec3 n = normalized(newell(poly));
    const double den = dot(n, d);
    if (std::abs(den) < 1e-9) return -1;
    const double t = dot(n, poly[0] - a) / den;
    if (t <= 0) return -1;
    return onPolygon(poly, a + d * t, 0.5) >= 0 ? t : -1;
}

// Triangles of a convex polygon, finely subdivided (edge length at most edge).
std::vector<std::array<Vec3, 3>> subdivide(const std::vector<Vec3>& poly, double edge) {
    std::vector<std::array<Vec3, 3>> out;
    for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
        const Vec3 a = poly[0], b = poly[i], c = poly[i + 1];
        const double l = std::max({std::sqrt(dot(b - a, b - a)), std::sqrt(dot(c - b, c - b)), std::sqrt(dot(a - c, a - c))});
        const int n = std::clamp(static_cast<int>(std::ceil(l / edge)), 1, 40);
        auto p = [&](int u, int v) { return a + (b - a) * (double(u) / n) + (c - a) * (double(v) / n); };
        for (int u = 0; u < n; ++u)
            for (int v = 0; u + v < n; ++v) {
                out.push_back({p(u, v), p(u + 1, v), p(u, v + 1)});
                if (u + v + 1 < n) out.push_back({p(u + 1, v), p(u + 1, v + 1), p(u, v + 1)});
            }
    }
    return out;
}

// --- Wings and tail surfaces ---------------------------------------------------------------------

enum class Axis { X, Z }; // plane x = const (vertical tail) or z = const (wing, horizontal tail)

// Plane of a polygon: d = plane + tiltS * s + tiltY * y with d = z (axis Z, s = x) or d = x (axis X, s = z). Slightly
// tilted planes (up to 15 degrees, deviation at most 1 unit) count as well, such as the horizontal tail of the
// triplane.
struct Plane {
    Axis axis = Axis::Z;
    double plane = 0, tiltS = 0, tiltY = 0;
    bool operator<(const Plane& o) const { return std::tie(axis, plane, tiltS, tiltY) < std::tie(o.axis, o.plane, o.tiltS, o.tiltY); }
};

bool fitPlane(const std::vector<Vec3>& poly, Axis axis, Plane& out) {
    auto sd = [&](Vec3 p) { return axis == Axis::Z ? std::array<double, 3>{p.x, p.y, p.z} : std::array<double, 3>{p.z, p.y, p.x}; };
    bool same = true;
    for (const auto& p : poly) same = same && sd(p)[2] == sd(poly[0])[2];
    out = {axis, sd(poly[0])[2], 0, 0};
    if (same) return true;
    // least squares for d = a + b s + c y
    double m[3][4] = {};
    for (const auto& p : poly) {
        const auto [s, y, d] = sd(p);
        const double r[3] = {1, s, y};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) m[i][j] += r[i] * r[j];
            m[i][3] += r[i] * d;
        }
    }
    for (int c = 0; c < 3; ++c) { // Gauss with pivoting
        int piv = c;
        for (int r = c + 1; r < 3; ++r)
            if (std::abs(m[r][c]) > std::abs(m[piv][c])) piv = r;
        if (std::abs(m[piv][c]) < 1e-9) return false;
        for (int k = 0; k < 4; ++k) std::swap(m[c][k], m[piv][k]);
        for (int r = 0; r < 3; ++r) {
            if (r == c) continue;
            const double f = m[r][c] / m[c][c];
            for (int k = 0; k < 4; ++k) m[r][k] -= f * m[c][k];
        }
    }
    out.plane = m[0][3] / m[0][0];
    out.tiltS = m[1][3] / m[1][1];
    out.tiltY = m[2][3] / m[2][2];
    if (std::hypot(out.tiltS, out.tiltY) > std::tan(15 * kPi / 180)) return false;
    for (const auto& p : poly) {
        const auto [s, y, d] = sd(p);
        if (std::abs(out.plane + out.tiltS * s + out.tiltY * y - d) > 1) return false;
    }
    return true;
}

bool planeOf(const std::vector<Vec3>& poly, Plane& out) {
    if (poly.size() < 3) return false;
    bool sameX = true, sameZ = true;
    for (const auto& p : poly) {
        sameX = sameX && p.x == poly[0].x;
        sameZ = sameZ && p.z == poly[0].z;
    }
    if (sameZ) return fitPlane(poly, Axis::Z, out);
    if (sameX) return fitPlane(poly, Axis::X, out);
    return fitPlane(poly, Axis::Z, out) || fitPlane(poly, Axis::X, out);
}

struct Surface {
    Axis axis = Axis::Z;
    double plane = 0, tiltS = 0, tiltY = 0;
    std::vector<std::vector<std::pair<double, double>>> polys; // (span s, longitudinal axis y)
    MeshFace style;
    double thickness = kTailThickness, camber = 0, camberAt = kCamberAt;
    bool wing = false; // wing (otherwise tail or fairing)

    double smin() const {
        double v = 1e30;
        for (const auto& p : polys)
            for (const auto& q : p) v = std::min(v, q.first);
        return v;
    }
    double smax() const {
        double v = -1e30;
        for (const auto& p : polys)
            for (const auto& q : p) v = std::max(v, q.first);
        return v;
    }
    // Chord at s: front yhi, rear ylo. false if s lies outside.
    bool chord(double s, double& ylo, double& yhi) const {
        ylo = 1e30;
        yhi = -1e30;
        for (const auto& p : polys)
            for (std::size_t i = 0; i < p.size(); ++i) {
                const auto [s0, y0] = p[i];
                const auto [s1, y1] = p[(i + 1) % p.size()];
                if (s0 == s1) {
                    if (std::abs(s0 - s) < 1e-6) {
                        ylo = std::min({ylo, y0, y1});
                        yhi = std::max({yhi, y0, y1});
                    }
                    continue;
                }
                if ((s0 - s) * (s1 - s) > 0) continue;
                const double y = y0 + (y1 - y0) * (s - s0) / (s1 - s0);
                ylo = std::min(ylo, y);
                yhi = std::max(yhi, y);
            }
        return ylo <= yhi;
    }
    // u: 0 = leading edge, 1 = trailing edge; returned in chord lengths.
    static double halfThickness(double t, double u) {
        return 5 * t * (0.2969 * std::sqrt(u) - 0.1260 * u - 0.3516 * u * u + 0.2843 * u * u * u - 0.1036 * u * u * u * u);
    }
    // Camber line, lowered by half the camber: the airfoil lies centered around the original plane.
    double meanLine(double u) const {
        if (camber == 0) return 0;
        const double p = camberAt;
        const double m = u < p ? camber / (p * p) * (2 * p * u - u * u) : camber / ((1 - p) * (1 - p)) * (1 - 2 * p + 2 * p * u - u * u);
        return m - camber / 2;
    }
    double at(double s, double y) const { return plane + tiltS * s + tiltY * y; } // center plane
    Vec3 place(double s, double y, double d) const { return axis == Axis::Z ? Vec3{s, y, d} : Vec3{d, y, s}; }
    Vec3 normalDir() const { return axis == Axis::Z ? Vec3{0, 0, 1} : Vec3{1, 0, 0}; }
    Vec3 spanDir() const { return axis == Axis::Z ? Vec3{1, 0, 0} : Vec3{0, 0, 1}; }
    // Point on the upper side (side +1) or lower side (-1) above (s, y).
    Vec3 onSurface(double s, double y, int side, double lift) const {
        double ylo, yhi;
        if (!chord(s, ylo, yhi)) return place(s, y, at(s, y) + side * lift);
        const double c = std::max(yhi - ylo, 1e-6);
        const double u = std::clamp((yhi - y) / c, 0.0, 1.0);
        return place(s, y, at(s, y) + (meanLine(u) + side * halfThickness(thickness, u)) * c + side * lift);
    }
};

// Round the corners of an outline: quadratic Bezier curve between two points on the neighboring edges, each 45 % of the
// shorter edge (at most cap) away from the corner (so neighboring roundings do not touch). Corners with keep(i) stay
// sharp.
std::vector<std::pair<double, double>> roundCorners(const std::vector<std::pair<double, double>>& p,
                                                    const std::function<bool(std::size_t)>& keep, double cap) {
    constexpr int steps = 6;
    std::vector<std::pair<double, double>> out;
    const std::size_t n = p.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto [ax, ay] = p[(i + n - 1) % n];
        const auto [bx, by] = p[i];
        const auto [cx, cy] = p[(i + 1) % n];
        const double la = std::hypot(ax - bx, ay - by), lc = std::hypot(cx - bx, cy - by);
        if (keep(i) || la < 1e-6 || lc < 1e-6) {
            out.push_back(p[i]);
            continue;
        }
        const double t = std::min(0.45 * std::min(la, lc), cap);
        const double px = bx + (ax - bx) * t / la, py = by + (ay - by) * t / la;
        const double qx = bx + (cx - bx) * t / lc, qy = by + (cy - by) * t / lc;
        for (int k = 0; k <= steps; ++k) {
            const double u = double(k) / steps, w0 = (1 - u) * (1 - u), w1 = 2 * u * (1 - u), w2 = u * u;
            out.push_back({w0 * px + w1 * bx + w2 * qx, w0 * py + w1 * by + w2 * qy});
        }
    }
    return out;
}

// Unite polygons of a surface that share an edge into one outline (rudder of the Eindecker: a nonagon and a triangle).
std::vector<std::vector<std::pair<double, double>>> mergeShared(std::vector<std::vector<std::pair<double, double>>> polys) {
    auto same = [](std::pair<double, double> a, std::pair<double, double> c) { return std::hypot(a.first - c.first, a.second - c.second) < 0.5; };
    for (bool merged = true; merged;) {
        merged = false;
        for (std::size_t i = 0; i < polys.size() && !merged; ++i)
            for (std::size_t j = 0; j < polys.size() && !merged; ++j) {
                if (i == j) continue;
                const auto &P = polys[i], &Q = polys[j];
                const std::size_t n = P.size(), m = Q.size();
                for (std::size_t k = 0; k < n && !merged; ++k) {
                    const auto a = P[k], c = P[(k + 1) % n]; // edge a -> c of P
                    std::size_t qa = m, qc = m;
                    for (std::size_t t = 0; t < m; ++t) {
                        if (same(Q[t], a)) qa = t;
                        if (same(Q[t], c)) qc = t;
                    }
                    if (qa == m || qc == m) continue;
                    const bool forward = (qa + 1) % m == qc, backward = (qc + 1) % m == qa;
                    if (!forward && !backward) continue;
                    std::vector<std::pair<double, double>> out;
                    for (std::size_t t = 0; t < n; ++t) out.push_back(P[(k + 1 + t) % n]); // c ... a
                    // path in Q from a to c without the shared edge, without the ends
                    for (std::size_t t = 1; t + 1 < m; ++t) out.push_back(forward ? Q[(qa + m - t) % m] : Q[(qa + t) % m]);
                    polys[i] = std::move(out);
                    polys.erase(polys.begin() + static_cast<std::ptrdiff_t>(j));
                    merged = true;
                }
            }
    }
    return polys;
}

void buildSurface(Builder& b, const Surface& sf) {
    const double s0 = sf.smin(), s1 = sf.smax();
    if (s1 - s0 < 1) return;
    std::vector<double> ss;
    for (const auto& p : sf.polys)
        for (const auto& q : p) ss.push_back(q.first);
    std::sort(ss.begin(), ss.end());
    ss.erase(std::unique(ss.begin(), ss.end(), [](double a, double c) { return std::abs(a - c) < 0.01; }), ss.end());
    std::vector<double> st;
    for (std::size_t i = 0; i + 1 < ss.size(); ++i) {
        const int n = std::max(1, static_cast<int>(std::ceil((ss[i + 1] - ss[i]) / kSpanStep)));
        for (int k = 0; k < n; ++k) st.push_back(ss[i] + (ss[i + 1] - ss[i]) * k / n);
    }
    st.push_back(ss.back());
    st.front() += 0.02; // ends slightly inside so that the chord is unique
    st.back() -= 0.02;

    std::vector<double> us(kChord + 1);
    for (int k = 0; k <= kChord; ++k) us[static_cast<std::size_t>(k)] = (1 - std::cos(kPi * k / kChord)) / 2;
    // Airfoil loop: upper side from the trailing edge to the leading edge, then back along the lower side.
    std::vector<std::pair<double, int>> loop;
    for (int k = kChord; k >= 0; --k) loop.push_back({us[static_cast<std::size_t>(k)], +1});
    for (int k = 1; k <= kChord; ++k) loop.push_back({us[static_cast<std::size_t>(k)], -1});

    std::vector<std::vector<std::uint32_t>> g;
    std::vector<double> chords;
    for (double s : st) {
        double ylo, yhi;
        if (!sf.chord(s, ylo, yhi)) continue;
        const double c = yhi - ylo;
        std::vector<std::uint32_t> row;
        for (const auto& [u, side] : loop)
            row.push_back(b.add(sf.place(s, yhi - u * c, sf.at(s, yhi - u * c) + (sf.meanLine(u) + side * Surface::halfThickness(sf.thickness, u)) * c)));
        g.push_back(std::move(row));
        chords.push_back(c);
    }
    if (g.size() < 2) return;
    const Vec3 nd = sf.normalDir();
    const auto half = static_cast<std::size_t>(kChord);
    b.grid(g, false, [&](Vec3, std::size_t, std::size_t c) { return c < half ? nd : -nd; }, [&](Vec3) { return sf.style; });
    // End faces where the chord does not taper to zero.
    const Vec3 sd = sf.spanDir();
    for (const bool last : {false, true}) {
        if ((last ? chords.back() : chords.front()) < 1) continue;
        std::vector<std::uint32_t> cap;
        for (auto i : (last ? g.back() : g.front())) cap.push_back(b.add(b.m.pos[i]));
        b.face(std::move(cap), last ? sd : -sd, sf.style, false);
    }
}

// Wheel: solid of revolution around the x axis through centre; profile of wheel disc (color disc) and tire.
void buildWheel(Builder& b, Vec3 centre, double radius, std::uint8_t disc) {
    const double tube = kTireTube * radius, rim = radius - 2 * tube, hubBulge = tube * 0.9;
    // profile points (distance to the axis, offset in x), from the hub outside over the tire to the hub inside.
    std::vector<std::pair<double, double>> diskOut, tire, diskIn;
    // cross section of the tire: circle around (rim + tube, 0); it starts and ends at 150 degrees, where the disc
    // begins (0 degrees = outermost circumference).
    constexpr int dn = 4, tn = 12;
    constexpr double join = 150 * kPi / 180;
    const double rimJ = rim + tube * (1 + std::cos(join)), dxJ = tube * std::sin(join);
    for (int i = 0; i <= dn; ++i) {
        const double t = double(i) / dn; // disc: domed toward the hub
        diskOut.push_back({rimJ * t, dxJ + (hubBulge - dxJ) * (1 - t * t)});
    }
    for (int i = 0; i <= tn; ++i) {
        const double psi = join - 2 * join * i / tn;
        tire.push_back({rim + tube + tube * std::cos(psi), tube * std::sin(psi)});
    }
    for (int i = dn; i >= 0; --i) {
        const double t = double(i) / dn;
        diskIn.push_back({rimJ * t, -(dxJ + (hubBulge - dxJ) * (1 - t * t))});
    }
    MeshFace discStyle, tireStyle;
    discStyle.color = disc;
    tireStyle.color = kTireColor;
    discStyle.bias = tireStyle.bias = 0.3;
    auto revolve = [&](const std::vector<std::pair<double, double>>& prof, const MeshFace& st) {
        std::vector<std::vector<std::uint32_t>> g;
        for (const auto& [rho, dx] : prof) {
            std::vector<std::uint32_t> row;
            for (int k = 0; k < kRing; ++k) {
                const double a = 2 * kPi * k / kRing;
                row.push_back(b.add({centre.x + dx, centre.y + rho * std::cos(a), centre.z + rho * std::sin(a)}));
            }
            g.push_back(std::move(row));
        }
        b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) {
            const Vec3 r{0, c.y - centre.y, c.z - centre.z};
            return normalized(r) + Vec3{c.x - centre.x, 0, 0} * (1.0 / std::max(tube, 1e-6));
        }, [&](Vec3) { return st; });
    };
    revolve(diskOut, discStyle);
    revolve(tire, tireStyle);
    revolve(diskIn, discStyle);
}

// Two-blade propeller in the plane y = hub.y, axis of rotation parallel to y. Solid of revolution around an axis
// parallel to y through (cx, cz). Profile (radius, y) from rear to front; every section gets its own corners (edges
// between shell and cap stay sharp).
void buildLathe(Builder& b, double cx, double cz, const std::vector<std::pair<double, double>>& prof, const MeshFace& style) {
    constexpr int n = 16;
    for (std::size_t i = 0; i + 1 < prof.size(); ++i) {
        const auto [r0, y0] = prof[i];
        const auto [r1, y1] = prof[i + 1];
        const double nr = y1 - y0, ny = -(r1 - r0); // normal of the section in the profile (outward)
        std::vector<std::vector<std::uint32_t>> g(2);
        for (int k = 0; k < n; ++k) {
            const double th = 2 * kPi * k / n, sx = std::sin(th), cz2 = std::cos(th);
            g[0].push_back(b.add({cx + r0 * sx, y0, cz + r0 * cz2}));
            g[1].push_back(b.add({cx + r1 * sx, y1, cz + r1 * cz2}));
        }
        b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{(c.x - cx) * nr, ny * 10, (c.z - cz) * nr}; },
               [&](Vec3) { return style; });
    }
}

// Solid of revolution around a vertical axis through (cx, cy). Profile (radius, z) from bottom to top.
void buildLatheZ(Builder& b, double cx, double cy, const std::vector<std::pair<double, double>>& prof, const MeshFace& style) {
    constexpr int n = 12;
    for (std::size_t i = 0; i + 1 < prof.size(); ++i) {
        const auto [r0, z0] = prof[i];
        const auto [r1, z1] = prof[i + 1];
        const double nr = z1 - z0, nz = -(r1 - r0);
        std::vector<std::vector<std::uint32_t>> g(2);
        for (int k = 0; k < n; ++k) {
            const double th = 2 * kPi * k / n, sx = std::sin(th), sy = std::cos(th);
            g[0].push_back(b.add({cx + r0 * sx, cy + r0 * sy, z0}));
            g[1].push_back(b.add({cx + r1 * sx, cy + r1 * sy, z1}));
        }
        b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{(c.x - cx) * nr, (c.y - cy) * nr, nz * 10}; },
               [&](Vec3) { return style; });
    }
}

// Solid from eight corners: 0..3 bottom, 4..7 top, each in the same winding; flat sides.
void buildBlock(Builder& b, const std::array<Vec3, 8>& P, const MeshFace& style) {
    Vec3 mid;
    for (const Vec3& p : P) mid = mid + p * 0.125;
    const int quads[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
    for (const auto& q : quads) {
        std::vector<std::uint32_t> v;
        Vec3 c;
        for (int k = 0; k < 4; ++k) v.push_back(b.add(P[static_cast<std::size_t>(q[k])])), c = c + P[static_cast<std::size_t>(q[k])] * 0.25;
        b.face(std::move(v), c - mid, style, false);
    }
}

// Box with flat sides.
void buildBox(Builder& b, Vec3 lo, Vec3 hi, const MeshFace& style) {
    auto P = [&](int i) { return Vec3{i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z}; };
    const int quads[6][4] = {{0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 5, 7, 6}};
    const Vec3 hints[6] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
    for (int f = 0; f < 6; ++f) {
        std::vector<std::uint32_t> v;
        for (int k = 0; k < 4; ++k) v.push_back(b.add(P(quads[f][k])));
        b.face(std::move(v), hints[f], style, false);
    }
}

void buildPropeller(Builder& b, Vec3 hub, double radius) {
    MeshFace st;
    st.color = kWoodColor;
    st.bias = 0.3;
    const double pitch = 2 * kPi * 0.75 * radius * std::tan(kBladePitch); // pitch
    constexpr int spans = 14, chordN = 6;
    for (int blade = 0; blade < 2; ++blade) {
        const double phi = kBladeAngle + kPi * blade;
        const Vec3 e{std::sin(phi), 0, std::cos(phi)}; // blade axis
        const Vec3 t{std::cos(phi), 0, -std::sin(phi)}; // direction of rotation
        const Vec3 a{0, 1, 0};
        std::vector<std::vector<std::uint32_t>> g;
        for (int i = 0; i <= spans; ++i) {
            const double x = 0.12 + 0.88 * (1 - std::cos(kPi / 2 * i / spans)); // denser toward the tip
            const double r = std::min(1.0, x) * radius;
            const double beta = std::atan(pitch / (2 * kPi * std::max(r, 1.0)));
            double width = std::sqrt(std::max(0.0, 1 - std::pow((x - 0.6) / 0.62, 2)));
            if (x > 0.88) width *= std::sqrt(std::max(0.0, 1 - std::pow((x - 0.88) / 0.12, 2)));
            const double c = std::max(kBladeChord * radius * width, 0.01);
            const double thick = 0.25 - 0.17 * (x - 0.12) / 0.88; // thickness relative to the chord
            const Vec3 chordDir = t * std::cos(beta) + a * std::sin(beta); // toward the leading edge
            const Vec3 up = a * std::cos(beta) - t * std::sin(beta);        // suction side to the front
            const Vec3 centre = hub + e * r;
            std::vector<std::uint32_t> row;
            for (int k = 0; k <= 2 * chordN; ++k) {
                const bool upper = k <= chordN;
                const double u = (1 - std::cos(kPi * (upper ? chordN - k : k - chordN) / chordN)) / 2;
                const double h = Surface::halfThickness(thick, u) * c * (upper ? 1 : -1) + 0.02 * c * std::sin(kPi * u);
                row.push_back(b.add(centre + chordDir * (c * (0.4 - u)) + up * h));
            }
            g.push_back(std::move(row));
        }
        b.grid(g, false, [&](Vec3, std::size_t, std::size_t k) { return k < static_cast<std::size_t>(chordN) ? a : -a; },
               [&](Vec3) { return st; });
    }
}

// Strut from a to c as a tube with a streamlined section. Below it the line of the original stays (1 pixel) so that the
// strut is visible even where the tube would be narrower than a pixel. tube > 0: round tube with this radius instead of
// the streamlined section.
void buildStrut(Builder& b, Vec3 a, Vec3 c, const MeshFace& style, double tube = 0) {
    MeshFace line = style;
    line.thin = true;
    line.v = {b.add(a), b.add(c)};
    b.m.faces.push_back(line);
    const Vec3 axis = normalized(c - a);
    if (dot(c - a, c - a) < 1) return;
    Vec3 chord = Vec3{0, 1, 0} - axis * axis.y; // direction of flight across the strut
    if (dot(chord, chord) < 1e-4) chord = Vec3{1, 0, 0} - axis * axis.x;
    chord = normalized(chord);
    const Vec3 side = normalized(cross(axis, chord));
    constexpr int n = 6;
    std::vector<std::pair<double, int>> loop; // (u, side), trailing edge -> leading edge -> trailing edge
    for (int k = n; k >= 0; --k) loop.push_back({(1 - std::cos(kPi * k / n)) / 2, +1});
    for (int k = 1; k < n; ++k) loop.push_back({(1 - std::cos(kPi * k / n)) / 2, -1});
    MeshFace st = style;
    st.bias = 0.3;
    std::vector<std::vector<std::uint32_t>> g;
    for (const Vec3 end : {a, c}) {
        std::vector<std::uint32_t> row;
        for (const auto& [u, sd] : loop)
            row.push_back(tube > 0 ? b.add(end + chord * (tube * std::cos(kPi * u)) + side * (sd * tube * std::sin(kPi * u)))
                                   : b.add(end + chord * (kStrutChord * (0.35 - u)) + side * (sd * kStrutChord * Surface::halfThickness(kStrutThickness, u))));
        g.push_back(std::move(row));
    }
    const Vec3 mid = (a + c) * 0.5;
    b.grid(g, true, [&](Vec3 p, std::size_t, std::size_t) { const Vec3 r = p - mid; return r - axis * dot(r, axis); }, [&](Vec3) { return st; });
    for (int e = 0; e < 2; ++e) { // ends (mostly hidden in wing or fuselage)
        std::vector<std::uint32_t> cap;
        for (auto i : g[static_cast<std::size_t>(e)]) cap.push_back(b.add(b.m.pos[i]));
        b.face(std::move(cap), e == 0 ? -axis : axis, st, false);
    }
}

std::pair<double, double> to2(const Surface& sf, Vec3 p) { return sf.axis == Axis::Z ? std::pair{p.x, p.y} : std::pair{p.z, p.y}; }

// Take over an original face as its own piece of the mesh.
void copyFace(Builder& b, const Part& part, const Face& f) {
    MeshFace mf;
    mf.color = f.color1;
    mf.zone = f.zone;
    mf.switchId = part.switchId;
    mf.group = f.group;
    if (f.normal >= 0) mf.facing = pointOf(part, static_cast<std::size_t>(f.normal));
    for (auto i : f.indices) mf.v.push_back(b.add(pointOf(part, i)));
    b.m.faces.push_back(std::move(mf));
}

void addDecal(Builder& b, const std::vector<Vec3>& poly, const Part& part, const Face& f, Vec3 outward,
              const std::function<Vec3(Vec3)>& onto) {
    MeshFace style;
    style.color = f.color1;
    style.zone = f.zone;
    style.switchId = part.switchId;
    style.group = f.group;
    style.bias = 1.0;
    for (const auto& t : subdivide(poly, kDecalEdge)) {
        std::vector<std::uint32_t> v;
        for (const auto& p : t) v.push_back(b.add(onto(p)));
        b.face(std::move(v), outward, style, false);
    }
}

} // namespace

std::optional<Mesh> remodel(const std::string& name, const Model& m, bool force) {
    // For now only Albatros D. II and D. III are refined (our choice, December 21, 2026: the others show the original
    // again and are added one by one), plus Eindecker and Halberstadt after the three-view drawings (kTemplates). The
    // rules for the other German airplanes are kept; --dump-model rebuilds every model with force.
    static const char* const kDetailedModels[] = {"ALBA_D2", "ALBA_D3", "FOKE3", "HALBD2"};
    // ASSUMPTION (real airplanes, not from the data): Fokker Dr. I, D. VII and D. VIII had cantilever wings without
    // bracing wires.
    static const char* const kCantilever[] = {"FOKDR1", "FOKD7", "FOKD8"};
    // Box fuselage (Fokker Eindecker and Dr. I did not have a round fuselage): behind the cowling the cross section
    // follows the section of the original instead of a superellipse.
    static const char* const kBoxFuselage[] = {"FOKE3", "FOKDR1"};
    bool known = force, cantilever = false, box = false;
    for (const char* n : kDetailedModels) known = known || name == n;
    for (const char* n : kCantilever) cantilever = cantilever || name == n;
    for (const char* n : kBoxFuselage) box = box || name == n;
    if (!known || m.details.empty()) return std::nullopt;
    const Template* tmpl = templateOf(name);
    const Detail& d = m.details.back();
    if (d.parts.empty()) return std::nullopt;
    Builder b;
    auto note = [&](const std::string& t) { b.m.report += t + "\n"; };
    auto polyOf = [](const Part& p, const Face& f) {
        std::vector<Vec3> v;
        for (auto i : f.indices) v.push_back(pointOf(p, i));
        return v;
    };
    auto centreOf = [](const std::vector<Vec3>& poly) {
        Vec3 c;
        for (const auto& p : poly) c = c + p * (1.0 / poly.size());
        return c;
    };
    const std::size_t none = d.parts.size();

    // Fuselage: the part without switch that has the most faces in zone 4 (fuselage). Added are parts without switch
    // and without lines whose polygons lie mostly in zone 5 (cowling), cover both sides and reach the fuselage (nose of
    // Halberstadt, Siemens, D. VIII). A part made only of zone 5 in front of the fuselage, however, is the spinner.
    std::size_t main = none;
    int mainCount = 0;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (p.switchId != -1) continue;
        int n = 0;
        for (const Face& f : p.faces) n += f.indices.size() >= 3 && f.group == 0 && f.zone == 4;
        if (n > mainCount) mainCount = n, main = pi;
    }
    if (main == none || mainCount < 3) return std::nullopt;
    double mainFront = -1e30;
    for (const Face& f : d.parts[main].faces)
        if (f.indices.size() >= 3)
            for (auto i : f.indices) mainFront = std::max(mainFront, double(d.parts[main].points.at(i).y));
    std::vector<bool> isBody(d.parts.size(), false);
    isBody[main] = true;
    auto zone5Only = [](const Part& p) {
        bool ok = !p.faces.empty();
        for (const Face& f : p.faces) ok = ok && f.zone == 5 && f.indices.size() >= 3;
        return ok;
    };
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (pi == main || p.switchId != -1 || p.faces.empty()) continue;
        int polys = 0, cowl = 0;
        bool lines = false;
        double xmin = 1e30, xmax = -1e30, ymin = 1e30;
        for (const Face& f : p.faces) {
            if (f.indices.size() < 3) {
                lines = true;
                continue;
            }
            ++polys;
            cowl += f.zone == 5;
            for (auto i : f.indices) {
                xmin = std::min(xmin, double(p.points.at(i).x));
                xmax = std::max(xmax, double(p.points.at(i).x));
                ymin = std::min(ymin, double(p.points.at(i).y));
            }
        }
        if (lines || polys == 0 || 2 * cowl < polys || xmin >= 0 || xmax <= 0 || ymin > mainFront + 1) continue;
        if (zone5Only(p) && ymin >= mainFront - 1) continue; // spinner
        isBody[pi] = true;
    }
    struct BodyFace {
        const Part* part;
        const Face* f;
        std::vector<Vec3> pts;
    };
    std::vector<BodyFace> bodyFaces;
    std::string bodyParts;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        if (!isBody[pi]) continue;
        bodyParts += " " + std::to_string(pi);
        for (const Face& f : d.parts[pi].faces) bodyFaces.push_back({&d.parts[pi], &f, polyOf(d.parts[pi], f)});
    }

    // Faces whose corners all lie on a larger fuselage face (cockpit) are overlays; the others form the hull. The
    // course along the length comes from sections of the hull at fixed y: half width, upper and lower edge of the
    // section.
    auto areaOf = [](const std::vector<Vec3>& poly) { return std::sqrt(dot(newell(poly), newell(poly))); };
    std::vector<const BodyFace*> hull, inset;
    for (const BodyFace& bf : bodyFaces) {
        if (bf.pts.size() < 3 || bf.f->group != 0) continue;
        bool lies = false;
        for (const BodyFace& o : bodyFaces) {
            if (&o == &bf || o.pts.size() < 3 || o.f->group != 0 || areaOf(o.pts) <= areaOf(bf.pts)) continue;
            bool all = true;
            for (const Vec3& p : bf.pts) {
                const double dist = onPolygon(o.pts, p, 1.0);
                all = all && dist >= 0 && dist <= 1.5;
            }
            lies = lies || all;
        }
        (lies ? inset : hull).push_back(&bf);
    }
    auto sectionAt = [&](double y, Station& s, std::vector<Point2>* pts = nullptr) {
        s = {y, 0, -1e30, 1e30, {}};
        auto take = [&](Vec3 p) {
            s.w = std::max(s.w, std::abs(p.x));
            s.top = std::max(s.top, p.z);
            s.bot = std::min(s.bot, p.z);
            if (pts) pts->push_back({p.x, p.z});
        };
        for (const BodyFace* f : hull)
            for (std::size_t i = 0; i < f->pts.size(); ++i) {
                const Vec3 a = f->pts[i], c = f->pts[(i + 1) % f->pts.size()];
                if (a.y == y) take(a);
                if ((a.y - y) * (c.y - y) < 0) take(a + (c - a) * ((y - a.y) / (c.y - a.y)));
            }
        return s.top >= s.bot;
    };
    std::vector<double> breaks;
    for (const BodyFace* f : hull)
        for (const Vec3& p : f->pts) breaks.push_back(p.y);
    std::sort(breaks.rbegin(), breaks.rend());
    breaks.erase(std::unique(breaks.begin(), breaks.end()), breaks.end());
    if (breaks.size() < 2) return std::nullopt;
    Profile raw;
    for (std::size_t i = 0; i < breaks.size(); ++i) {
        const int fill = i + 1 < breaks.size() ? std::max(1, static_cast<int>(std::ceil((breaks[i] - breaks[i + 1]) / 4))) : 1;
        for (int k = 0; k < fill; ++k) {
            Station s;
            if (sectionAt(i + 1 < breaks.size() ? breaks[i] - (breaks[i] - breaks[i + 1]) * k / fill : breaks[i], s)) raw.st.push_back(s);
        }
    }
    if (raw.st.size() < 3) return std::nullopt;
    const double yFront = raw.st.front().y, yTail = raw.st.back().y;
    {
        std::string t = "Fuselage (parts" + bodyParts + "): sections";
        for (double y : breaks) {
            Station st;
            if (sectionAt(y, st))
                t += " y" + std::to_string(int(st.y)) + "(b" + std::to_string(int(st.w)) + " z" + std::to_string(int(st.bot)) + ".." + std::to_string(int(st.top)) + ")";
        }
        note(t + ", hull " + std::to_string(hull.size()) + ", overlays " + std::to_string(inset.size()));
    }
    // Box fuselage: the cowling (hull faces in zone 5) stays round, behind it every section is the outline of the
    // original (convex hull of the section points). Corners per ring freely chosen (ASSUMPTION).
    constexpr int kBoxRing = 96;
    double cowlBack = 1e30; // rear end of the cowling
    for (const BodyFace* f : hull)
        if (f->f->zone == 5)
            for (const Vec3& p : f->pts) cowlBack = std::min(cowlBack, p.y);
    auto boxRing = [&](double y) {
        Station s;
        std::vector<Point2> pts;
        if (!sectionAt(y, s, &pts)) return std::vector<Point2>{};
        if (tmpl && tmpl->sections) return roundedRectRing(s, crossSectionAt(tmpl->sections, tmpl->sectionCount, y), kBoxRing);
        if (tmpl) { // template: round after section A-A, then transition to the box of the original
            const double round = std::clamp((y - tmpl->boxFrom) / (tmpl->roundTo - tmpl->boxFrom), 0.0, 1.0);
            auto c = cutCircleRing(s, kBoxRing);
            if (round >= 1) return c;
            auto r = polygonRing(std::move(pts), s.zc(), kBoxRing);
            if (r.empty()) return c;
            for (std::size_t j = 0; j < r.size(); ++j)
                r[j] = {r[j].first + round * (c[j].first - r[j].first), r[j].second + round * (c[j].second - r[j].second)};
            return r;
        }
        if (y > cowlBack) return roundRing(s, kBoxRing);
        auto r = polygonRing(std::move(pts), s.zc(), kBoxRing);
        return r.empty() ? roundRing(s, kBoxRing) : r;
    };
    box = box || tmpl;
    if (tmpl && tmpl->sections)
        note("Template " + std::string(tmpl->name) + ": fuselage from " + std::to_string(tmpl->sectionCount) + " cross sections");
    else if (tmpl)
        note("Template " + std::string(tmpl->name) + ": fuselage round to y" + std::to_string(int(tmpl->roundTo)) + ", box from y" +
             std::to_string(int(tmpl->boxFrom)));
    else if (box)
        note(cowlBack < 1e30 ? "Box fuselage behind the cowling from y" + std::to_string(int(cowlBack)) : "Box fuselage without cowling");
    Profile pr;
    const int count = std::max(2, static_cast<int>(std::ceil((yFront - yTail) / kStationStep)));
    for (int i = 0; i <= count; ++i) {
        const double y = yFront - (yFront - yTail) * i / count;
        Station acc{y, 0, 0, 0, {}};
        constexpr int taps = 13;
        std::vector<Point2> ring(box ? kBoxRing : 0);
        int rings = 0;
        for (int k = 0; k < taps; ++k) {
            const double yy = std::clamp(y + kSmoothing * (2.0 * k / (taps - 1) - 1), yTail, yFront);
            const Station s = raw.at(yy);
            acc.w += s.w / taps;
            acc.top += s.top / taps;
            acc.bot += s.bot / taps;
            if (!box) continue;
            const auto r = boxRing(yy);
            if (r.size() != ring.size()) continue;
            for (std::size_t j = 0; j < r.size(); ++j)
                ring[j] = {ring[j].first + r[j].first, ring[j].second + r[j].second};
            ++rings;
        }
        if (box) {
            for (auto& p : ring) p = {p.first / std::max(1, rings), p.second / std::max(1, rings)};
            acc.ring = rings > 0 ? std::move(ring) : roundRing(acc, kBoxRing);
        }
        if (i == count) { // at the rear the fuselage ends in an edge as in the original
            acc.w = 0;
            for (auto& p : acc.ring) p.first = 0;
        }
        pr.st.push_back(acc);
    }
    // Pointed nose in the original (narrower than 1 unit at the front, such as the Halberstadt without spinner):
    // smoothing would leave an open ring at the front. Before the second station the fuselage becomes a dome (quarter
    // ellipse) to the tip; the center of the tip stays at the height of the smoothed station.
    if (raw.st.front().w < 1 && pr.st.size() > 2) {
        const Station base = pr.st[1];
        const double tipZ = pr.st[0].zc();
        std::vector<Station> dome;
        constexpr int steps = 8;
        for (int j = steps; j >= 1; --j) { // from the tip to the rear
            const double u = double(j) / steps, k = std::sqrt(std::max(0.0, 1 - u * u));
            const double zc = base.zc() + (tipZ - base.zc()) * u;
            Station st{base.y + (yFront - base.y) * u, base.w * k, zc + base.hz() * k, zc - base.hz() * k, {}};
            for (const auto& [x, z] : base.ring) st.ring.push_back({x * k, zc + (z - base.zc()) * k});
            dome.push_back(std::move(st));
        }
        pr.st.erase(pr.st.begin());
        pr.st.insert(pr.st.begin(), dome.begin(), dome.end());
        note("Nose: dome to y" + std::to_string(int(yFront)));
    }
    double bodyBottom = 1e30;
    for (const Station& st : pr.st) bodyBottom = std::min(bodyBottom, st.bot);
    std::vector<std::vector<Vec3>> hullPolys;
    for (const BodyFace* f : hull) hullPolys.push_back(f->pts);
    auto bodyStyle = [&](Vec3 c) { // color of the original face hit by the ray from the axis
        const Station s = pr.at(c.y);
        const Vec3 a{0, c.y, s.zc()}, dir = normalized({c.x, 0, c.z - s.zc()});
        std::size_t best = 0;
        double bt = 1e30;
        for (std::size_t i = 0; i < hullPolys.size(); ++i) {
            const double t = rayPolygon(hullPolys[i], a, dir);
            if (t > 0 && t < bt) bt = t, best = i;
        }
        if (bt == 1e30) { // no hit: nearest center of a face
            for (std::size_t i = 0; i < hullPolys.size(); ++i) {
                const Vec3 m0 = centreOf(hullPolys[i]);
                const double dd = dot(m0 - c, m0 - c);
                if (dd < bt) bt = dd, best = i;
            }
        }
        MeshFace st;
        st.color = hull[best]->f->color1;
        st.zone = hull[best]->f->zone;
        st.bias = 0.3;
        return st;
    };
    std::vector<std::vector<std::uint32_t>> g;
    for (const Station& s : pr.st) {
        std::vector<std::uint32_t> row;
        if (!s.ring.empty())
            for (const auto& [x, z] : s.ring) row.push_back(b.add({x, s.y, z}));
        else
            for (int k = 0; k < kRing; ++k) row.push_back(b.add(ringPoint(s, 2 * kPi * k / kRing)));
        g.push_back(std::move(row));
    }
    // Box fuselage: flat sides with visible edges, only cowling and transition shaded smoothly.
    if (tmpl) b.flatAt = [&](Vec3 c) { return c.y < (tmpl->sections ? tmpl->flatBelow : tmpl->boxFrom); };
    else if (box) b.flatAt = [&](Vec3 c) { return c.y < cowlBack - kSmoothing; };
    b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{c.x, 0, c.z - pr.at(c.y).zc()}; }, bodyStyle);
    b.flatAt = nullptr;

    // Spinner: part made only of zone 5 in front of the fuselage. Round tip from the front fuselage ring to the tip of
    // the original.
    std::size_t spinner = none;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || !zone5Only(p)) continue;
        double ymin = 1e30;
        for (const Face& f : p.faces)
            for (auto i : f.indices) ymin = std::min(ymin, double(p.points.at(i).y));
        if (ymin >= yFront - 1) spinner = pi;
    }
    const Station front = pr.st.front();
    Vec3 hub{0, front.y, front.zc()}; // propeller hub
    note(spinner < none ? "Spinner: part " + std::to_string(spinner) : "Spinner: none");
    const BodyFace* plate = nullptr; // largest original face at the front of the fuselage
    for (const BodyFace* f : hull) {
        bool all = true;
        for (const Vec3& p : f->pts) all = all && p.y == yFront;
        if (all && (!plate || areaOf(f->pts) > areaOf(plate->pts))) plate = f;
    }
    if (spinner == none) { // without spinner: open at the front, close with a front face as in the original
        if (plate && !g.empty()) {
            MeshFace st;
            st.color = plate->f->color1;
            st.zone = plate->f->zone;
            st.bias = 0.3;
            const std::uint32_t c = b.add({0, front.y, front.zc()});
            const auto& ring = g.front();
            for (std::size_t k = 0; k < ring.size(); ++k) {
                const std::uint32_t a = b.add(b.m.pos[ring[k]]), e = b.add(b.m.pos[ring[(k + 1) % ring.size()]]);
                b.face({a, e, c}, {0, 1, 0}, st, false);
            }
            note("Front face: color " + std::to_string(plate->f->color1));
        }
    }
    if (spinner < none) {
        const Part& p = d.parts[spinner];
        double ymax = -1e30;
        for (const Face& f : p.faces)
            for (auto i : f.indices) ymax = std::max(ymax, double(p.points.at(i).y));
        Vec3 tip;
        int n = 0;
        for (const Face& f : p.faces)
            for (auto i : f.indices)
                if (p.points.at(i).y == ymax) tip = tip + pointOf(p, i), ++n;
        tip = tip * (1.0 / std::max(1, n));
        double rt = 0;
        for (const Face& f : p.faces)
            for (auto i : f.indices)
                if (p.points.at(i).y == ymax) rt = std::max(rt, std::hypot(p.points.at(i).x - tip.x, p.points.at(i).z - tip.z));
        const double r0 = std::max({front.w, front.hz(), 1.0});
        const double q = std::min(1.0, rt / r0);
        MeshFace st;
        st.color = p.faces.front().color1;
        st.zone = p.faces.front().zone;
        st.bias = 0.3;
        std::vector<std::vector<std::uint32_t>> sg;
        const double power = tmpl ? tmpl->spinnerPower : 0;
        const double baseK = tmpl && tmpl->spinnerBase > 0 ? tmpl->spinnerBase : 1;
        const int steps = power != 0 ? 16 : 8;
        // with a cowling ring as many corners as the front fuselage ring, so that the ring joins both exactly
        const int nS = baseK < 1 && !g.empty() ? static_cast<int>(g.front().size()) : kRing;
        for (int j = 0; j <= steps; ++j) {
            // template: pointed spinner after the drawing, rings denser toward the tip; otherwise half ellipsoid
            const double s = power != 0 ? 1 - std::pow(1 - double(j) / (steps + 1), 2) : double(j) / steps;
            const double k = baseK * (power > 0   ? std::pow(1 - s, power)
                                      : power < 0 ? std::sqrt(std::max(0.0, 1 - s * s))
                                                  : std::sqrt(1 - s * s * (1 - q * q)));
            const Station ring{front.y + (tip.y - front.y) * s, front.w * k, 0, 0};
            const double zc = front.zc() + (tip.z - front.zc()) * s, hz = front.hz() * k;
            std::vector<std::uint32_t> row;
            for (int c = 0; c < nS; ++c)
                row.push_back(b.add(ringPoint({ring.y, ring.w, zc + hz, zc - hz}, 2 * kPi * c / nS)));
            sg.push_back(std::move(row));
        }
        hub = {tip.x, front.y + 0.35 * (tip.y - front.y), front.zc() + 0.35 * (tip.z - front.zc())};
        const Vec3 axisTip{tip.x, tip.y + (power != 0 ? 0 : rt * 0.6), tip.z};
        b.grid(sg, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{c.x - tip.x, 0.3, c.z - tip.z}; }, [&](Vec3) { return st; });
        const std::uint32_t apex = b.add(axisTip);
        for (int c = 0; c < nS; ++c) {
            const auto& last = sg.back();
            b.face({last[static_cast<std::size_t>(c)], last[static_cast<std::size_t>((c + 1) % nS)], apex}, {0, 1, 0}, st, true);
        }
        if (baseK < 1 && !g.empty() && g.front().size() == sg.front().size()) {
            // ring of the cowling between fuselage and spinner, color of the front original face (otherwise of the
            // spinner)
            MeshFace ring = st;
            if (plate) ring.color = plate->f->color1, ring.zone = plate->f->zone;
            const auto& outer = g.front();
            const auto& inner = sg.front();
            for (std::size_t c = 0; c < outer.size(); ++c) {
                const std::size_t e = (c + 1) % outer.size();
                const std::uint32_t o0 = b.add(b.m.pos[outer[c]]), o1 = b.add(b.m.pos[outer[e]]);
                const std::uint32_t i0 = b.add(b.m.pos[inner[c]]), i1 = b.add(b.m.pos[inner[e]]);
                b.face({o0, o1, i1, i0}, {0, 1, 0}, ring, false);
            }
            note("Cowling ring: color " + std::to_string(ring.color) + ", spinner " + std::to_string(baseK) + " of the fuselage ring");
        }
    }

    // cockpit and other faces on the fuselage
    auto ontoBody = [&](Vec3 p) { return onFuselage(pr, p, kDecalLift); };
    auto outwardOf = [&](const std::vector<Vec3>& poly) {
        const Vec3 c = centreOf(poly);
        return Vec3{c.x, 0, c.z - pr.at(c.y).zc()};
    };
    for (const BodyFace* f : inset) addDecal(b, f->pts, *f->part, *f->f, outwardOf(f->pts), ontoBody);
    for (const BodyFace& bf : bodyFaces) {
        if (bf.pts.size() == 2) {
            MeshFace st;
            st.color = bf.f->color1;
            st.zone = bf.f->zone;
            st.switchId = bf.part->switchId;
            st.group = bf.f->group;
            buildStrut(b, bf.pts[0], bf.pts[1], st);
        } else if (bf.pts.size() < 3 || bf.f->group != 0) {
            copyFace(b, *bf.part, *bf.f);
        }
    }
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi)
        if (isBody[pi])
            for (const Disc& c : d.parts[pi].discs) b.m.discs.push_back({b.add(pointOf(d.parts[pi], c.point)), double(c.radius), c.color, -1, 0});

    auto onHull = [&](const std::vector<Vec3>& poly) {
        for (const auto& v : poly) {
            bool near = false;
            for (const auto& h : hullPolys) {
                const double dist = onPolygon(h, v, 1.5);
                near = near || (dist >= 0 && dist <= 2.5);
            }
            if (!near) return false;
        }
        return true;
    };
    // Wheels: flat polygons without a zone with at least 6 corners in a plane x = const below the fuselage.
    auto wheelOf = [&](const Part& p, const Face& f, Vec3& centre, double& radius) {
        if (f.indices.size() < 6 || f.zone >= 0) return false;
        const std::vector<Vec3> poly = polyOf(p, f);
        for (const auto& v : poly)
            if (v.x != poly[0].x) return false;
        centre = centreOf(poly);
        if (centre.z >= bodyBottom) return false;
        double zmin = 1e30;
        radius = 0;
        for (const auto& v : poly) radius += std::hypot(v.y - centre.y, v.z - centre.z) / poly.size(), zmin = std::min(zmin, v.z);
        centre.z = zmin + radius; // stands on the ground like the original
        return true;
    };

    // Flat faces become wings, tail surfaces and fairings: polygons with a livery zone, plus polygons without a zone
    // that are neither wheel nor marking (not on the fuselage, not on another surface, not in a larger polygon of the
    // same plane), such as the white rudder of the Eindecker or the plank struts of the triplane.
    struct Key {
        std::size_t part;
        std::uint8_t group;
        Plane pl;
        bool operator<(const Key& o) const { return std::tie(part, group, pl) < std::tie(o.part, o.group, o.pl); }
    };
    std::map<Key, Surface> surfaces;
    auto addSurface = [&](std::size_t pi, const Face& f, const std::vector<Vec3>& poly, const Plane& pl) {
        Surface& sf = surfaces[{pi, f.group, pl}];
        sf.axis = pl.axis;
        sf.plane = pl.plane;
        sf.tiltS = pl.tiltS;
        sf.tiltY = pl.tiltY;
        std::vector<std::pair<double, double>> q;
        for (const auto& v : poly) q.push_back(to2(sf, v));
        sf.polys.push_back(std::move(q));
        sf.style.color = f.color1;
        sf.style.zone = f.zone;
        sf.style.switchId = d.parts[pi].switchId;
        sf.style.group = f.group;
        sf.style.bias = 0.3;
    };
    auto planeDist = [](const Surface& sf, Vec3 v) {
        const auto [s, y] = to2(sf, v);
        return std::abs((sf.axis == Axis::Z ? v.z : v.x) - sf.at(s, y));
    };
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        if (isBody[pi] || pi == spinner) continue;
        for (const Face& f : d.parts[pi].faces) {
            if (f.indices.size() < 3 || f.zone < 0) continue;
            const auto poly = polyOf(d.parts[pi], f);
            Plane pl;
            if (planeOf(poly, pl)) addSurface(pi, f, poly, pl);
        }
    }
    auto surfaceUnder = [&](const std::vector<Vec3>& poly) -> const Surface* {
        Plane pl;
        if (!planeOf(poly, pl)) return nullptr;
        const Vec3 c = centreOf(poly);
        for (const auto& [k, sf] : surfaces) {
            if (sf.axis != pl.axis || planeDist(sf, c) > 1) continue;
            const auto [s, y] = to2(sf, c);
            for (const auto& q : sf.polys)
                if (insidePolygon2(q, s, y, 0.5)) return &sf;
        }
        return nullptr;
    };
    std::vector<const Face*> roots;
    {
        std::vector<std::tuple<std::size_t, const Face*, std::vector<Vec3>, Plane>> found;
        for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
            const Part& p = d.parts[pi];
            if (isBody[pi] || pi == spinner || (p.switchId != -1 && p.switchId != 1)) continue;
            for (const Face& f : p.faces) {
                if (f.indices.size() < 3 || f.zone >= 0) continue;
                const auto poly = polyOf(p, f);
                Plane pl;
                Vec3 wc;
                double wr;
                if (!planeOf(poly, pl) || wheelOf(p, f, wc, wr) || onHull(poly) || surfaceUnder(poly)) continue;
                Surface probe;
                probe.axis = pl.axis;
                probe.plane = pl.plane;
                probe.tiltS = pl.tiltS;
                probe.tiltY = pl.tiltY;
                const Vec3 c = centreOf(poly);
                const auto [cs, cy] = to2(probe, c);
                const double area = std::sqrt(dot(newell(poly), newell(poly)));
                bool inner = false;
                for (const Face& o : p.faces) {
                    if (&o == &f || o.indices.size() < 3 || o.group != f.group) continue;
                    const auto op = polyOf(p, o);
                    if (std::sqrt(dot(newell(op), newell(op))) <= area) continue;
                    bool flat = true;
                    for (const auto& v : op) flat = flat && planeDist(probe, v) <= 1;
                    if (!flat) continue;
                    std::vector<std::pair<double, double>> q;
                    for (const auto& v : op) q.push_back(to2(probe, v));
                    inner = inner || insidePolygon2(q, cs, cy, 0.5);
                }
                if (!inner) found.emplace_back(pi, &f, poly, pl);
            }
        }
        for (const auto& [pi, f, poly, pl] : found) {
            addSurface(pi, *f, poly, pl);
            roots.push_back(f);
        }
    }
    for (auto& [k, sf] : surfaces) {
        sf.wing = sf.axis == Axis::Z && sf.smax() - sf.smin() > 0.35 * m.radius;
        note("Surface: part " + std::to_string(k.part) + " alternative " + std::to_string(k.group) + (sf.axis == Axis::Z ? " z=" : " x=") +
             std::to_string(int(std::lround(sf.plane))) + (sf.tiltS != 0 || sf.tiltY != 0 ? " tilted" : "") + " span " +
             std::to_string(int(sf.smin())) + ".." + std::to_string(int(sf.smax())) + (sf.wing ? " wing" : " tail") + " color " +
             std::to_string(sf.style.color) + " zone " + std::to_string(sf.style.zone));
        // Narrow surfaces (plank struts of the triplane, skids) get the streamlined section of the struts.
        double maxChord = 0;
        for (int j = 1; j < 16; ++j) {
            double ylo, yhi;
            if (sf.chord(sf.smin() + (sf.smax() - sf.smin()) * j / 16, ylo, yhi)) maxChord = std::max(maxChord, yhi - ylo);
        }
        sf.thickness = sf.wing ? (tmpl ? tmpl->wingThickness : kWingThickness)
                               : maxChord < kNarrowChord ? kStrutThickness : (tmpl ? tmpl->tailThickness : kTailThickness);
        sf.camber = sf.wing ? (tmpl ? tmpl->wingCamber : kWingCamber) : 0;
        if (tmpl) sf.camberAt = tmpl->camberAt;
        // Template: tail with round outlines as in the drawing. Polygons with a shared edge become one outline; only
        // corners at the center of the fuselage stay sharp (root of the horizontal tail).
        if (tmpl && !sf.wing && maxChord >= kNarrowChord) {
            sf.polys = mergeShared(sf.polys);
            for (auto& p : sf.polys) {
                const auto q = p;
                p = roundCorners(q, [&](std::size_t i) { return sf.axis == Axis::Z && std::abs(q[i].first) < 0.5; }, tmpl->cornerCap);
            }
        }
        buildSurface(b, sf);
    }

    // Propeller: parts with switch 0 (in the original arc strokes as motion blur). Radius: farthest point of their
    // strokes from the axis of rotation.
    double propRadius = 0;
    for (const Part& p : d.parts)
        if (p.switchId == 0)
            for (const Face& f : p.faces)
                for (auto i : f.indices) propRadius = std::max(propRadius, std::hypot(p.points.at(i).x - hub.x, p.points.at(i).z - hub.z));
    if (spinner == none && propRadius > 0) {
        // Without a spinner the propeller sits in front of the fuselage like the arc strokes of the original
        // (Eindecker: y 70..73, front of the fuselage at 63; with a template after the drawing) and is carried by a
        // shaft.
        double sum = 0;
        int n = 0;
        for (const Part& p : d.parts)
            if (p.switchId == 0)
                for (const Face& f : p.faces)
                    for (auto i : f.indices) sum += p.points.at(i).y, ++n;
        if (tmpl && tmpl->propAhead > 0) hub.y = front.y + tmpl->propAhead;
        else if (n > 0 && sum / n > hub.y) hub.y = sum / n;
        MeshFace st;
        st.color = kMetalColor;
        st.bias = 0.3;
        if (tmpl && tmpl->hubRadius > 0) {
            const double rh = tmpl->hubRadius, yf = hub.y + tmpl->hubFront, rn = tmpl->nutRadius;
            buildLathe(b, hub.x, hub.z, {{0, front.y - 1}, {rh, front.y - 1}, {rh, yf}, {rn, yf}, {rn, yf + tmpl->nutLength},
                                         {0, yf + tmpl->nutLength}}, st);
        } else {
            const double rs = kShaft * propRadius, rh = kHubRadius * propRadius, lh = kHubLength * propRadius, ln = kNutLength * propRadius;
            buildLathe(b, hub.x, hub.z, {{rs, front.y - 1}, {rs, hub.y - lh / 2}, {0, hub.y - lh / 2}}, st);
            buildLathe(b, hub.x, hub.z, {{0, hub.y - lh / 2}, {rh, hub.y - lh / 2}, {rh, hub.y + lh / 2}, {rh / 2, hub.y + lh / 2},
                                         {rh / 2, hub.y + lh / 2 + ln}, {0, hub.y + lh / 2 + ln}}, st);
        }
    }
    if (propRadius > 0) buildPropeller(b, hub, propRadius);
    note("Propeller: radius " + std::to_string(int(propRadius)) + ", hub y" + std::to_string(int(hub.y)) + " z" + std::to_string(int(hub.z)));

    // Bracing wires in the original (Eindecker): lines that end at a wing outside the fuselage and are flatter than 1 :
    // 2. All lines of this color in the same part count as wires, also in the damage variant.
    auto onWing = [&](Vec3 v) {
        for (const auto& [k, sf] : surfaces) {
            if (!sf.wing || k.group != 0 || planeDist(sf, v) > 2 || std::abs(v.x) <= 60) continue;
            const auto [s, y] = to2(sf, v);
            for (const auto& q : sf.polys)
                if (insidePolygon2(q, s, y, 1)) return true;
        }
        return false;
    };
    std::vector<std::pair<std::size_t, std::uint8_t>> dataWires; // (part, color)
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || p.switchId == 0) continue;
        for (const Face& f : p.faces) {
            if (f.indices.size() != 2 || f.group != 0) continue;
            const Vec3 a = pointOf(p, f.indices[0]), c = pointOf(p, f.indices[1]);
            if (std::abs(a.x - c.x) >= 2 * std::abs(a.z - c.z) && (onWing(a) || onWing(c)) &&
                std::find(dataWires.begin(), dataWires.end(), std::pair{pi, f.color1}) == dataWires.end())
                dataWires.push_back({pi, f.color1});
        }
    }

    // Narrow quad strip (pylon of the Eindecker): strut across the middles of the short edges.
    auto stripStrut = [&](const Part& p, const Face& f, const std::vector<Vec3>& poly) {
        if (poly.size() != 4) return false;
        auto len = [&](std::size_t i) {
            const Vec3 e = poly[(i + 1) % 4] - poly[i % 4];
            return std::sqrt(dot(e, e));
        };
        for (std::size_t i = 0; i < 2; ++i) {
            const double shortEdge = std::max(len(i), len(i + 2)), longEdge = std::min(len(i + 1), len(i + 3));
            if (shortEdge > kStrutChord || longEdge < 3 * shortEdge) continue;
            MeshFace st;
            st.color = f.color1;
            st.zone = f.zone;
            st.switchId = p.switchId;
            st.group = f.group;
            buildStrut(b, (poly[i] + poly[i + 1]) * 0.5, (poly[i + 2] + poly[(i + 3) % 4]) * 0.5, st);
            return true;
        }
        return false;
    };
    int strutCount = 0, wireCount = 0;
    const std::size_t mgPart = tmpl && tmpl->mgPart >= 0 ? static_cast<std::size_t>(tmpl->mgPart) : none;
    // machine gun: length and position from the strip of the original (Eindecker) or from the template (Halberstadt)
    struct {
        bool on = false;
        double x = 0, y0 = 0, y1 = 0;
        std::uint8_t color = 0;
        std::int8_t zone = -1;
    } mg;
    if (mgPart < none && !d.parts[mgPart].faces.empty()) { // gun instead of the strip
        const Part& p = d.parts[mgPart];
        const Face& f = p.faces.front();
        double x0 = 1e30, x1 = -1e30;
        mg.y0 = 1e30, mg.y1 = -1e30;
        for (auto i : f.indices) {
            x0 = std::min(x0, double(p.points.at(i).x)), x1 = std::max(x1, double(p.points.at(i).x));
            mg.y0 = std::min(mg.y0, double(p.points.at(i).y)), mg.y1 = std::max(mg.y1, double(p.points.at(i).y));
        }
        mg = {true, (x0 + x1) / 2, mg.y0, mg.y1, f.color1, f.zone};
    } else if (tmpl && tmpl->mgLength > 0) {
        mg = {true, tmpl->mgX, tmpl->mgYBack, tmpl->mgYBack + tmpl->mgLength, tmpl->mgColor, -1};
    }
    if (mg.on) {
        const double len = mg.y1 - mg.y0, x = mg.x, y0 = mg.y0, y1 = mg.y1;
        const double hw = kMgBoxWidth * len / 2;
        // highest and lowest spot of the fuselage below a piece of the gun (width +-w)
        auto surf = [&](double ya, double yb, double w, bool high) {
            double z = high ? -1e30 : 1e30;
            for (const double y : {ya, (ya + yb) / 2, yb})
                for (const double xx : {x - w, x, x + w}) z = high ? std::max(z, hullTopAt(pr, xx, y)) : std::min(z, hullTopAt(pr, xx, y));
            return z;
        };
        MeshFace st;
        st.color = mg.color;
        st.zone = mg.zone;
        st.bias = 0.3;
        const double dia = tmpl && tmpl->mgDia > 0 ? tmpl->mgDia : kMgJacketDia * len;
        const double share = tmpl && tmpl->mgJacket > 0 ? tmpl->mgJacket : kMgJacket;
        const double yj = y1 - share * len, rj = dia / 2, rm = kMgMuzzleDia / kMgJacketDia * dia / 2;
        const double zj = tmpl && tmpl->mgZ != 0 ? tmpl->mgZ : surf(yj, y1, 0, true) + rj; // jacket rests on the fuselage
        const double zb = surf(y0, yj, hw, false) - 1;
        const double zt = tmpl && tmpl->mgZ != 0 ? zj + 1.2 * rj : surf(y0, yj, hw, true) + kMgBoxHeight * len;
        for (const double xm : tmpl && tmpl->mgTwin ? std::vector<double>{x, -x} : std::vector<double>{x}) {
            buildLathe(b, xm, zj, {{0, yj}, {rj, yj}, {rj, y1}, {rm, y1}, {rm, y1 + kMgMuzzle * len}, {0, y1 + kMgMuzzle * len}}, st);
            buildBox(b, {xm - hw, y0, zb}, {xm + hw, yj, zt}, st);
            if (tmpl && tmpl->mgBracket > 0) { // bracket at the front: horizontally from the jacket to the engine
                                                     // block
                const double yb = y1 - 0.6, side = xm < 0 ? -1.0 : 1.0; // ASSUMPTION: at the height of the foremost
                                                                        // cylinder
                buildStrut(b, {xm, yb, zj}, {side * tmpl->mgBracket, yb, zj}, st, rj * 0.35);
            }
        }
        note(std::string(tmpl && tmpl->mgTwin ? "MG (two): x+-" : "MG: x") + std::to_string(int(x)) + " y" + std::to_string(int(y0)) + ".." + std::to_string(int(y1)) + " jacket z" + std::to_string(int(zj)));
    }
    if (tmpl && tmpl->motor) { // inline engine with exhaust after the drawing
        const InlineEngine& mo = *tmpl->motor;
        MeshFace cyl, head, pipe;
        cyl.color = mo.cylinderColor;
        head.color = mo.headColor;
        pipe.color = mo.exhaustColor;
        cyl.bias = head.bias = pipe.bias = 0.3; // only faces just behind it may cover it
        // lower edge below the lowest spot of the fuselage under the block (at the outer edges the fuselage lies lower
        // than in the middle; otherwise a gap would remain below the block)
        auto bottomAt = [&](double y0, double y1, double half) {
            double z = 1e30;
            for (const double y : {y0, (y0 + y1) / 2, y1})
                for (const double x : {-half, -half / 2, 0.0, half / 2, half}) z = std::min(z, hullTopAt(pr, x, y));
            return z - 1;
        };
        const double pitch = (mo.yFront - mo.yBack) / mo.cylinders;
        auto block = [&](double y0, double y1, double z0, double hb, double z1, double ht, const MeshFace& st) {
            buildBlock(b, {Vec3{-hb, y0, z0}, Vec3{hb, y0, z0}, Vec3{hb, y1, z0}, Vec3{-hb, y1, z0}, Vec3{-ht, y0, z1}, Vec3{ht, y0, z1}, Vec3{ht, y1, z1},
                           Vec3{-ht, y1, z1}},
                       st);
        };
        for (int k = 0; k < mo.cylinders; ++k) {
            const double y = mo.yFront - pitch * (k + 0.5), y0 = y - mo.cylLength / 2, y1 = y + mo.cylLength / 2;
            block(y0, y1, bottomAt(y0, y1, mo.halfBottom), mo.halfBottom, mo.cylTop, mo.halfTop, cyl);
        }
        // core between the cylinders (crankcase/water jacket): the gaps are only as deep as the distance to the core,
        // one cannot look through
        const double coreB = mo.halfBottom * mo.core, coreT = mo.halfTop * mo.core;
        block(mo.yBack, mo.yFront, bottomAt(mo.yBack, mo.yFront, coreB), coreB, mo.cylTop, coreT, cyl);
        block(mo.yBack, mo.headFront, mo.cylTop, mo.halfTop, mo.headTop, mo.halfTop * 0.8, head);
        const double yEnd = mo.yBack + pitch * 0.5 - mo.stubR; // collector at the rear to behind the last stub
        const Vec3 bend{mo.x, mo.bendY, mo.zAt(mo.bendY)}, rear{mo.x, yEnd, mo.zAt(yEnd)};
        // downpipe at the front into the fuselage, collector (overlapping by the radius at the bend), stubs
        buildStrut(b, {mo.x, mo.bendY, hullTopAt(pr, mo.x, mo.bendY) - 1}, bend + Vec3{0, 0, mo.pipeR}, pipe, mo.pipeR);
        buildStrut(b, bend + Vec3{0, mo.pipeR, 0}, rear, pipe, mo.pipeR);
        for (int k = 0; k < mo.cylinders; ++k) {
            const double y = mo.yFront - pitch * (k + 0.5);
            buildStrut(b, {mo.x, y, mo.headTop - 0.5}, {mo.x, y, mo.zAt(y)}, pipe, mo.stubR);
        }
        const double t = mo.stackThick / 2, xb = mo.x, xt = mo.stackTopX;
        const double zf = mo.zAt(mo.stackYFront), zb = mo.zAt(mo.stackYBack);
        buildBlock(b, {Vec3{xb - t, mo.stackYBack, zb}, Vec3{xb + t, mo.stackYBack, zb}, Vec3{xb + t, mo.stackYFront, zf}, Vec3{xb - t, mo.stackYFront, zf},
                       Vec3{xt - t, mo.stackTopYBack, mo.stackTopZ}, Vec3{xt + t, mo.stackTopYBack, mo.stackTopZ},
                       Vec3{xt + t, mo.stackTopYFront, mo.stackTopZ}, Vec3{xt - t, mo.stackTopYFront, mo.stackTopZ}},
                   pipe);
        note("Engine: " + std::to_string(mo.cylinders) + " cylinders to z" + std::to_string(int(mo.headTop)) + ", collector z" +
             std::to_string(int(mo.zAt(mo.bendY))) + ".." + std::to_string(int(mo.zAt(yEnd))));
    }
    if (tmpl && (tmpl->boxCount > 0 || tmpl->pipeCount > 0)) { // attached parts after the drawing
        for (std::size_t i = 0; i < tmpl->boxCount; ++i) {
            const AttachedBox& k = tmpl->boxes[i];
            MeshFace st;
            st.color = k.color;
            st.bias = 0.3;
            auto bottom = [&](double z, double y) { // to 1 unit below the lowest spot of the fuselage under it
                if (z > kDownToFuselage / 2) return z;
                double lo = 1e30;
                for (const double yy : {y, (k.y0 + k.y1) / 2})
                    for (const double xx : {k.xc - k.hw, k.xc - k.hw / 2, k.xc, k.xc + k.hw / 2, k.xc + k.hw}) lo = std::min(lo, hullTopAt(pr, xx, yy));
                return lo - 1;
            };
            const double zb0 = bottom(k.zb0, k.y0), zb1 = bottom(k.zb1, k.y1), ht = k.hwTop > 0 ? k.hwTop : k.hw;
            buildBlock(b, {Vec3{k.xc - k.hw, k.y0, zb0}, Vec3{k.xc + k.hw, k.y0, zb0}, Vec3{k.xc + k.hw, k.y1, zb1}, Vec3{k.xc - k.hw, k.y1, zb1},
                           Vec3{k.xc - ht, k.y0, k.zt0}, Vec3{k.xc + ht, k.y0, k.zt0}, Vec3{k.xc + ht, k.y1, k.zt1}, Vec3{k.xc - ht, k.y1, k.zt1}},
                       st);
        }
        for (std::size_t i = 0; i < tmpl->pipeCount; ++i) {
            const AttachedPipe& r = tmpl->pipes[i];
            MeshFace st;
            st.color = r.color;
            st.bias = 0.3;
            buildStrut(b, {r.x0, r.y0, r.z0}, {r.x1, r.y1, r.z1}, st, r.r);
        }
        note("Attached parts: " + std::to_string(tmpl->boxCount) + " boxes, " + std::to_string(tmpl->pipeCount) + " pipes");
    }
    // Fields on wings (template): like markings on the upper and lower side of the airfoil, with switch and alternative
    // of the wing (if the wing is broken, the field disappears with it).
    for (std::size_t i = 0; tmpl && i < tmpl->fieldCount; ++i) {
        const WingField& fd = tmpl->fields[i];
        const std::vector<Vec3> rect{{fd.x0, fd.y0, fd.z}, {fd.x1, fd.y0, fd.z}, {fd.x1, fd.y1, fd.z}, {fd.x0, fd.y1, fd.z}};
        const Surface* sf = surfaceUnder(rect);
        if (!sf) {
            note("Wing field without wing at x" + std::to_string(int(fd.x0)));
            continue;
        }
        MeshFace st = sf->style;
        st.color = fd.color;
        st.zone = -1;
        st.bias = 1.0;
        for (int side : {+1, -1})
            for (const auto& t : subdivide(rect, kDecalEdge)) {
                std::vector<std::uint32_t> v;
                for (const auto& q : t) {
                    const auto [fs, fy] = to2(*sf, q);
                    v.push_back(b.add(sf->onSurface(fs, fy, side, kDecalLift)));
                }
                b.face(std::move(v), sf->normalDir() * side, st, false);
            }
        note("Wing field: x" + std::to_string(int(fd.x0)) + ".." + std::to_string(int(fd.x1)) + " color " + std::to_string(fd.color));
    }
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || pi == spinner || pi == mgPart || (p.switchId == 0 && propRadius > 0)) continue;
        for (const Face& f : p.faces) {
            Vec3 wc;
            double wr;
            if (wheelOf(p, f, wc, wr)) {
                note("Wheel: part " + std::to_string(pi) + " x" + std::to_string(int(wc.x)) + " radius " + std::to_string(int(wr)));
                buildWheel(b, wc, wr, f.color1);
                continue;
            }
            const std::vector<Vec3> poly = polyOf(p, f);
            Plane pl;
            if (f.indices.size() >= 3 && f.zone >= 0 && planeOf(poly, pl)) continue; // already a surface
            if (std::find(roots.begin(), roots.end(), &f) != roots.end()) continue;
            if (f.indices.size() >= 3 && f.zone < 0) {
                if (const Surface* sf = surfaceUnder(poly)) { // cross or marking on a surface
                    int sides[2] = {+1, -1};
                    int n = 2;
                    if (f.normal >= 0) {
                        const double a = dot(pointOf(p, static_cast<std::size_t>(f.normal)), sf->normalDir());
                        sides[0] = a >= 0 ? +1 : -1;
                        n = 1;
                    }
                    note("Marking on surface: part " + std::to_string(pi) + " color " + std::to_string(f.color1));
                    for (int k = 0; k < n; ++k) {
                        const int side = sides[k];
                        addDecal(b, poly, p, f, sf->normalDir() * side, [&](Vec3 v) {
                            const auto [s, y] = to2(*sf, v);
                            return sf->onSurface(s, y, side, kDecalLift);
                        });
                    }
                    continue;
                }
                if (onHull(poly)) { // marking on the fuselage
                    note("Marking on the fuselage: part " + std::to_string(pi) + " color " + std::to_string(f.color1));
                    addDecal(b, poly, p, f, outwardOf(poly), ontoBody);
                    continue;
                }
            }
            if (f.indices.size() == 2) {
                MeshFace st;
                st.color = f.color1;
                st.zone = f.zone;
                st.switchId = p.switchId;
                st.group = f.group;
                if (std::find(dataWires.begin(), dataWires.end(), std::pair{pi, f.color1}) != dataWires.end()) {
                    st.wire = true; // bracing wire from the original, 1 pixel
                    st.v = {b.add(poly[0]), b.add(poly[1])};
                    b.m.faces.push_back(std::move(st));
                    ++wireCount;
                } else {
                    // Template: struts running almost lengthwise (tail struts of the Halberstadt) as a thin tube as in
                    // the drawing (15 pixels wide there, radius 1.4); the streamlined section would stand across.
                    const Vec3 dir = poly[1] - poly[0];
                    const bool lengthwise = std::abs(dir.y) > 0.7 * std::sqrt(dot(dir, dir));
                    buildStrut(b, poly[0], poly[1], st, tmpl && lengthwise ? kBraceTube : 0);
                    ++strutCount;
                }
                continue;
            }
            if (stripStrut(p, f, poly)) {
                ++strutCount;
                continue;
            }
            note("unchanged: part " + std::to_string(pi) + " face @" + std::to_string(f.offset) + " corners " +
                 std::to_string(f.indices.size()) + " color " + std::to_string(f.color1) + " zone " + std::to_string(f.zone));
            copyFace(b, p, f);
        }
        for (const Disc& c : p.discs) b.m.discs.push_back({b.add(pointOf(p, c.point)), double(c.radius), c.color, -1, 0});
    }
    note("Struts " + std::to_string(strutCount) + ", wires from the original " + std::to_string(wireCount));

    // Bracing wires (not in the data; ASSUMPTION after the usual pattern of a braced biplane): attachment points are
    // the ends of the struts from the original. On each side flying wires run from the lower wing at the fuselage to
    // the upper ends of the interplane struts, landing wires from the upper ends of the cabane struts to the feet of
    // the interplane struts; between the front landing gear struts there is a cross.
    double upper = -1e30, lower = 1e30;
    for (const auto& [k, sf] : surfaces)
        if (sf.wing && k.group == 0) upper = std::max(upper, sf.plane), lower = std::min(lower, sf.plane);
    if (cantilever || !dataWires.empty()) {
        note(cantilever ? "Wires: none (cantilever)" : "Wires: from the original");
    } else if (upper > lower) {
        struct End {
            Vec3 p;
            std::int16_t sw;
        };
        std::vector<End> strutTop, strutFoot, cabaneTop, gearTop, gearFoot;
        struct Strut {
            End top, foot;
        };
        std::vector<Strut> struts; // interplane struts as pairs (upper and lower end)
        auto addEnd = [](std::vector<End>& list, End e) { // shared ends (V struts) only once
            for (const End& o : list)
                if (dot(o.p - e.p, o.p - e.p) < 0.25) return;
            list.push_back(e);
        };
        for (const Part& p : d.parts) {
            if (p.switchId == 0) continue;
            for (const Face& f : p.faces) {
                if (f.indices.size() != 2 || f.group != 0) continue;
                Vec3 a = pointOf(p, f.indices[0]), c = pointOf(p, f.indices[1]);
                if (a.z < c.z) std::swap(a, c); // a is the upper one
                if (std::abs(a.z - upper) < 4 && std::abs(c.z - lower) < 4 && std::abs(a.x) > 60) {
                    addEnd(strutTop, {a, p.switchId});
                    addEnd(strutFoot, {c, p.switchId});
                    bool seen = false;
                    for (const Strut& s : struts) seen = seen || (dot(s.top.p - a, s.top.p - a) < 0.25 && dot(s.foot.p - c, s.foot.p - c) < 0.25);
                    if (!seen) struts.push_back({{a, p.switchId}, {c, p.switchId}});
                } else if (std::abs(a.z - upper) < 4 && c.z < upper - 20 && std::abs(c.x) < 60) {
                    addEnd(cabaneTop, {a, p.switchId});
                } else if (c.z < bodyBottom - 20) {
                    gearTop.push_back({a, p.switchId});
                    gearFoot.push_back({c, p.switchId});
                }
            }
        }
        note("Wires: planes z" + std::to_string(int(lower)) + "/" + std::to_string(int(upper)) + ", interplane struts " + std::to_string(strutTop.size()) +
             "/" + std::to_string(strutFoot.size()) + ", cabane " + std::to_string(cabaneTop.size()) + ", landing gear " + std::to_string(gearTop.size()));
        auto wire = [&](Vec3 from, Vec3 to, std::int16_t sw) {
            MeshFace f;
            f.color = kWireColor;
            f.switchId = sw;
            f.wire = true;
            f.v = {b.add(from), b.add(to)};
            b.m.faces.push_back(std::move(f));
        };
        // Per side: bays by the distance of the struts from the center (groups within 20 units); in the inner bay
        // flying wires from the side of the fuselage to the upper ends and landing wires from the cabane to the feet,
        // in every further bay a cross between the struts of the same plane (front/rear: nearest y). Model: front view
        // of the Halberstadt D. II (one cross per bay and side); before that, wires ran from the fuselage and the
        // cabane to all struts.
        int dataWiresBuilt = 0;
        for (const double side : {-1.0, 1.0}) {
            std::vector<std::vector<const Strut*>> bays;
            std::vector<const Strut*> mine;
            for (const Strut& s : struts)
                if ((s.top.p.x < 0) == (side < 0)) mine.push_back(&s);
            std::sort(mine.begin(), mine.end(), [](const Strut* l, const Strut* r) { return std::abs(l->top.p.x) < std::abs(r->top.p.x); });
            for (const Strut* s : mine) {
                if (bays.empty() || std::abs(s->top.p.x) - std::abs(bays.back().front()->top.p.x) > 20) bays.emplace_back();
                bays.back().push_back(s);
            }
            if (bays.empty()) continue;
            auto nearestY = [](const std::vector<const Strut*>& bay, double y) {
                const Strut* best = bay.front();
                for (const Strut* s : bay)
                    if (std::abs(s->top.p.y - y) < std::abs(best->top.p.y - y)) best = s;
                return best;
            };
            for (const Strut* s : bays.front()) wire(fuselageSide(pr, s->top.p.y, lower, side), s->top.p, s->top.sw), ++dataWiresBuilt;
            std::vector<const End*> cab;
            for (const End& c : cabaneTop)
                if ((c.p.x < 0) == (side < 0)) cab.push_back(&c);
            if (cab.size() == bays.front().size()) { // one cabane end per plane
                for (const End* c : cab) wire(c->p, nearestY(bays.front(), c->p.y)->foot.p, nearestY(bays.front(), c->p.y)->foot.sw), ++dataWiresBuilt;
            } else {
                for (const End* c : cab)
                    for (const Strut* s : bays.front()) wire(c->p, s->foot.p, s->foot.sw), ++dataWiresBuilt;
            }
            for (std::size_t k = 1; k < bays.size(); ++k)
                for (const Strut* s : bays[k]) {
                    const Strut* in = nearestY(bays[k - 1], s->top.p.y);
                    wire(in->foot.p, s->top.p, s->top.sw);
                    wire(in->top.p, s->foot.p, s->foot.sw);
                    dataWiresBuilt += 2;
                }
        }
        note("Wires at the struts: " + std::to_string(dataWiresBuilt));
        // foremost landing gear strut per side
        auto frontGear = [&](bool left) {
            int best = -1;
            for (std::size_t i = 0; i < gearTop.size(); ++i)
                if ((gearTop[i].p.x < 0) == left && (best < 0 || gearTop[i].p.y > gearTop[static_cast<std::size_t>(best)].p.y)) best = static_cast<int>(i);
            return best;
        };
        const int gl = frontGear(true), gr = frontGear(false);
        if (gl >= 0 && gr >= 0) {
            wire(gearTop[static_cast<std::size_t>(gl)].p, gearFoot[static_cast<std::size_t>(gr)].p, -1);
            wire(gearTop[static_cast<std::size_t>(gr)].p, gearFoot[static_cast<std::size_t>(gl)].p, -1);
        }
    }
    return b.finish();
}

} // namespace rb
