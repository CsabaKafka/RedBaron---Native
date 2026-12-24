// Pruefwerte an den Originaldaten. Die Werte sind vorgegeben und werden nie angepasst.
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
        std::cout << "Spieldaten nicht gefunden, Test uebersprungen: " << gameDir().string() << "\n";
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

TEST_CASE("Lose Dateien haben Vorrang, beide Quellen abrufbar") {
    const auto& g = game();
    CHECK(g.resolve("HEADS.BMP", Source::Auto) == Source::Loose);
    CHECK(g.load("heads.bmp").size() == 58112);
    CHECK(g.load("HEADS.BMP", Source::Volume).size() == 45487);
    CHECK_THROWS_AS(g.load("GIBTSNICHT.XYZ"), FormatError);
    CHECK_THROWS_AS(g.load("MAINMENU.SCR", Source::Loose), FormatError);
}

TEST_CASE("Dekodierte Bilder") {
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

TEST_CASE("Alle SCR, BMP, PAL und FNT sind lesbar") {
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

TEST_CASE("Modelle: Bauteile/Flaechen je Detailstufe") {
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

// Verfeinertes Modell der Albatros D. III (Wunsch des Nutzers): viele Flaechen, gleiche Masse und
// Lackierzonen wie die feinste Detailstufe; alliierte Modelle bleiben vorerst unveraendert.
TEST_CASE("Verfeinertes Modell: Albatros D. III") {
    const Model m = loadModel(game(), "ALBA_D3").model;
    const auto mesh = remodel("ALBA_D3", m);
    REQUIRE(mesh);
    CHECK_FALSE(remodel("CAMEL", loadModel(game(), "CAMEL").model));
    CHECK(mesh->faces.size() > 3000u);
    CHECK(mesh->nrm.size() == mesh->pos.size());
    // Ausdehnung der sichtbaren Flaechen (Alternative 0) gegen das Original
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    std::set<int> zones;
    double propRadius = 0; // Bogenstriche des Originals um die Nabe (x 0, z 4)
    for (const Part& p : m.details.back().parts)
        for (const Face& f : p.faces) {
            if (f.group != 0) continue;
            if (p.switchId == 0) { // Propeller: eigens geprueft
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
        struts += f.thin && f.color != 67; // ohne Anbauteile nach der Zeichnung (Auspuff, Wasserrohr, Farbe 67)
        strutFaces += f.smooth && (f.color == 120 || f.color == 70);
        if (f.wire) // Draehte enden an Rumpfseite, Streben oder Fahrwerk, nie in der Rumpfmitte
            for (auto i : f.v) CHECK(std::abs(mesh->pos[i].x) > 20);
        if (f.color == 40) { // Propellerblaetter (Holz)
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
    CHECK(tire > 2 * 24 * 10);          // zwei Raeder mit Reifenwulst
    CHECK(wires == 10);                 // je Seite 2 Trag- und 2 Landedraehte, Kreuz am Fahrwerk
    CHECK(struts == 12);                // alle Linien des Originals (Flaechen-, Baldachin-, Fahrwerksstreben)
    CHECK(strutFaces == 12 * 12);       // je Strebe ein Rohr aus 12 Seitenflaechen
    CHECK(std::abs(bladeRadius - propRadius) < 0.03 * propRadius);
    CHECK(meshZones == zones);
    for (int k = 0; k < 3; ++k) {
        CAPTURE(k);
        CHECK(std::abs(mlo[k] - lo[k]) <= 8);
        CHECK(std::abs(mhi[k] - hi[k]) <= 8);
    }
}

// Gezeigt werden vorerst nur Albatros D. II, D. III, der Eindecker und die Halberstadt D. II (nach den
// Dreiseitenansichten des Nutzers) verfeinert (Wunsch des Nutzers), die uebrigen kommen einzeln hinzu. Der Umbau aller deutschen Flugzeuge (erzwungen wie bei --dump-model) bleibt
// geprueft: gleiche Ausdehnung und Lackierzonen wie das Original (ohne Propeller), zwei Raeder mit
// Reifen, alle Linien als Strebe oder Draht. Spanndraehte: aus dem Original beim Eindecker, keine bei
// den freitragenden Fokker Dr. I, D. VII und D. VIII; bei der Halberstadt nach der Vorderansicht ein
// Kreuz je Feld und Seite (16) und zwei am Fahrwerk.
TEST_CASE("Verfeinerte Modelle: alle deutschen Flugzeuge") {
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
            if (f.color == 40 && f.smooth) { // Propellerblaetter
                ++blades;
                continue;
            }
            if (f.color == 65 && !f.wire && f.smooth) continue; // Propellerachse und Nabe (ohne Haube)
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

// Kastenrumpf (Hinweis des Nutzers): Fokker Eindecker und Dr. I hatten keinen runden Rumpf. Hinter der
// Motorhaube liegen die Ecken des Originalrumpfs (Zone 4) auf dem neuen Netz, dort flach schattiert.
// Der Eindecker ist nach der Zeichnung bis y = -30 rund und erst ab y = -94 ein Kasten: dort gemessen.
// Der Dr. I ist vorerst nicht gezeigt (siehe oben), daher erzwungen umgebaut.
// Gegenprobe: Beim runden Rumpf der Albatros D. III liegen sie deutlich daneben.
TEST_CASE("Verfeinerte Modelle: Kastenrumpf bei Eindecker und Dr. I") {
    auto cornerGap = [](const char* name, double boxFrom, int& flat) {
        const Model m = loadModel(game(), name).model;
        const auto mesh = remodel(name, m, true);
        REQUIRE(mesh);
        // Rumpf wie in remodel: Bauteil ohne Schalter mit den meisten Flaechen in Zone 4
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
        // Kastenecken: Punkte von Zone-4-Flaechen mit Abstand zur Haube und zum Heck, die in ihrem
        // Schnitt (Punkte gleicher Laenge y) zugleich ganz aussen und ganz oben oder unten liegen. Ein
        // runder Querschnitt laege dort etwa 10 Einheiten daneben. Gemessen im Schnitt (x, z) zu
        // Netzpunkten hoechstens 4 Einheiten davor oder dahinter (die Ringe liegen 8 Einheiten
        // auseinander), gemittelt ueber alle Ecken.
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
        MESSAGE(name << ": mittlerer Abstand der Kastenecken " << gap);
        CHECK(gap < 2);
        CHECK(flat > 300);
    }
    // Die runden Rumpfe bleiben weich schattiert.
    const auto alba = remodel("ALBA_D3", loadModel(game(), "ALBA_D3").model);
    REQUIRE(alba);
    int albaFlat = 0;
    for (const MeshFace& f : alba->faces) albaFlat += f.zone == 4 && f.v.size() == 4 && !f.smooth;
    CHECK(albaFlat == 0);
}

// Fokker Eindecker nach der Dreiseitenansicht des Nutzers: Masse aus dem Spiel, Formen aus der
// Zeichnung (Schnitt A-A, Profil D-D, runde Leitwerksumrisse).
TEST_CASE("Verfeinerte Modelle: Eindecker nach der Dreiseitenansicht") {
    const Model m = loadModel(game(), "FOKE3").model;
    const auto mesh = remodel("FOKE3", m);
    REQUIRE(mesh);
    // Schnitt A-A (y = 38, Original: halbe Breite 31, z -14..35): oben ein Kreis, unten flach.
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
    // Kreis: 0,3 Radien unter dem Scheitel nur 71 % der Breite (ein Kasten waere voll breit).
    const double upper = widthAt(top - 0.3 * wMax) / wMax;
    MESSAGE("A-A: Breite 0,3 Radien unter dem Scheitel " << upper << ", unten " << widthAt(bot + 1) / wMax);
    CHECK(upper > 0.6);
    CHECK(upper < 0.82);
    CHECK(widthAt(bot + 1) / wMax > 0.75); // flacher Boden, keine Spitze
    // Profil D-D: Hoehe des Tragflaechenschnitts (Woelbung und Dicke) bei halber Spannweite.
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
    MESSAGE("D-D: Hoehe des Profils " << rel << " Sehnen");
    CHECK(rel > 0.06);
    CHECK(rel < 0.08);
    // Seitenruder rund: die Ecken des Originals sind abgerundet, die Hoehe bleibt.
    double rudderTop = -1e9, cornerGap = 1e9;
    for (const MeshFace& f : mesh->faces) {
        if (f.color != 80 || f.zone != -1) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (p.y > -320 || std::abs(p.x) > 3) continue;
            rudderTop = std::max(rudderTop, p.z);
            // auch die Ecke an der Naht zwischen Neuneck und Dreieck des Originals (y -381, z 14)
            cornerGap = std::min({cornerGap, std::hypot(p.y + 346, p.z - 59), std::hypot(p.y + 367, p.z - 59), std::hypot(p.y + 381, p.z - 14)});
        }
    }
    CHECK(rudderTop > 56);
    CHECK(cornerGap > 0.25); // bei -367 knickt der Umriss nur um 15 Grad, dort wenig Rundung
    // ohne Propellerhaube vorn geschlossen: Stirnflaeche in der Farbe des Originals bei y = 63
    int cap = 0;
    for (const MeshFace& f : mesh->faces) {
        bool front = true;
        for (auto i : f.v) front = front && std::abs(mesh->pos[i].y - 63) < 1e-6;
        cap += front && f.facing.y > 0.99;
    }
    CHECK(cap >= 24);
    // Propeller nach der Seitenansicht 6,4 Einheiten vor dem Rumpf (y 63), an einer Achse ab y 62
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
    // MG statt des Streifens Bauteil 12 (Farbe 69, y -31..28, oben auf dem Rumpf bei z 35)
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

// Halberstadt D. II nach der Dreiseitenansicht des Nutzers: Querschnitte A-A, B-B, C-C, Profil D-D,
// Propeller mit Nabe vor der Nase, Ruderstreben als duenne Rohre.
TEST_CASE("Verfeinerte Modelle: Halberstadt D. II nach der Dreiseitenansicht") {
    const Model m = loadModel(game(), "HALBD2").model;
    const auto mesh = remodel("HALBD2", m);
    REQUIRE(mesh);
    // Rumpfring bei y (Netzpunkte der Zonen 4 und 5 innerhalb 4 Einheiten)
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
    // A-A (Form bis zum Cockpit, hier bei y 20): oben flache Kuppel (0,6 halbe Breiten hoch), unten
    // runde Ecken. Ein Kasten waere oben und unten voll breit.
    const Ring a = ringAt(20);
    const double aTop = a.widthAt(a.top - 0.3 * a.w) / a.w, aBot = a.widthAt(a.bot + 1) / a.w;
    MESSAGE("A-A: Breite 0,3 halbe Breiten unter dem Scheitel " << aTop << ", unten " << aBot);
    CHECK(aTop > 0.75);
    CHECK(aTop < 0.95);
    CHECK(aBot < 0.85);
    // B-B (y -92): oben Halbkreis, unten scharfe Ecken
    const Ring bb = ringAt(-92);
    const double bTop = bb.widthAt(bb.top - 0.3 * bb.w) / bb.w, bBot = bb.widthAt(bb.bot + 1) / bb.w;
    MESSAGE("B-B: Breite 0,3 halbe Breiten unter dem Scheitel " << bTop << ", unten " << bBot);
    CHECK(bTop < 0.85);
    CHECK(bBot > 0.93);
    // C-C (y -250): Kasten
    const Ring cc = ringAt(-250);
    CHECK(cc.widthAt(cc.top - 1) / cc.w > 0.93);
    CHECK(cc.widthAt(cc.bot + 1) / cc.w > 0.93);
    // Profil D-D: Hoehe des Schnitts der oberen Tragflaeche bei halber Spannweite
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
    MESSAGE("D-D: Hoehe des Profils " << rel << " Sehnen");
    CHECK(rel > 0.055);
    CHECK(rel < 0.075);
    // Propeller 8,1 Einheiten vor der Nasenspitze (y 86), Nabe Radius 5,5
    double bladeY = 0, hubR = 0;
    int n = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.color == 40 && f.smooth)
            for (auto i : f.v) bladeY += mesh->pos[i].y, ++n;
        if (f.color == 65 && !f.wire && f.smooth)
            for (auto i : f.v) hubR = std::max(hubR, std::hypot(mesh->pos[i].x, mesh->pos[i].z));
    }
    REQUIRE(n > 0);
    CHECK(std::abs(bladeY / n - 94.1) < 1); // Mittel der Blattpunkte, durch die Steigung etwas hinter der Nabe
    CHECK(std::abs(hubR - 5.5) < 0.6); // Nabe auf der Achse durch z 0
    // Ruderstreben (Bauteil 21, Farbe 68): duennes Rohr, alle Punkte nahe der Linie des Originals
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
    // Nase geschlossen bis zur Spitze (y 86). Motor: Zylinder (Farbe 77) bis z 25,3, Kopfband (74) bis
    // z 28,7, beide zwischen y 42,6 und 81,4 und hoechstens 8 Einheiten neben der Mitte; Auspuff (Farbe
    // 67 ueber dem Rumpf): Fallrohr vorn bei y 84, Sammler bis hinter den letzten Zylinder,
    // Schornstein steuerbords bis z 70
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
    MESSAGE("Nase bis y " << noseY << ", Motor y " << engLo << ".." << engHi << " x bis " << engX << ", Zylinder bis z " << cylTop
                          << ", Koepfe bis z " << headTop << ", Auspuff y " << pipeLo << ".." << pipeFront << " bis z " << stackTop);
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
    // MG steuerbords auf der Schulter (Vorderansicht: x 15,8, Mantel 3,9 dick), vom Aufsatz der
    // Seitenansicht (y 10,7) bis vor den vordersten Zylinder, mit Halter zum Motorblock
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
    CHECK(mgXlo < 8); // Halter bis in den Motorblock
}

// Albatros D. II nach der Dreiseitenansicht des Nutzers: Schnitte A-A (Kreis) und B-B (oben halbe
// Ellipse, unten flacher Bogen), Profil D-D, spitzer Spinner, zwei MG, Behaelter, Kuehler, Auspuff.
TEST_CASE("Verfeinerte Modelle: Albatros D. II nach der Dreiseitenansicht") {
    const Model m = loadModel(game(), "ALBA_D2").model;
    const auto mesh = remodel("ALBA_D2", m);
    REQUIRE(mesh);
    auto ringAt = [&](double y) { // Rumpfpunkte bei y (Zone 4, vorn oben die Farben 65 und 68 des Originals)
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
    // Breite im Band +-1,5 um die Messhoehe (der breiteste Punkt zaehlt). A-A (y 80): Kreis, 0,3 halbe
    // Breiten unter dem Scheitel 0,71 breit (mit dem Band etwa 0,77). B-B (y -96): oben halbe Ellipse
    // 0,9 hoch (0,74, mit Band 0,79), unten Bogen 0,4 hoch (0,1 ueber der Unterkante 0,66, mit Band
    // 0,78); ein Kasten waere unten voll breit.
    const auto a = ringAt(80);
    const auto bb = ringAt(-96);
    MESSAGE("A-A: " << a[0] << " / " << a[1] << ", B-B: " << bb[0] << " / " << bb[1]);
    CHECK(std::abs(a[0] - 0.77) < 0.05);
    CHECK(std::abs(a[1] - 0.5) < 0.06); // Kreis: 0,1 ueber der Unterkante 0,44, mit Band etwa 0,54
    CHECK(std::abs(bb[0] - 0.79) < 0.05);
    CHECK(std::abs(bb[1] - 0.78) < 0.05);
    // Profil D-D: Hoehe des Schnitts der oberen Flaeche bei halber Spannweite (4,5 % dick, 4,7 % gewoelbt)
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
    MESSAGE("D-D: Hoehe des Profils " << rel << " Sehnen");
    CHECK(rel > 0.06);
    CHECK(rel < 0.085);
    // Spinner (Zone 5) spitz: Spitze y 117, 3 Einheiten dahinter hoechstens 0,45 des Grundradius.
    // Vorderansicht: Spinner Radius 21 im Ring der Motorhaube (bis 26): flache Vierecke am Grund der
    // Haube zwischen Haube und vorderem Rumpfring, in der Farbe der vorderen Originalflaeche (Zone 5)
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
    MESSAGE("Spinner bis y " << tipY << ", Radius hinten " << base << ", 3 vor der Spitze " << near);
    MESSAGE("Haubenring: Radius " << ringIn << " bis " << ringOut);
    CHECK(std::abs(tipY - 117) < 0.5);
    CHECK(near < 0.45 * base);
    CHECK(ringOut > ringIn);
    CHECK(ringIn < base); // innen schliesst der Ring an die Haube an (beide nicht ganz rund)
    CHECK(std::abs(base / ringOut - 21.0 / 26) < 0.06);
    CHECK(std::abs(ringIn / ringOut - 21.0 / 26) < 0.06);
    // Querlagen der Vorderansicht mit der Rumpfbreite gestreckt (Zeichnung +-30,5, Spiel +-36: 1,18):
    // zwei MG (Farbe 69) bei x +-12,5, Mantel um z 41; Behaelter (74) bis z 59; Kuehler (70) beidseitig
    // bis x 52,9; Auspuff (67) nach steuerbord bis x 57,8 (Rohrmitte)
    double mgL = 0, mgR = 0, mgTop = -1e9, tank = -1e9, rad = 0, radN = 0, exh = 0;
    for (const MeshFace& f : mesh->faces) {
        if (f.group != 0) continue;
        for (auto i : f.v) {
            const Vec3 p = mesh->pos[i];
            if (f.color == 69) (p.x < 0 ? mgL : mgR) += 1, mgTop = std::max(mgTop, p.z);
            if (f.color == 74) tank = std::max(tank, p.z);
            if (f.color == 70 && f.v.size() > 2 && std::all_of(f.v.begin(), f.v.end(), [&](auto j) { return mesh->pos[j].z < 20.5; }))
                rad = std::max(rad, p.x), radN = std::min(radN, p.x); // Kuehler, nicht die Baldachinstreben gleicher Farbe
            if (f.color == 67 && p.z > 20) exh = std::max(exh, p.x);
        }
    }
    MESSAGE("MG oben z " << mgTop << ", Behaelter z " << tank << ", Kuehler x " << radN << ".." << rad << ", Auspuff bis x " << exh);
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

// Albatros D. III nach der Dreiseitenansicht des Nutzers: Schnitte (oben rund, gerade Seiten, unten Bogen),
// stumpfer Spinner im Haubenring, zwei MG, Motor, Wasserrohr, Kuehler in der oberen Flaeche.
TEST_CASE("Verfeinerte Modelle: Albatros D. III nach der Dreiseitenansicht") {
    const Model m = loadModel(game(), "ALBA_D3").model;
    const auto mesh = remodel("ALBA_D3", m);
    REQUIRE(mesh);
    auto ringAt = [&](double y) { // Rumpfpunkte bei y (Zone 4, vorn oben die Farben 65 und 68 des Originals)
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
    // Schnitt bei y -49: oben Ellipse 0,9 hoch (0,3 halbe Breiten unter dem Scheitel 0,74 breit, mit
    // dem Band +-1,5 etwa 0,79), unten Bogen 0,3 hoch (0,1 ueber der Unterkante 0,75, mit Band bis 0,85;
    // die Glaettung laengs mischt die hoeheren Boegen der Nachbarschnitte ein: gemessen 0,76). Ein Kasten
    // waere unten voll breit, ein Kreis 0,44.
    const auto c = ringAt(-49.4);
    MESSAGE("Schnitt y -49: " << c[0] << " / " << c[1]);
    CHECK(std::abs(c[0] - 0.79) < 0.05);
    CHECK(std::abs(c[1] - 0.77) < 0.05);
    // Profil wie D. II (ANNAHME): Hoehe des Schnitts der oberen Flaeche bei x 160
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
    MESSAGE("Profil: Hoehe " << rel << " Sehnen");
    CHECK(rel > 0.06);
    CHECK(rel < 0.085);
    // Spinner (Zone 5) stumpf: halbe Ellipse bis zur Spitze y 117; 17 % der Laenge hinter der Spitze schon
    // ueber die Haelfte des Grundradius (Zeichnung 0,5, Ellipse 0,55)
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
    MESSAGE("Spinner bis y " << tipY << ", Grundradius " << base << ", 17 % hinter der Spitze " << near);
    CHECK(std::abs(tipY - 117) < 0.5);
    CHECK(near > 0.5 * base);
    // Zwei MG (69), Motor (77, 74), Wasserrohr (67) bis unter die obere Flaeche, Kuehlerfeld (65) auf
    // Ober- und Unterseite der oberen Flaeche steuerbords x 22,4..53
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
    MESSAGE("MG oben z " << mgTop << ", Motor bis z " << engine << ", Wasserrohr bis z " << pipeTop << ", Kuehler x " << radLo
                         << ".." << radHi << " (" << radUp << " oben, " << radDown << " unten)");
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

TEST_CASE("PTPLANE: Landschaft von VIEW AIRPLANES") {
    const auto& g = game();
    const auto objs = parseModelCollection(g.load("PTPLANE.TBL"));
    REQUIRE(objs.size() == 32);
    for (std::size_t i : {0u, 4u, 11u}) CHECK(objs[i].details.empty());
    // Flugplatz: Bodenflaeche (Kennbyte 00), Punkte mal 4
    REQUIRE(objs[9].details.size() == 1);
    CHECK(objs[9].details[0].flags == 0);
    CHECK(objs[9].shift == 2);
    CHECK(objs[9].radius == 3779);
    // Fahne: Schalter 0 waehlt die Seite, zwei Bauteile
    CHECK(objs[8].shift == 0);
    CHECK(objs[8].radius == 750);
    CHECK(objs[8].details.at(0).flags == 0x40);
    CHECK(objs[8].details.at(0).parts.size() == 2);
    // Huegel: Punkte mal 128
    for (std::size_t i : {1u, 2u, 3u}) CHECK(objs[i].shift == 7);
    CHECK(objs[12].details.size() == 2); // Baeume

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

TEST_CASE("Alle 34 Modelle mit Normalen und CLG") {
    const auto& g = game();
    const auto names = listModels(g);
    CHECK(names.size() == 34);
    int files = 0, liveries = 0;
    for (const auto& n : names)
        for (auto s : {Source::Volume, Source::Loose}) {
            if (!g.has(n + ".TBL", s)) continue;
            CAPTURE(n);
            // loadModel prueft fuer jeden CLG-Offset Flaeche, Flags und Platzhalterfarbe.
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
    CHECK(files == 35); // FOKD7 liegt doppelt vor
    CHECK(liveries == 23);
}

TEST_CASE("FIGHTER.DAT/FTEXT.DAT: 22 Flugzeuge lose, 17 im Volume, Text wie im Screenshot") {
    const auto loose = parseFighters(game().load("FIGHTER.DAT", Source::Loose), game().load("FTEXT.DAT", Source::Loose));
    const std::vector<std::string> names{
        "Morane Bullet",   "Airco D. H. 2",   "Nieuport 17",    "Sopwith Pup",       "Sopwith Triplane", "Spad 7",
        "S. E. 5a",        "Sopwith Camel",   "Spad 13",        "Sopwith Snipe",     "Nieuport 11",      "Nieuport 28",
        "Fokker Eindecker", "Albatros D. II", "Albatros D. III", "Fokker Dr. I",     "Pfalz D. III",     "Albatros D. Va",
        "Fokker D. VII",   "Fokker D. VIII",  "Halberstadt D. II", "Siemens Schuckert"};
    // Reihenfolge der Tabelle, nicht der Namensliste (dort steht Albatros D. Va vor Fokker Dr. I).
    REQUIRE(loose.size() == names.size());
    for (std::size_t i = 0; i < names.size(); ++i) CHECK(loose[i].name == names[i]);
    CHECK(loose[1].design == 3);  // Druckpropeller
    CHECK(loose[4].design == 1);  // Dreidecker
    CHECK(loose[15].design == 1);
    CHECK(loose[0].design == 2);  // Eindecker
    CHECK(loose[5].design == 0);
    // Reihenfolge in VIEW AIRPLANES wie in ps_075 bis ps_096.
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

    // Screenshots referenz/ps_004 und ps_005: Das Original bricht mit FONT3 bei 230 bis 232 Pixeln um.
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
        for (char ch : p.text) CHECK(static_cast<unsigned char>(ch) < 128); // reines ASCII
}

TEST_CASE("ACE.DAT/APLANE.DAT: 25 Asse lose, 19 im Volume, Liste wie ps_017 bis ps_022") {
    const auto aces = parseAces(game().load("ACE.DAT", Source::Loose), game().load("APLANE.DAT", Source::Loose));
    REQUIRE(aces.size() == 25u);
    CHECK(parseAces(game().load("ACE.DAT", Source::Volume), game().load("APLANE.DAT", Source::Volume)).size() == 19u);
    // Reihenfolge und Abschuesse wie in den Screenshots (ps_017 bis ps_022)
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
    // Flugzeuge: Richthofen D.III, D.V, Dr.I (Texte und ps_023 bis ps_025); Mannock Nieuport 17, S.E.5a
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
        (void)planeNames(i); // jede Flugzeugnummer gehoert zu einem Jaeger
    }
}

TEST_CASE("Motorklang: Klangfarben, Noten und Register wie im AdLib-Treiber des Originals") {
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
    CHECK_THROWS_AS(parseHeldNote(sounds[0]), FormatError); // Note wird wieder losgelassen
    const HeldNote gun = parseNote(sounds[1]); // Schuss des MG
    CHECK((gun.program == 3 && gun.note == 14 && gun.velocity == 127 && gun.volume == 127 && gun.ticks == 6));
    // Diese Felder bildet audio/opl2.h nicht nach.
    for (int p : {3, 4, 5})
        for (const auto& o : bank.patches[static_cast<std::size_t>(p)].op) CHECK((!o.tremolo && !o.vibrato && !o.keyScaleLevel));
    // Referenz: Schreibzugriffe des Originaltreibers auf die Karte, in einem 8086-Emulator mitgeschrieben.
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
    CHECK(EngineSound::bend(1) == 12250); // Vollgas im Stand
    CHECK(EngineSound::bend(9) == 15000);

    // Erzeugter Klang: still, laut, wieder still; ohne Uebersteuern und Gleichanteil.
    EngineSound s(game());
    auto rms = [&](int samples) {
        std::vector<std::int16_t> x(static_cast<std::size_t>(samples));
        s.render(x);
        double sum = 0, mean = 0;
        int peak = 0;
        for (int v : x) sum += double(v) * v, mean += v, peak = std::max(peak, std::abs(v));
        CHECK(peak < 32000);
        if (samples >= 50000) CHECK(std::abs(mean / samples) < 60); // in kurzen Stuecken schwingt der Hochpass noch ein
        return std::sqrt(sum / samples);
    };
    CHECK(rms(5000) == 0);
    s.set({true, 0, false});
    CHECK(rms(50000) > 1500);
    s.set({true, 1, true});
    CHECK(rms(50000) > 1500);
    s.set({false, 0.5, true}); // laeuft aus und klingt dabei weiter
    CHECK(rms(50000) > 1500);
    s.set({});
    rms(50000);
    CHECK(rms(5000) < 2);
    // Unterbrochene Zuendung: still trotz Drehzahl, danach wieder da.
    s.set({true, 1, false});
    CHECK(rms(20000) > 1500);
    s.set({true, 0.8, false, true});
    rms(5000);
    CHECK(rms(5000) < 100);
    s.set({true, 0.7, false});
    CHECK(rms(20000) > 1500);
    s.set({});
    rms(20000); // ausklingen lassen
    // MG: ein Schuss klingt kurz; ohne neuen Schuss bleibt es still, auch nach einem Bildschirm ohne Flugzeug.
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
    s.set(shots(0)); // neues Flugzeug zaehlt von vorn
    s.set(shots(1));
    CHECK(rms(3000) > 1500);
    rms(10000);
    s.set(shots(50)); // nach einem Haenger klingen hoechstens zwei nach
    CHECK(rms(3000) > 1500);
    rms(12000);
    CHECK(rms(5000) < 100);
}
