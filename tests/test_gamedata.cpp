// Pruefwerte an den Originaldaten. Die Werte sind vorgegeben und werden nie angepasst.
#include <doctest/doctest.h>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string_view>

#include "formats/archive.h"
#include "formats/aces.h"
#include "formats/chunk.h"
#include "formats/fighters.h"
#include "formats/font.h"
#include "formats/image.h"
#include "formats/model.h"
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
        struts += f.thin;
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

// Gezeigt werden vorerst nur Albatros D. II und D. III verfeinert (Wunsch des Nutzers), die uebrigen
// kommen einzeln hinzu. Der Umbau aller deutschen Flugzeuge (erzwungen wie bei --dump-model) bleibt
// geprueft: gleiche Ausdehnung und Lackierzonen wie das Original (ohne Propeller), zwei Raeder mit
// Reifen, alle Linien als Strebe oder Draht. Spanndraehte: aus dem Original beim Eindecker, keine bei
// den freitragenden Fokker Dr. I, D. VII und D. VIII.
TEST_CASE("Verfeinerte Modelle: alle deutschen Flugzeuge") {
    const std::pair<const char*, int> planes[] = {{"FOKE3", 12}, {"HALBD2", -1}, {"ALBA_D2", -1}, {"ALBA_D3", 10}, {"ALBA_D5", 10},
                                                  {"PFALZ", -1},  {"FOKDR1", 0},  {"FOKD7", 0},    {"SIEMENS", -1}, {"FOKD8", 0}};
    for (const auto& [name, expectWires] : planes) {
        CAPTURE(name);
        const Model m = loadModel(game(), name).model;
        const bool shown = std::string_view(name) == "ALBA_D2" || std::string_view(name) == "ALBA_D3";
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
// Vorerst nicht gezeigt (siehe oben), daher erzwungen umgebaut.
// Gegenprobe: Beim runden Rumpf der Albatros D. III liegen sie deutlich daneben.
TEST_CASE("Verfeinerte Modelle: Kastenrumpf bei Eindecker und Dr. I") {
    auto cornerGap = [](const char* name, int& flat) {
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
                if (q.y > cowl - 30 || q.y < tail + 60 || std::abs(q.x) < 10 || !boxCorner(q)) continue;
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
    for (const char* name : {"FOKE3", "FOKDR1"}) {
        CAPTURE(name);
        const double gap = cornerGap(name, flat);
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
