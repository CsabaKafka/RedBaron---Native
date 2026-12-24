// Check values for the original data. The values are fixed and are never adjusted.
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string_view>

#include "audio/enginesound.h"
#include "formats/archive.h"
#include "formats/aces.h"
#include "formats/chunk.h"
#include "formats/fighters.h"
#include "formats/font.h"
#include "formats/image.h"
#include "formats/model.h"
#include "formats/sound.h"
#include "formats/world.h"
#include "render/framebuffer.h"
#include "render/mesh.h"

using namespace rb;

extern int (*g_precheck)();

namespace {

std::filesystem::path gameDir() {
    if (const char* e = std::getenv("RB_GAME_DIR")) return e;
    return RB_GAME_DIR;
}

const int registered = [] {
    g_precheck = [] {
        if (std::filesystem::exists(gameDir() / "VOLUME.RMF")) return 0;
        std::cout << "Game data not found, test skipped: " << gameDir().string() << "\n";
        return 77;
    };
    return 0;
}();

const GameData& game() {
    static const GameData g(gameDir());
    return g;
}

Bytes joined(const std::vector<Image>& v) {
    Bytes b;
    for (const auto& i : v) b.insert(b.end(), i.pixels.begin(), i.pixels.end());
    return b;
}

} // namespace

TEST_CASE("Container") {
    const auto& g = game();
    CHECK(g.entryCount() == 319);
    CHECK(g.uniqueCount() == 316);
    REQUIRE(g.volumes().size() == 8);
    CHECK(g.volumes()[7].name == "VOLUME.008");
    CHECK(g.volumes()[7].entries == 0);
    struct { const char* name; std::size_t size; std::uint32_t crc; } raw[] = {
        {"FONT4.FNT", 47, 0x7A5F5AD7}, {"MAINMENU.PAL", 784, 0xE58652AB},
        {"TERR5.WLD", 7600, 0xC3F47840}, {"FOKDR1.TBL", 6690, 0xB939C35A}};
    for (const auto& t : raw) {
        CAPTURE(t.name);
        const auto d = g.load(t.name, Source::Volume);
        CHECK(d.size() == t.size);
        CHECK(crc32(d) == t.crc);
    }
}

TEST_CASE("Loose files take precedence, both sources can be read") {
    const auto& g = game();
    CHECK(g.resolve("HEADS.BMP", Source::Auto) == Source::Loose);
    CHECK(g.load("heads.bmp").size() == 58112);
    CHECK(g.load("HEADS.BMP", Source::Volume).size() == 45487);
    CHECK_THROWS_AS(g.load("GIBTSNICHT.XYZ"), FormatError);
    CHECK_THROWS_AS(g.load("MAINMENU.SCR", Source::Loose), FormatError);
}

TEST_CASE("Decoded images") {
    struct { const char* name; Source s; std::size_t frames, size; std::uint32_t crc; } t[] = {
        {"MAINMENU.SCR", Source::Volume, 1, 64000, 0xDFBBAA85},
        {"BALLBUST.SCR", Source::Volume, 1, 64000, 0xF01524FD},
        {"GAUGES.BMP", Source::Volume, 9, 16712, 0x3766A9A4},
        {"SE-PICT1.BMP", Source::Volume, 4, 56448, 0xD1DAFF6E},
        {"HEADS.BMP", Source::Volume, 21, 86016, 0xCCC82BFE},
        {"HEADS.BMP", Source::Loose, 27, 110592, 0xC9C9C6DB}};
    for (const auto& c : t) {
        CAPTURE(c.name);
        const auto im = parseImageFile(game().load(c.name, c.s));
        CHECK(im.size() == c.frames);
        const auto px = joined(im);
        CHECK(px.size() == c.size);
        CHECK(crc32(px) == c.crc);
    }
}

TEST_CASE("All SCR, BMP, PAL and FNT files can be read") {
    const auto& g = game();
    int scr = 0, bmp = 0;
    for (const auto& n : listImages(g)) {
        CAPTURE(n);
        CHECK(n != "INSTALL.SCR");
        REQUIRE(g.inVolume(n));
        CHECK_NOTHROW(parseImageFile(g.load(n, Source::Volume)));
        CHECK_NOTHROW(parsePalette(g.load(defaultPalette(g, n).name)));
        (n.ends_with(".SCR") ? scr : bmp)++;
    }
    CHECK(scr == 20);
    CHECK(bmp == 40);
    CHECK(g.list(".PAL").size() == 35);
    for (const auto& n : g.list(".PAL")) CHECK_NOTHROW(parsePalette(g.load(n)));
    CHECK(g.list(".FNT").size() == 7);
    for (const auto& n : g.list(".FNT")) CHECK_NOTHROW(parseFont(g.load(n)));
}

TEST_CASE("Models: parts/faces per detail level") {
    using V = std::vector<std::pair<std::size_t, std::size_t>>;
    const std::pair<const char*, V> t[] = {
        {"FOKDR1", {{4, 7}, {7, 7}, {12, 39}, {26, 132}}},
        {"CAMEL", {{3, 3}, {5, 6}, {11, 29}, {22, 112}}},
        {"GOTHA", {{1, 6}, {10, 22}, {14, 64}, {23, 121}}},
        {"ZEPPELIN", {{1, 2}, {9, 34}, {23, 162}}},
        {"SIEMENS", {{1, 6}, {6, 6}, {15, 49}, {20, 89}}}};
    for (const auto& [name, want] : t) {
        CAPTURE(name);
        V got;
        for (const auto& d : loadModel(game(), name).model.details) got.emplace_back(d.parts.size(), d.faceCount());
        CHECK(got == want);
    }
}

// Refined model of the Albatros D. III: many faces, same dimensions and livery zones as the finest detail level; Allied
// models stay unchanged for now.
TEST_CASE("Refined model: Albatros D. III") {
    const Model m = loadModel(game(), "ALBA_D3").model;
    const auto mesh = remodel("ALBA_D3", m);
    REQUIRE(mesh);
    CHECK_FALSE(remodel("CAMEL", loadModel(game(), "CAMEL").model));
    CHECK(mesh->faces.size() > 3000u);
    CHECK(mesh->nrm.size() == mesh->pos.size());
    // extent of the visible faces (alternative 0) against the original
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    std::set<int> zones;
    double propRadius = 0; // arc strokes of the original around the hub (x 0, z 4)
    for (const Part& p : m.details.back().parts)
        for (const Face& f : p.faces) {
            if (f.group != 0) continue;
            if (p.switchId == 0) { // propeller: checked separately
                for (auto i : f.indices) propRadius = std::max(propRadius, std::hypot(double(p.points[i].x), p.points[i].z - 4.0));
                continue;
            }
            zones.insert(f.zone);
            for (auto i : f.indices) {
                const double c[3] = {double(p.points[i].x), double(p.points[i].y), double(p.points[i].z)};
                for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], c[k]), hi[k] = std::max(hi[k], c[k]);
            }
        }
    double mlo[3] = {1e9, 1e9, 1e9}, mhi[3] = {-1e9, -1e9, -1e9};
    std::set<int> meshZones;
    int smooth = 0, tire = 0, wires = 0, struts = 0, strutFaces = 0;
    double bladeRadius = 0;
    for (const MeshFace& f : mesh->faces) {
        for (auto i : f.v) REQUIRE(i < mesh->pos.size());
        if (f.group != 0) continue;
        tire += f.color == 67;
        wires += f.wire;
        struts += f.thin && f.color != 67; // without parts attached after the drawing (exhaust, water pipe, color 67)
        strutFaces += f.smooth && (f.color == 120 || f.color == 70);
        if (f.wire) // Wires end at the side of the fuselage, struts or landing gear, never in the middle of the
                    // fuselage
            for (auto i : f.v) CHECK(std::abs(mesh->pos[i].x) > 20);
        if (f.color == 40) { // propeller blades (wood)
            for (auto i : f.v) bladeRadius = std::max(bladeRadius, std::hypot(mesh->pos[i].x, mesh->pos[i].z - 4.0));
            continue;
        }
        meshZones.insert(f.zone);
        if (f.smooth) {
            ++smooth;
            for (auto i : f.v) CHECK(std::abs(std::sqrt(dot(mesh->nrm[i], mesh->nrm[i])) - 1) < 1e-6);
        }
        for (auto i : f.v) {
            const double c[3] = {mesh->pos[i].x, mesh->pos[i].y, mesh->pos[i].z};
            for (int k = 0; k < 3; ++k) mlo[k] = std::min(mlo[k], c[k]), mhi[k] = std::max(mhi[k], c[k]);
        }
    }
    CHECK(smooth > 2000);
    CHECK(tire > 2 * 24 * 10);          // two wheels with a tire
    CHECK(wires == 10);                 // 2 flying and 2 landing wires per side, cross at the landing gear
    CHECK(struts == 12);                // all lines of the original (interplane, cabane and landing gear struts)
    CHECK(strutFaces == 12 * 12);       // one tube with 12 side faces per strut
    CHECK(std::abs(bladeRadius - propRadius) < 0.03 * propRadius);
    CHECK(meshZones == zones);
    for (int k = 0; k < 3; ++k) {
        CAPTURE(k);
        CHECK(std::abs(mlo[k] - lo[k]) <= 8);
        CHECK(std::abs(mhi[k] - hi[k]) <= 8);
    }
}

// For now only Albatros D. II, D. III, the Eindecker and the Halberstadt D. II (after the three-view drawings) are
// shown refined; the others are added one by one. The rebuild of all German airplanes (forced as with --dump-model)
// stays checked: same extent and livery zones as the original (without the propeller), two wheels with tires, all lines
// as a strut or wire. Bracing wires: from the original for the Eindecker, none for the cantilever Fokker Dr. I, D. VII
// and D. VIII; for the Halberstadt after the front view one cross per bay and side (16) and two at the landing gear.
TEST_CASE("Refined models: all German airplanes") {
    const std::pair<const char*, int> planes[] = {{"FOKE3", 12}, {"HALBD2", 18}, {"ALBA_D2", -1}, {"ALBA_D3", 10}, {"ALBA_D5", 10},
                                                  {"PFALZ", -1},  {"FOKDR1", 0},  {"FOKD7", 0},    {"SIEMENS", -1}, {"FOKD8", 0}};
    for (const auto& [name, expectWires] : planes) {
        const std::string label = name;
        CAPTURE(label);
        const Model m = loadModel(game(), name).model;
        const bool shown = std::string_view(name) == "ALBA_D2" || std::string_view(name) == "ALBA_D3" || std::string_view(name) == "FOKE3" ||
                           std::string_view(name) == "HALBD2";
        CHECK(remodel(name, m).has_value() == shown);
        const auto mesh = remodel(name, m, true);
        REQUIRE(mesh);
        CHECK(mesh->faces.size() > 3000u);
        REQUIRE(mesh->nrm.size() == mesh->pos.size());
        double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
        std::set<int> zones;
        for (const Part& p : m.details.back().parts)
            for (const Face& f : p.faces) {
                if (f.group != 0 || p.switchId == 0) continue;
                zones.insert(f.zone);
                for (auto i : f.indices) {
                    const double c[3] = {double(p.points[i].x), double(p.points[i].y), double(p.points[i].z)};
                    for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], c[k]), hi[k] = std::max(hi[k], c[k]);
                }
            }
        double mlo[3] = {1e9, 1e9, 1e9}, mhi[3] = {-1e9, -1e9, -1e9};
        std::set<int> meshZones;
        int tire = 0, wires = 0, blades = 0, badNormals = 0;
        for (const MeshFace& f : mesh->faces) {
            for (auto i : f.v) REQUIRE(i < mesh->pos.size());
            if (f.group != 0) continue;
            tire += f.color == 67;
            wires += f.wire;
            if (f.color == 40 && f.smooth) { // propeller blades
                ++blades;
                continue;
            }
            if (f.color == 65 && !f.wire && f.smooth) continue; // propeller shaft and hub (without spinner)
            meshZones.insert(f.zone);
            if (f.smooth)
                for (auto i : f.v) badNormals += std::abs(std::sqrt(dot(mesh->nrm[i], mesh->nrm[i])) - 1) > 1e-6;
            for (auto i : f.v) {
                const double c[3] = {mesh->pos[i].x, mesh->pos[i].y, mesh->pos[i].z};
                for (int k = 0; k < 3; ++k) mlo[k] = std::min(mlo[k], c[k]), mhi[k] = std::max(mhi[k], c[k]);
            }
        }
        CHECK(badNormals == 0);
        CHECK(tire > 2 * 24 * 10);
        CHECK(blades > 100);
        if (expectWires >= 0) CHECK(wires == expectWires);
        else CHECK(wires >= 10);
        CHECK(meshZones == zones);
        for (int k = 0; k < 3; ++k) {
            CAPTURE(k);
            CHECK(std::abs(mlo[k] - lo[k]) <= 8);
            CHECK(std::abs(mhi[k] - hi[k]) <= 8);
        }
    }
}

// Box fuselage: Fokker Eindecker and Dr. I did not have a round fuselage. Behind the cowling the corners of the
// original fuselage (zone 4) lie on the new mesh, shaded flat there. According to the drawing the Eindecker is round to
// y = -30 and a box only from y = -94 on: measured there. The Dr. I is not shown yet (see above), so its rebuild is
// forced. Cross-check: with the round fuselage of the Albatros D. III they are clearly off.
TEST_CASE("Refined models: box fuselage of Eindecker and Dr. I") {
    auto cornerGap = [](const char* name, double boxFrom, int& flat) {
        const Model m = loadModel(game(), name).model;
        const auto mesh = remodel(name, m, true);
        REQUIRE(mesh);
        // fuselage as in remodel: part without switch that has the most faces in zone 4
        const Part* body = nullptr;
        int most = 0;
        for (const Part& p : m.details.back().parts) {
            int n = 0;
            for (const Face& f : p.faces) n += p.switchId == -1 && f.group == 0 && f.zone == 4 && f.indices.size() >= 3;
            if (n > most) most = n, body = &p;
        }
        REQUIRE(body);
        double cowl = 1e9, tail = 1e9;
        for (const Face& f : body->faces)
            for (auto i : f.indices) {
                tail = std::min(tail, double(body->points[i].y));
                if (f.zone == 5) cowl = std::min(cowl, double(body->points[i].y));
            }
        // Box corners: points of zone 4 faces away from the cowling and the tail that lie, within their section (points
        // with the same y), both at the very outside and at the very top or bottom. A round cross section would be
        // about 10 units off there. Measured in the section (x, z) to mesh points at most 4 units in front or behind
        // (the rings are 8 units apart), averaged over all corners.
        auto boxCorner = [&](const Point3& q) {
            int w = 0, lo = q.z, hi = q.z;
            for (const Face& f : body->faces)
                for (auto i : f.indices)
                    if (f.zone == 4 && body->points[i].y == q.y) {
                        w = std::max(w, std::abs(int(body->points[i].x)));
                        lo = std::min(lo, int(body->points[i].z));
                        hi = std::max(hi, int(body->points[i].z));
                    }
            return std::abs(q.x) == w && (q.z == lo || q.z == hi);
        };
        double sum = 0;
        int corners = 0;
        for (const Face& f : body->faces) {
            if (f.zone != 4 || f.group != 0 || f.indices.size() < 3) continue;
            for (auto i : f.indices) {
                const Point3& q = body->points[i];
                if (q.y > std::min(cowl - 30, boxFrom) || q.y < tail + 60 || std::abs(q.x) < 10 || !boxCorner(q)) continue;
                double best = 1e9;
                for (const Vec3& v : mesh->pos)
                    if (std::abs(v.y - q.y) <= 4) best = std::min(best, std::hypot(v.x - q.x, v.z - q.z));
                sum += best;
                ++corners;
            }
        }
        REQUIRE(corners >= 4);
        flat = 0;
        for (const MeshFace& f : mesh->faces) flat += f.zone == 4 && f.v.size() == 4 && !f.smooth;
        return sum / corners;
    };
    int flat = 0;
    for (const auto& [name, boxFrom] : {std::pair{"FOKE3", -94.0}, std::pair{"FOKDR1", 1e9}}) {
        const std::string label = name;
        CAPTURE(label);
        const double gap = cornerGap(name, boxFrom, flat);
        MESSAGE(name << ": mean distance of the box corners " << gap);
        CHECK(gap < 2);
        CHECK(flat > 300);
    }
    // The round fuselages stay smoothly shaded.
    const auto alba = remodel("ALBA_D3", loadModel(game(), "ALBA_D3").model);
    REQUIRE(alba);
    int albaFlat = 0;
    for (const MeshFace& f : alba->faces) albaFlat += f.zone == 4 && f.v.size() == 4 && !f.smooth;
    CHECK(albaFlat == 0);
}

// Fokker Eindecker after the three-view drawing: dimensions from the game, shapes from the drawing (section A-A,
// airfoil D-D, round outlines of the tail).
TEST_CASE("Refined models: Eindecker after the three-view drawing") {
    const Model m = loadModel(game(), "FOKE3").model;
    const auto mesh = remodel("FOKE3", m);
    REQUIRE(mesh);
    // Section A-A (y = 38, original: half width 31, z -14..35): a circle at the top, flat at the bottom.
    double top = -1e9, bot = 1e9, wMax = 0;
    std::vector<Vec3> ring;
    for (const MeshFace& f : mesh->faces) {
        if (f.zone != 4 && f.zone != 5) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (std::abs(p.y - 38) > 4) continue;
            ring.push_back(p);
            top = std::max(top, p.z);
            bot = std::min(bot, p.z);
            wMax = std::max(wMax, std::abs(p.x));
        }
    }
    REQUIRE(ring.size() > 20);
    CHECK(std::abs(wMax - 31) < 3);
    CHECK(std::abs(top - 35) < 3);
    auto widthAt = [&](double z) {
        double w = 0;
        for (const Vec3& p : ring)
            if (std::abs(p.z - z) < 1.5) w = std::max(w, std::abs(p.x));
        return w;
    };
    // circle: 0.3 radii below the top only 71 % of the width (a box would have the full width).
    const double upper = widthAt(top - 0.3 * wMax) / wMax;
    MESSAGE("A-A: width 0.3 radii below the top " << upper << ", at the bottom " << widthAt(bot + 1) / wMax);
    CHECK(upper > 0.6);
    CHECK(upper < 0.82);
    CHECK(widthAt(bot + 1) / wMax > 0.75); // flat bottom, no point
    // Airfoil D-D: height of the wing section (camber and thickness) at half span.
    double zlo = 1e9, zhi = -1e9, ylo = 1e9, yhi = -1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.zone != 2 || f.group != 0) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (std::abs(p.x - 200) > 6) continue;
            zlo = std::min(zlo, p.z), zhi = std::max(zhi, p.z), ylo = std::min(ylo, p.y), yhi = std::max(yhi, p.y);
        }
    }
    REQUIRE(yhi - ylo > 90);
    const double rel = (zhi - zlo) / (yhi - ylo);
    MESSAGE("D-D: height of the airfoil " << rel << " chords");
    CHECK(rel > 0.06);
    CHECK(rel < 0.08);
    // Round rudder: the corners of the original are rounded, the height stays.
    double rudderTop = -1e9, cornerGap = 1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.color != 80 || f.zone != -1) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (p.y > -320 || std::abs(p.x) > 3) continue;
            rudderTop = std::max(rudderTop, p.z);
            // also the corner at the seam between nonagon and triangle of the original (y -381, z 14)
            cornerGap = std::min({cornerGap, std::hypot(p.y + 346, p.z - 59), std::hypot(p.y + 367, p.z - 59), std::hypot(p.y + 381, p.z - 14)});
        }
    }
    CHECK(rudderTop > 56);
    CHECK(cornerGap > 0.25); // at -367 the outline bends by only 15 degrees, little rounding there
    // without a spinner closed at the front: front face in the color of the original at y = 63
    int cap = 0;
    for (const MeshFace& f : mesh->faces) {
        bool front = true;
        for (auto i : f.v) front = front && std::abs(mesh->pos[i].y - 63) < 1e-6;
        cap += front && f.facing.y > 0.99;
    }
    CHECK(cap >= 24);
    // propeller after the side view 6.4 units in front of the fuselage (y 63), on a shaft from y 62 on
    double bladeY = 0, axleLo = 1e9, axleHi = -1e9;
    int bladePts = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.color == 40 && f.smooth)
            for (auto i : f.v) bladeY += mesh->pos[i].y, ++bladePts;
        if (f.color == 65 && !f.wire && f.smooth)
            for (auto i : f.v) axleLo = std::min(axleLo, mesh->pos[i].y), axleHi = std::max(axleHi, mesh->pos[i].y);
    }
    REQUIRE(bladePts > 0);
    bladeY /= bladePts;
    CHECK(std::abs(bladeY - 69.4) < 0.5);
    CHECK(axleLo < 63);
    CHECK(axleHi > bladeY);
    // machine gun instead of the strip, part 12 (color 69, y -31..28, on top of the fuselage at z 35)
    double mgLo = 1e9, mgHi = -1e9, mgTop = -1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.color != 69) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            mgLo = std::min(mgLo, p.y), mgHi = std::max(mgHi, p.y), mgTop = std::max(mgTop, p.z);
        }
    }
    CHECK(std::abs(mgLo + 31) < 1);
    CHECK(mgHi > 28);
    CHECK(mgHi < 33);
    CHECK(mgTop > 39);
}

// Halberstadt D. II after the three-view drawing: cross sections A-A, B-B, C-C, airfoil D-D, propeller with hub in
// front of the nose, tail struts as thin tubes.
TEST_CASE("Refined models: Halberstadt D. II after the three-view drawing") {
    const Model m = loadModel(game(), "HALBD2").model;
    const auto mesh = remodel("HALBD2", m);
    REQUIRE(mesh);
    // fuselage ring at y (mesh points of zones 4 and 5 within 4 units)
    struct Ring {
        double top = -1e9, bot = 1e9, w = 0;
        std::vector<Vec3> pts;
        double widthAt(double z) const {
            double r = 0;
            for (const Vec3& p : pts)
                if (std::abs(p.z - z) < 1.5) r = std::max(r, std::abs(p.x));
            return r;
        }
    };
    auto ringAt = [&](double y) {
        Ring r;
        for (const MeshFace& f : mesh->faces) {
            if ((f.zone != 4 && f.zone != 5) || f.v.size() != 4) continue;
            for (auto i : f.v) {
                const Vec3 p = mesh->pos[i];
                if (std::abs(p.y - y) > 4) continue;
                r.pts.push_back(p);
                r.top = std::max(r.top, p.z), r.bot = std::min(r.bot, p.z), r.w = std::max(r.w, std::abs(p.x));
            }
        }
        REQUIRE(r.pts.size() > 20);
        return r;
    };
    // A-A (shape up to the cockpit, here at y 20): flat dome at the top (0.6 half widths high), round corners at the
    // bottom. A box would have the full width at the top and bottom.
    const Ring a = ringAt(20);
    const double aTop = a.widthAt(a.top - 0.3 * a.w) / a.w, aBot = a.widthAt(a.bot + 1) / a.w;
    MESSAGE("A-A: width 0.3 half widths below the top " << aTop << ", at the bottom " << aBot);
    CHECK(aTop > 0.75);
    CHECK(aTop < 0.95);
    CHECK(aBot < 0.85);
    // B-B (y -92): semicircle at the top, sharp corners at the bottom
    const Ring bb = ringAt(-92);
    const double bTop = bb.widthAt(bb.top - 0.3 * bb.w) / bb.w, bBot = bb.widthAt(bb.bot + 1) / bb.w;
    MESSAGE("B-B: width 0.3 half widths below the top " << bTop << ", at the bottom " << bBot);
    CHECK(bTop < 0.85);
    CHECK(bBot > 0.93);
    // C-C (y -250): box
    const Ring cc = ringAt(-250);
    CHECK(cc.widthAt(cc.top - 1) / cc.w > 0.93);
    CHECK(cc.widthAt(cc.bot + 1) / cc.w > 0.93);
    // airfoil D-D: height of the section of the upper wing at half span
    double zlo = 1e9, zhi = -1e9, ylo = 1e9, yhi = -1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.zone != 2 || f.group != 0) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (std::abs(p.x - 140) > 6) continue;
            zlo = std::min(zlo, p.z), zhi = std::max(zhi, p.z), ylo = std::min(ylo, p.y), yhi = std::max(yhi, p.y);
        }
    }
    REQUIRE(yhi - ylo > 60);
    const double rel = (zhi - zlo) / (yhi - ylo);
    MESSAGE("D-D: height of the airfoil " << rel << " chords");
    CHECK(rel > 0.055);
    CHECK(rel < 0.075);
    // propeller 8.1 units in front of the tip of the nose (y 86), hub radius 5.5
    double bladeY = 0, hubR = 0;
    int n = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.color == 40 && f.smooth)
            for (auto i : f.v) bladeY += mesh->pos[i].y, ++n;
        if (f.color == 65 && !f.wire && f.smooth)
            for (auto i : f.v) hubR = std::max(hubR, std::hypot(mesh->pos[i].x, mesh->pos[i].z));
    }
    REQUIRE(n > 0);
    CHECK(std::abs(bladeY / n - 94.1) < 1); // mean of the blade points, slightly behind the hub because of the pitch
    CHECK(std::abs(hubR - 5.5) < 0.6); // hub on the axis through z 0
    // tail struts (part 21, color 68): thin tube, all points close to the line of the original
    double far = 0;
    int brace = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.color != 68 || f.v.size() < 3) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            const Vec3 a0{0, -330, 46}, a1{p.x < 0 ? -12.0 : 12.0, -274, 4};
            const Vec3 d = a1 - a0;
            const double t = std::clamp(dot(p - a0, d) / dot(d, d), 0.0, 1.0);
            const Vec3 q = a0 + d * t - p;
            far = std::max(far, std::sqrt(dot(q, q)));
            ++brace;
        }
    }
    CHECK(brace > 0);
    CHECK(far < 1.5);
    // Nose closed up to the tip (y 86). Engine: cylinders (color 77) to z 25.3, band of heads (74) to z 28.7, both
    // between y 42.6 and 81.4 and at most 8 units off the center; exhaust (color 67 above the fuselage): downpipe at
    // the front at y 84, collector to behind the last cylinder, chimney to starboard up to z 70
    double noseY = -1e9, pipeFront = -1e9, pipeLo = 1e9, stackTop = -1e9, stackX = 1e9;
    double engLo = 1e9, engHi = -1e9, engX = 0, cylTop = -1e9, headTop = -1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.group != 0) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (f.zone == 4 || f.zone == 5) noseY = std::max(noseY, p.y);
            if ((f.color == 77 || f.color == 74) && f.zone < 0 && p.y > 30) {
                engLo = std::min(engLo, p.y), engHi = std::max(engHi, p.y), engX = std::max(engX, std::abs(p.x));
                (f.color == 77 ? cylTop : headTop) = std::max(f.color == 77 ? cylTop : headTop, p.z);
            }
            if (f.color != 67 || p.z < 20) continue;
            pipeFront = std::max(pipeFront, p.y);
            if (p.z > 30) pipeLo = std::min(pipeLo, p.y);
            stackTop = std::max(stackTop, p.z), stackX = std::min(stackX, p.x);
        }
    }
    MESSAGE("Nose to y " << noseY << ", engine y " << engLo << ".." << engHi << " x to " << engX << ", cylinders to z " << cylTop
                          << ", heads to z " << headTop << ", exhaust y " << pipeLo << ".." << pipeFront << " to z " << stackTop);
    CHECK(noseY > 85);
    CHECK(std::abs(engLo - 42.6) < 0.5);
    CHECK(std::abs(engHi - 81.4) < 0.5);
    CHECK(engX < 8.01);
    CHECK(std::abs(cylTop - 25.3) < 0.1);
    CHECK(std::abs(headTop - 28.7) < 0.1);
    CHECK(std::abs(pipeFront - 84.3) < 2);
    CHECK(pipeLo < 45);
    CHECK(std::abs(stackTop - 70) < 1);
    CHECK(stackX > 0);
    // machine gun to starboard on the shoulder (front view: x 15.8, jacket 3.9 thick), from its base in the side view
    // (y 10.7) to the front of the foremost cylinder, with a bracket to the engine block
    double mgLo = 1e9, mgHi = -1e9, mgXlo = 1e9, mgXhi = -1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.color != 69 || f.group != 0) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            mgLo = std::min(mgLo, p.y), mgHi = std::max(mgHi, p.y), mgXlo = std::min(mgXlo, p.x), mgXhi = std::max(mgXhi, p.x);
        }
    }
    MESSAGE("MG y " << mgLo << ".." << mgHi << ", x " << mgXlo << ".." << mgXhi);
    CHECK(std::abs(mgLo - 10.7) < 0.1);
    CHECK(mgHi > 75);
    CHECK(mgHi < 80);
    CHECK(mgXhi < 15.8 + 2.6 + 0.1);
    CHECK(mgXlo < 8); // bracket into the engine block
}

// Albatros D. II after the three-view drawing: sections A-A (circle) and B-B (half an ellipse at the top, flat arc at
// the bottom), airfoil D-D, pointed spinner, two guns, tank, radiators, exhaust.
TEST_CASE("Refined models: Albatros D. II after the three-view drawing") {
    const Model m = loadModel(game(), "ALBA_D2").model;
    const auto mesh = remodel("ALBA_D2", m);
    REQUIRE(mesh);
    auto ringAt = [&](double y) { // fuselage points at y (zone 4, at the top front the colors 65 and 68 of the
                                  // original)
        std::vector<Vec3> pts;
        double top = -1e9, bot = 1e9, w = 0;
        for (const MeshFace& f : mesh->faces) {
            if ((f.zone != 4 && !(f.zone < 0 && (f.color == 65 || f.color == 68) && f.smooth)) || f.v.size() != 4) continue;
            for (auto i : f.v) {
                const Vec3 p = mesh->pos[i];
                if (std::abs(p.y - y) > 4) continue;
                pts.push_back(p);
                top = std::max(top, p.z), bot = std::min(bot, p.z), w = std::max(w, std::abs(p.x));
            }
        }
        REQUIRE(pts.size() > 20);
        auto widthAt = [&](double z) {
            double r = 0;
            for (const Vec3& p : pts)
                if (std::abs(p.z - z) < 1.5) r = std::max(r, std::abs(p.x));
            return r / w;
        };
        return std::array<double, 3>{widthAt(top - 0.3 * w), widthAt(bot + 0.1 * w), w};
    };
    // Width in the band +-1.5 around the measured height (the widest point counts). A-A (y 80): circle, 0.3 half widths
    // below the top 0.71 wide (about 0.77 with the band). B-B (y -96): half an ellipse 0.9 high at the top (0.74, 0.79
    // with the band), arc 0.4 high at the bottom (0.66 at 0.1 above the lower edge, 0.78 with the band); a box would
    // have the full width at the bottom.
    const auto a = ringAt(80);
    const auto bb = ringAt(-96);
    MESSAGE("A-A: " << a[0] << " / " << a[1] << ", B-B: " << bb[0] << " / " << bb[1]);
    CHECK(std::abs(a[0] - 0.77) < 0.05);
    CHECK(std::abs(a[1] - 0.5) < 0.06); // circle: 0.44 at 0.1 above the lower edge, about 0.54 with the band
    CHECK(std::abs(bb[0] - 0.79) < 0.05);
    CHECK(std::abs(bb[1] - 0.78) < 0.05);
    // airfoil D-D: height of the section of the upper wing at half span (4.5 % thick, 4.7 % camber)
    double zlo = 1e9, zhi = -1e9, ylo = 1e9, yhi = -1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.zone != 2 || f.group != 0) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (std::abs(p.x - 160) > 6) continue;
            zlo = std::min(zlo, p.z), zhi = std::max(zhi, p.z), ylo = std::min(ylo, p.y), yhi = std::max(yhi, p.y);
        }
    }
    REQUIRE(yhi - ylo > 40);
    const double rel = (zhi - zlo) / (yhi - ylo);
    MESSAGE("D-D: height of the airfoil " << rel << " chords");
    CHECK(rel > 0.06);
    CHECK(rel < 0.085);
    // Spinner (zone 5) pointed: tip at y 117, 3 units behind it at most 0.45 of the base radius. Front view: spinner
    // radius 21 inside the ring of the cowling (up to 26): flat quads at the base of the spinner between spinner and
    // front fuselage ring, in the color of the front original face (zone 5)
    double baseY = 1e9;
    for (const MeshFace& f : mesh->faces)
        if (f.zone == 5)
            for (auto i : f.v) baseY = std::min(baseY, mesh->pos[i].y);
    auto atBase = [&](const MeshFace& f) {
        return std::all_of(f.v.begin(), f.v.end(), [&](auto i) { return std::abs(mesh->pos[i].y - baseY) < 0.01; });
    };
    double tipY = -1e9, base = 0, near = 0, ringIn = 1e9, ringOut = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.v.size() == 4 && atBase(f)) {
            for (auto i : f.v) {
                const double r = std::hypot(mesh->pos[i].x, mesh->pos[i].z - 3.5);
                ringIn = std::min(ringIn, r), ringOut = std::max(ringOut, r);
            }
            continue;
        }
        if (f.zone != 5) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            tipY = std::max(tipY, p.y);
            const double r = std::hypot(p.x, p.z - 3.5);
            if (p.y < baseY + 0.01) base = std::max(base, r);
            if (p.y > 114) near = std::max(near, r);
        }
    }
    MESSAGE("Spinner to y " << tipY << ", radius at the rear " << base << ", 3 behind the tip " << near);
    MESSAGE("Cowling ring: radius " << ringIn << " to " << ringOut);
    CHECK(std::abs(tipY - 117) < 0.5);
    CHECK(near < 0.45 * base);
    CHECK(ringOut > ringIn);
    CHECK(ringIn < base); // on the inside the ring joins the spinner (both not quite round)
    CHECK(std::abs(base / ringOut - 21.0 / 26) < 0.06);
    CHECK(std::abs(ringIn / ringOut - 21.0 / 26) < 0.06);
    // Sideways positions of the front view stretched with the width of the fuselage (drawing +-30.5, game +-36: 1.18):
    // two guns (color 69) at x +-12.5, jacket around z 41; tank (74) to z 59; radiators (70) on both sides to x 52.9;
    // exhaust (67) to starboard to x 57.8 (center of the pipe)
    double mgL = 0, mgR = 0, mgTop = -1e9, tank = -1e9, rad = 0, radN = 0, exh = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.group != 0) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (f.color == 69) (p.x < 0 ? mgL : mgR) += 1, mgTop = std::max(mgTop, p.z);
            if (f.color == 74) tank = std::max(tank, p.z);
            if (f.color == 70 && f.v.size() > 2 && std::all_of(f.v.begin(), f.v.end(), [&](auto j) { return mesh->pos[j].z < 20.5; }))
                rad = std::max(rad, p.x), radN = std::min(radN, p.x); // radiators, not the cabane struts of the same
                                                                      // color
            if (f.color == 67 && p.z > 20) exh = std::max(exh, p.x);
        }
    }
    MESSAGE("MG top z " << mgTop << ", tank z " << tank << ", radiators x " << radN << ".." << rad << ", exhaust to x " << exh);
    CHECK(mgL > 0);
    CHECK(mgR == mgL);
    CHECK(mgTop > 43);
    CHECK(mgTop < 47);
    CHECK(std::abs(tank - 59) < 0.1);
    CHECK(std::abs(rad - 44.8 * 36 / 30.5) < 0.1);
    CHECK(std::abs(radN + 44.8 * 36 / 30.5) < 0.1);
    CHECK(exh > 57.8);
    CHECK(exh < 60.6);
}

// Albatros D. III after the three-view drawing: sections (round at the top, straight sides, arc at the bottom), blunt
// spinner in the cowling ring, two guns, engine, water pipe, radiator in the upper wing.
TEST_CASE("Refined models: Albatros D. III after the three-view drawing") {
    const Model m = loadModel(game(), "ALBA_D3").model;
    const auto mesh = remodel("ALBA_D3", m);
    REQUIRE(mesh);
    auto ringAt = [&](double y) { // fuselage points at y (zone 4, at the top front the colors 65 and 68 of the
                                  // original)
        std::vector<Vec3> pts;
        double top = -1e9, bot = 1e9, w = 0;
        for (const MeshFace& f : mesh->faces) {
            if ((f.zone != 4 && !(f.zone < 0 && (f.color == 65 || f.color == 68) && f.smooth)) || f.v.size() != 4) continue;
            for (auto i : f.v) {
                const Vec3 p = mesh->pos[i];
                if (std::abs(p.y - y) > 4) continue;
                pts.push_back(p);
                top = std::max(top, p.z), bot = std::min(bot, p.z), w = std::max(w, std::abs(p.x));
            }
        }
        REQUIRE(pts.size() > 20);
        auto widthAt = [&](double z) {
            double r = 0;
            for (const Vec3& p : pts)
                if (std::abs(p.z - z) < 1.5) r = std::max(r, std::abs(p.x));
            return r / w;
        };
        return std::array<double, 2>{widthAt(top - 0.3 * w), widthAt(bot + 0.1 * w)};
    };
    // Section at y -49: ellipse 0.9 high at the top (0.74 wide at 0.3 half widths below the top, about 0.79 with the
    // band +-1.5), arc 0.3 high at the bottom (0.75 at 0.1 above the lower edge, up to 0.85 with the band; the
    // smoothing along the length mixes in the taller arcs of the neighboring sections: measured 0.76). A box would have
    // the full width at the bottom, a circle 0.44.
    const auto c = ringAt(-49.4);
    MESSAGE("Section y -49: " << c[0] << " / " << c[1]);
    CHECK(std::abs(c[0] - 0.79) < 0.05);
    CHECK(std::abs(c[1] - 0.77) < 0.05);
    // airfoil as D. II (ASSUMPTION): height of the section of the upper wing at x 160
    double zlo = 1e9, zhi = -1e9, ylo = 1e9, yhi = -1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.zone != 2 || f.group != 0) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (std::abs(p.x - 160) > 6) continue;
            zlo = std::min(zlo, p.z), zhi = std::max(zhi, p.z), ylo = std::min(ylo, p.y), yhi = std::max(yhi, p.y);
        }
    }
    REQUIRE(yhi - ylo > 40);
    const double rel = (zhi - zlo) / (yhi - ylo);
    MESSAGE("Airfoil: height " << rel << " chords");
    CHECK(rel > 0.06);
    CHECK(rel < 0.085);
    // Spinner (zone 5) blunt: half an ellipse to the tip at y 117; at 17 % of the length behind the tip already more
    // than half the base radius (drawing 0.5, ellipse 0.55)
    double tipY = -1e9, base = 0, near = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.zone != 5) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            tipY = std::max(tipY, p.y);
            const double r = std::hypot(p.x, p.z - 3.5);
            if (p.y < 90.5) base = std::max(base, r);
            if (std::abs(p.y - (117 - 0.17 * 27)) < 1.5) near = std::max(near, r);
        }
    }
    MESSAGE("Spinner to y " << tipY << ", base radius " << base << ", 17 % behind the tip " << near);
    CHECK(std::abs(tipY - 117) < 0.5);
    CHECK(near > 0.5 * base);
    // two guns (69), engine (77, 74), water pipe (67) to below the upper wing, radiator field (65) on the upper and
    // lower side of the upper wing to starboard x 22.4..53
    double mgL = 0, mgR = 0, mgTop = -1e9, engine = -1e9, pipeTop = -1e9, radLo = 1e9, radHi = -1e9;
    int radUp = 0, radDown = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.group != 0) continue;
        bool allRad = f.color == 65 && f.v.size() == 3;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (f.color == 69) (p.x < 0 ? mgL : mgR) += 1, mgTop = std::max(mgTop, p.z);
            if (f.color == 74 || f.color == 77) engine = std::max(engine, p.z);
            if (f.color == 67 && std::abs(p.x) < 2) pipeTop = std::max(pipeTop, p.z);
            allRad = allRad && p.x > 20 && p.x < 55 && p.y > -16 && p.y < 32 && p.z > 60;
        }
        if (allRad) {
            for (auto i : f.v) radLo = std::min(radLo, mesh->pos[i].x), radHi = std::max(radHi, mesh->pos[i].x);
            (f.facing.z > 0 ? radUp : radDown) += 1;
        }
    }
    MESSAGE("MG top z " << mgTop << ", engine to z " << engine << ", water pipe to z " << pipeTop << ", radiator x " << radLo
                         << ".." << radHi << " (" << radUp << " top, " << radDown << " bottom)");
    CHECK(mgL > 0);
    CHECK(mgR == mgL);
    CHECK(mgTop > 44);
    CHECK(mgTop < 48);
    CHECK(std::abs(engine - 43.5) < 0.1);
    CHECK(pipeTop > 62);
    CHECK(radUp > 0);
    CHECK(radDown == radUp);
    CHECK(std::abs(radLo - 19.3 * 36 / 31) < 0.1);
    CHECK(std::abs(radHi - 45.7 * 36 / 31) < 0.1);
}

TEST_CASE("PTPLANE: landscape of VIEW AIRPLANES") {
    const auto& g = game();
    const auto objs = parseModelCollection(g.load("PTPLANE.TBL"));
    REQUIRE(objs.size() == 32);
    for (std::size_t i : {0u, 4u, 11u}) CHECK(objs[i].details.empty());
    // airfield: ground area (tag byte 00), points times 4
    REQUIRE(objs[9].details.size() == 1);
    CHECK(objs[9].details[0].flags == 0);
    CHECK(objs[9].shift == 2);
    CHECK(objs[9].radius == 3779);
    // flag: switch 0 selects the side, two parts
    CHECK(objs[8].shift == 0);
    CHECK(objs[8].radius == 750);
    CHECK(objs[8].details.at(0).flags == 0x40);
    CHECK(objs[8].details.at(0).parts.size() == 2);
    // hills: points times 128
    for (std::size_t i : {1u, 2u, 3u}) CHECK(objs[i].shift == 7);
    CHECK(objs[12].details.size() == 2); // trees

    const auto w = parseWorld(g.load("PTPLANE.WLD"));
    REQUIRE(w.size() == 18);
    CHECK(w[0].type == 9);
    CHECK(w[0].x == -5632);
    CHECK(w[0].y == 1024);
    CHECK(w[16].type == 8);
    CHECK(w[16].x == -124);
    CHECK(w[16].y == -4991);
    CHECK(w[9].angle == 0x80000000u);
    for (const auto& o : w) {
        REQUIRE(o.type < objs.size());
        CHECK_FALSE(objs[o.type].details.empty());
        CHECK(o.z == 0);
    }
}

TEST_CASE("All 34 models with normals and CLG") {
    const auto& g = game();
    const auto names = listModels(g);
    CHECK(names.size() == 34);
    int files = 0, liveries = 0;
    for (const auto& n : names)
        for (auto s : {Source::Volume, Source::Loose}) {
            if (!g.has(n + ".TBL", s)) continue;
            CAPTURE(n);
            // loadModel checks face, flags and placeholder color for every CLG offset.
            LoadedModel m;
            REQUIRE_NOTHROW(m = loadModel(g, n, s));
            ++files;
            liveries += m.hasLivery;
            for (const auto& d : m.model.details)
                for (const auto& p : d.parts)
                    for (const auto& f : p.faces) {
                        if (f.normal < 0) continue;
                        const auto& v = p.points[static_cast<std::size_t>(f.normal)];
                        CHECK(std::abs(std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z) - 2048.0) < 8.0);
                    }
        }
    CHECK(files == 35); // FOKD7 exists twice
    CHECK(liveries == 23);
}

TEST_CASE("FIGHTER.DAT/FTEXT.DAT: 22 airplanes loose, 17 in the volume, text as in the screenshot") {
    const auto loose = parseFighters(game().load("FIGHTER.DAT", Source::Loose), game().load("FTEXT.DAT", Source::Loose));
    const std::vector<std::string> names{
        "Morane Bullet",   "Airco D. H. 2",   "Nieuport 17",    "Sopwith Pup",       "Sopwith Triplane", "Spad 7",
        "S. E. 5a",        "Sopwith Camel",   "Spad 13",        "Sopwith Snipe",     "Nieuport 11",      "Nieuport 28",
        "Fokker Eindecker", "Albatros D. II", "Albatros D. III", "Fokker Dr. I",     "Pfalz D. III",     "Albatros D. Va",
        "Fokker D. VII",   "Fokker D. VIII",  "Halberstadt D. II", "Siemens Schuckert"};
    // Order of the table, not of the list of names (there Albatros D. Va comes before Fokker Dr. I).
    REQUIRE(loose.size() == names.size());
    for (std::size_t i = 0; i < names.size(); ++i) CHECK(loose[i].name == names[i]);
    CHECK(loose[1].design == 3);  // pusher
    CHECK(loose[4].design == 1);  // triplane
    CHECK(loose[15].design == 1);
    CHECK(loose[0].design == 2);  // monoplane
    CHECK(loose[5].design == 0);
    // Order in VIEW AIRPLANES as in ps_075 to ps_096.
    auto ordered = [&](std::size_t from, std::size_t to) {
        std::vector<std::size_t> idx;
        for (std::size_t i = from; i < to; ++i) idx.push_back(i);
        std::vector<std::string> out;
        for (std::size_t i : fighterListOrder(loose, idx)) out.push_back(loose[i].name);
        return out;
    };
    CHECK(ordered(0, 12) == std::vector<std::string>{"Nieuport 11", "Morane Bullet", "Airco D. H. 2", "Sopwith Pup",
                                                     "Nieuport 17", "Spad 7", "Sopwith Triplane", "S. E. 5a",
                                                     "Sopwith Camel", "Spad 13", "Nieuport 28", "Sopwith Snipe"});
    CHECK(ordered(12, 22) == std::vector<std::string>{"Fokker Eindecker", "Halberstadt D. II", "Albatros D. II",
                                                      "Albatros D. III", "Albatros D. Va", "Pfalz D. III", "Fokker Dr. I",
                                                      "Fokker D. VII", "Siemens Schuckert", "Fokker D. VIII"});
    const auto vol = parseFighters(game().load("FIGHTER.DAT", Source::Volume), game().load("FTEXT.DAT", Source::Volume));
    REQUIRE(vol.size() == 17u);
    CHECK(vol[5].name == "Spad 7");
    CHECK(vol[16].name == "Fokker D.VII");

    // Screenshots referenz/ps_004 and ps_005: with FONT3 the original wraps at 230 to 232 pixels.
    const Font f3 = parseFont(game().load("FONT3.FNT"));
    for (int width : {230, 232}) {
        CHECK(wrapText(f3, loose[5].text, width) ==
              std::vector<std::string>{"Fast and sturdy, the Spad is a capable fighter.",
                                       "However, it is underarmed, as it has only one", "machine gun."});
        CHECK(wrapText(f3, loose[10].text, width) ==
              std::vector<std::string>{"The nimble Nieuport 11 was more than a match for",
                                       "the awkward Fokker E.IIIs, but by late 1916, the", "11 had become totally obsolete."});
    }
    CHECK(wrapText(f3, loose[10].text, 229).front() != "The nimble Nieuport 11 was more than a match for");
    CHECK(wrapText(f3, loose[10].text, 233)[1] != "the awkward Fokker E.IIIs, but by late 1916, the");
    for (const auto& p : loose)
        for (char ch : p.text) CHECK(static_cast<unsigned char>(ch) < 128); // pure ASCII
}

TEST_CASE("ACE.DAT/APLANE.DAT: 25 aces loose, 19 in the volume, list as in ps_017 to ps_022") {
    const auto aces = parseAces(game().load("ACE.DAT", Source::Loose), game().load("APLANE.DAT", Source::Loose));
    REQUIRE(aces.size() == 25u);
    CHECK(parseAces(game().load("ACE.DAT", Source::Volume), game().load("APLANE.DAT", Source::Volume)).size() == 19u);
    // order and victories as in the screenshots (ps_017 to ps_022)
    const std::vector<std::pair<std::string, int>> expected{
        {"Manfred von Richthofen", 80}, {"Ernst Udet", 62}, {"Erich Loewenhardt", 53}, {"Werner Voss", 48},
        {"Rudolf Berthold", 44}, {"Lothar von Richthofen", 40}, {"Oswald Boelcke", 40}, {"Ritter von Schleich", 35},
        {"Karl Degelow", 30}, {"Hermann Goering", 22}, {"Max Immelmann", 17}, {"Rene Fonck", 75},
        {"Edward Mannock", 73}, {"William Bishop", 72}, {"Raymond Collishaw", 60}, {"James McCudden", 57},
        {"Donald Maclaren", 54}, {"Georges Guynemer", 54}, {"William George Barker", 52},
        {"Charles Nungesser", 45}, {"Albert Ball", 44}, {"Roderic Stanley Dallas", 32},
        {"Edward Rickenbacker", 26}, {"Frank Luke", 21}, {"Lanoe Hawker", 9}};
    const auto order = aceListOrder(aces);
    REQUIRE(order.size() == expected.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        INFO(i);
        CHECK(aces[order[i]].name == expected[i].first);
        CHECK(aces[order[i]].kills == expected[i].second);
    }
    CHECK(aces[0].shortName == "von Richthofen");
    CHECK(aces[0].bio[0] == "Due to the mystique of his scarlet plane, the Allied pilots");
    // airplanes: Richthofen D.III, D.V, Dr.I (texts and ps_023 to ps_025); Mannock Nieuport 17, S.E.5a
    const auto fighters = parseFighters(game().load("FIGHTER.DAT", Source::Loose), game().load("FTEXT.DAT", Source::Loose));
    auto planeNames = [&](std::size_t ace) {
        std::vector<std::string> v;
        for (const auto& p : aces[ace].planes) {
            const int f = fighterIndex(p.type);
            REQUIRE(f >= 0);
            REQUIRE(f < static_cast<int>(fighters.size()));
            v.push_back(fighters[static_cast<std::size_t>(f)].name);
        }
        return v;
    };
    CHECK(planeNames(0) == std::vector<std::string>{"Albatros D. III", "Albatros D. Va", "Fokker Dr. I"});
    CHECK(planeNames(11) == std::vector<std::string>{"Nieuport 17", "S. E. 5a"});
    CHECK(aces[0].planes[0].lines[0] == "After taking command of Jasta 11, von Richthofen");
    for (std::size_t i = 0; i < aces.size(); ++i) {
        CHECK_FALSE(aces[i].planes.empty());
        (void)planeNames(i); // every airplane number belongs to a fighter
    }
}

TEST_CASE("Engine sound: instruments, notes and registers as in the AdLib driver of the original") {
    const AdlibBank bank = parseAdlibBank(game().load("SXCODE2.OVL"));
    CHECK(bank.patches.size() == 96);
    CHECK(bank.loudness[32] == 59);
    CHECK(bank.pitch[0] == 0x157);
    CHECK(bank.pitch[47] == 0x2A4);
    const auto sounds = parseSounds(game().load("SIMSNDS.SNG"));
    REQUIRE(sounds.size() == 30);
    const HeldNote in = parseHeldNote(sounds[2]), out = parseHeldNote(sounds[3]);
    CHECK((in.program == 4 && in.note == 24 && in.velocity == 0x40 && in.volume == 127));
    CHECK((out.program == 5 && out.note == 24 && out.velocity == 0x7F && out.volume == 127));
    CHECK_THROWS_AS(parseHeldNote(sounds[0]), FormatError); // the note is released again
    const HeldNote gun = parseNote(sounds[1]); // shot of the gun
    CHECK((gun.program == 3 && gun.note == 14 && gun.velocity == 127 && gun.volume == 127 && gun.ticks == 6));
    // audio/opl2.h does not reproduce these fields.
    for (int p : {3, 4, 5})
        for (const auto& o : bank.patches[static_cast<std::size_t>(p)].op) CHECK((!o.tremolo && !o.vibrato && !o.keyScaleLevel));
    // Reference: writes of the original driver to the card, recorded in an 8086 emulator.
    const OplChannel a = adlibNote(bank, in, 12250), b = adlibNote(bank, out, 12250);
    CHECK(a.op[0] == OplChannel::Op{0x20, 0x00, 0xF0, 0x00, 1});
    CHECK(a.op[1] == OplChannel::Op{0x21, 0x04, 0xF3, 0x09, 3});
    CHECK(a.rC0 == 0x0E);
    CHECK(b.op[0] == OplChannel::Op{0x20, 0x0C, 0xF0, 0x00, 1});
    CHECK(b.op[1] == OplChannel::Op{0x21, 0x07, 0xF3, 0x09, 3});
    const OplChannel g = adlibNote(bank, gun, 8192);
    CHECK(g.op[0] == OplChannel::Op{0x07, 0x00, 0xF9, 0xFF, 0});
    CHECK(g.op[1] == OplChannel::Op{0x04, 0x00, 0xF6, 0xFF, 0});
    CHECK((g.rC0 == 0x0E && g.rA0 == 0x81 && g.rB0 == 0x21));
    constexpr struct { int bend, a0, b0; } kPitch[] = {{100, 0x5C, 0x21},   {4000, 0xE5, 0x21},  {8192, 0x57, 0x25},
                                                       {12250, 0xDE, 0x25}, {15000, 0x5A, 0x26}, {16000, 0x90, 0x26}};
    for (const auto& p : kPitch) {
        const auto c = adlibNote(bank, in, p.bend);
        CHECK(c.rA0 == p.a0);
        CHECK(c.rB0 == p.b0);
    }
    CHECK(adlibNote(bank, in, 16000, false).rB0 == 0x06);
    CHECK(EngineSound::bend(0) == 4000);
    CHECK(EngineSound::bend(1) == 12250); // full throttle on the ground
    CHECK(EngineSound::bend(9) == 15000);

    // Generated sound: silent, loud, silent again; without clipping and DC offset.
    EngineSound s(game());
    auto rms = [&](int samples) {
        std::vector<std::int16_t> x(static_cast<std::size_t>(samples));
        s.render(x);
        double sum = 0, mean = 0;
        int peak = 0;
        for (int v : x) sum += double(v) * v, mean += v, peak = std::max(peak, std::abs(v));
        CHECK(peak < 32000);
        if (samples >= 50000) CHECK(std::abs(mean / samples) < 60); // in short pieces the high-pass filter is still
                                                                    // settling
        return std::sqrt(sum / samples);
    };
    CHECK(rms(5000) == 0);
    s.set({true, 0, false});
    CHECK(rms(50000) > 1500);
    s.set({true, 1, true});
    CHECK(rms(50000) > 1500);
    s.set({false, 0.5, true}); // runs down and keeps sounding meanwhile
    CHECK(rms(50000) > 1500);
    s.set({});
    rms(50000);
    CHECK(rms(5000) < 2);
    // Ignition cut: silent despite the engine speed, back afterwards.
    s.set({true, 1, false});
    CHECK(rms(20000) > 1500);
    s.set({true, 0.8, false, true});
    rms(5000);
    CHECK(rms(5000) < 100);
    s.set({true, 0.7, false});
    CHECK(rms(20000) > 1500);
    s.set({});
    rms(20000); // let it fade out
    // Gun: a shot sounds briefly; without a new shot it stays silent, also after a screen without an airplane.
    auto shots = [](std::uint32_t n) {
        EngineTone t;
        t.shots = n;
        return t;
    };
    s.set(shots(1));
    CHECK(rms(3000) > 1500);
    rms(5000);
    CHECK(rms(5000) < 100);
    s.set({});
    s.set(shots(1));
    CHECK(rms(5000) < 20);
    s.set(shots(0)); // a new airplane counts from the start
    s.set(shots(1));
    CHECK(rms(3000) > 1500);
    rms(10000);
    s.set(shots(50)); // after a hang at most two follow
    CHECK(rms(3000) > 1500);
    rms(12000);
    CHECK(rms(5000) < 100);
}
