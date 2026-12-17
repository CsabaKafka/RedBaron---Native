// Rasterizer, Schalter der Modelle und Bedienung der Bildschirme, ohne Fenster.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <set>

#include "app/commands.h"
#include "app/ui.h"
#include "render/raster.h"

using namespace rb;

extern int (*g_precheck)();

namespace {

std::filesystem::path gameDir() {
    if (const char* e = std::getenv("RB_GAME_DIR")) return e;
    return RB_GAME_DIR;
}
const int registered = [] {
    g_precheck = [] { return std::filesystem::exists(gameDir() / "VOLUME.RMF") ? 0 : 77; };
    return 0;
}();
const GameData& game() {
    static const GameData g(gameDir());
    return g;
}

Input key(Key k, char ch = 0) {
    Input i;
    i.key = k;
    i.ch = ch;
    return i;
}
Input mouse(Input::Type t, double x, double y, int button = 1) {
    Input i;
    i.type = t;
    i.x = x;
    i.y = y;
    i.button = button;
    return i;
}
Bytes shot(App& a) {
    Canvas c;
    a.draw(c);
    return c.fb.px;
}
Bytes render(const Model& m, const ModelView& v) {
    Framebuffer fb(320, 200);
    renderModel(fb, m, v);
    return fb.px;
}

} // namespace

TEST_CASE("Polygon: konkav, verdeckt, Nahebene") {
    Framebuffer fb(100, 100);
    Raster r(fb, 100, 1.0);
    // L-Form in Tiefe 100: die fehlende Ecke rechts oben bleibt leer.
    r.polygon({{-40, 100, -40}, {40, 100, -40}, {40, 100, 0}, {0, 100, 0}, {0, 100, 40}, {-40, 100, 40}}, 7, 0);
    CHECK(fb.px[fb.index(20, 20)] == 7);
    CHECK(fb.px[fb.index(80, 80)] == 7);
    CHECK(fb.px[fb.index(80, 20)] == 0);
    // Dahinter liegende Flaeche verdeckt nichts, davor liegende schon.
    r.polygon({{-90, 200, -90}, {90, 200, -90}, {90, 200, 90}, {-90, 200, 90}}, 9, 1);
    CHECK(fb.px[fb.index(20, 80)] == 7);
    CHECK(fb.px[fb.index(80, 20)] == 9);
    // Reicht hinter die Kamera: wird abgeschnitten, kein Absturz.
    r.polygon({{-50, -100, -10}, {50, -100, -10}, {0, 300, -10}}, 3, 0);
    r.line({0, -10, 0}, {0, 50, 5}, 4, 0, 2);
}

TEST_CASE("Schaden schaltet Alternativen um, statt beide zu zeichnen") {
    const auto m = loadModel(game(), "FOKDR1").model;
    ModelView v;
    v.yaw = 2.5;
    v.pitch = 0.4;
    v.detail = 3;
    const auto whole = render(m, v);
    v.state[1] = 1;
    CHECK(render(m, v) != whole);
    // Jedes Bauteil mit Schalter 1 und zwei Gruppen kommt nur einmal vor.
    int switched = 0;
    for (const auto& p : m.details[3].parts) switched += p.switchId == 1 && p.groupCount == 2;
    CHECK(switched == 3);
}

TEST_CASE("Alle Modelle, Detailstufen und Zustaende lassen sich zeichnen") {
    for (const auto& n : listModels(game())) {
        CAPTURE(n);
        const auto lm = loadModel(game(), n);
        for (std::size_t d = 0; d < lm.model.details.size(); ++d)
            for (int s = 0; s < 4; ++s) {
                ModelView v;
                v.yaw = s * 1.3;
                v.pitch = 0.6 - s * 0.4;
                v.distance = s == 3 ? 1.1 : 2.5;
                v.detail = d;
                v.state = {s, s, s};
                const auto px = render(lm.model, v);
                if (s == 0) CHECK(std::any_of(px.begin(), px.end(), [](auto c) { return c != 0; }));
            }
    }
}

TEST_CASE("Hauptmenue: Hinweis fuer spaetere Stufen, Untermenue, Beenden") {
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    const auto menu = shot(a);
    a.input(key(Key::Enter)); // FLY SINGLE MISSION
    const auto sub = shot(a);
    CHECK(sub != menu);
    a.input(key(Key::Enter)); // FLY A HISTORIC MISSION
    CHECK(shot(a) != sub);    // Hinweis
    a.input(key(Key::Escape));
    CHECK(shot(a) == sub);
    a.input(key(Key::Escape));
    CHECK(shot(a) == menu);
    a.input(mouse(Input::MouseDown, 160, 158)); // BEENDEN
    CHECK_FALSE(a.running());
}

TEST_CASE("Bildbetrachter blaettert durch alle 60 Bilder") {
    App a(game());
    a.push(makeImageViewer(a));
    a.applyChanges();
    const auto first = shot(a);
    std::set<Bytes> seen;
    for (int i = 0; i < 60; ++i) {
        seen.insert(shot(a));
        a.input(key(Key::Down));
        a.input(key(Key::Space));
        a.input(key(Key::PageDown));
        a.input(key(Key::Char, 'Q'));
        (void)shot(a);
        a.input(key(Key::Right));
    }
    CHECK(seen.size() == 60);
    CHECK(shot(a) == first);
}

TEST_CASE("Flugzeugbetrachter: alle Modelle, Zone einfaerben, Aufloesung") {
    App a(game());
    a.push(makeModelViewer(a, "FOKDR1"));
    a.applyChanges();
    const auto before = shot(a);
    CHECK(before.size() == 1280u * 800u);
    a.input(key(Key::Char, '1'));
    a.input(mouse(Input::MouseDown, 65, 25)); // Farbe 0 in der Auswahl
    a.input(key(Key::Escape));                // schliesst nur die Auswahl
    REQUIRE(a.running());
    CHECK(shot(a) != before);
    a.input(key(Key::Backspace));
    CHECK(shot(a) == before);
    a.input(key(Key::Char, 'R'));
    CHECK(shot(a).size() == 320u * 200u);
    for (int i = 0; i < 34; ++i) {
        for (char c : {'S', 'P', 'V', 'D', 'Q'}) a.input(key(Key::Char, c));
        a.input(key(Key::Down));
        (void)shot(a);
        a.input(key(Key::Right));
    }
    a.input(key(Key::Escape));
    CHECK_FALSE(a.running());
}

TEST_CASE("Ausgabe in den Spieleordner wird verweigert") {
    const auto& g = game();
    CHECK(isInside(g.folder() / "x" / "y.png", g.folder()));
    CHECK(isInside(g.folder(), g.folder()));
    CHECK_FALSE(isInside(std::filesystem::temp_directory_path() / "y.png", g.folder()));
    const auto target = g.folder() / "verboten";
    const auto u8 = target.u8string();
    CHECK_THROWS_AS(runCommand({"--export-images", std::string(u8.begin(), u8.end())}, g, [](const std::string&) {}), FormatError);
    CHECK_FALSE(std::filesystem::exists(target));
}
