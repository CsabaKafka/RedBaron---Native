// Rasterizer, Schalter der Modelle und Bedienung der Bildschirme, ohne Fenster.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <tuple>

#include <SDL3/SDL.h>

#include "app/aceliveries.h"
#include "app/commands.h"
#include "app/motion.h"
#include "app/ui.h"
#include "formats/aces.h"
#include "formats/model.h"
#include "formats/world.h"
#include "render/raster.h"
#include "render/textured.h"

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
// Linksklick: Druecken und Loslassen an derselben Stelle.
void click(App& a, double x, double y) {
    a.input(mouse(Input::MouseDown, x, y));
    if (a.running()) a.input(mouse(Input::MouseUp, x, y));
}
// Pfeil der Pfeilraute gedrueckt halten: Die Kamera gleitet, solange er gedrueckt ist.
void hold(App& a, double x, double y, double seconds) {
    a.input(mouse(Input::MouseDown, x, y));
    CHECK(a.animating());
    a.update(seconds);
    a.input(mouse(Input::MouseUp, x, y));
    CHECK_FALSE(a.animating());
    a.input(mouse(Input::MouseLeave, 0, 0));
}
// Mitte des Namensknopfs einer Option in GRAPHICS OPTIONS: 0 alle, 1 Aufloesung, 2 Echtfarben,
// 3 Himmel, 4 Modelle; dazu die Mitten der Knoepfe ON und OFF daneben.
constexpr int kGraphicsRow[] = {30, 56, 80, 104, 128, 152};
constexpr double kOnX = 131.5, kOffX = 152.5;
// Schaltet eine Option im Menue GRAPHICS OPTIONS um: Taste G, Klick, Taste G. Danach ist die Maus
// ausserhalb des Fensters, der Test setzt sie selbst wieder.
void toggleGraphics(App& a, int option) {
    a.input(key(Key::Char, 'G'));
    click(a, 76.5, kGraphicsRow[option] + 0.5);
    a.input(key(Key::Char, 'G'));
    a.input(mouse(Input::MouseLeave, 0, 0));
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

TEST_CASE("Hauptmenue: Untermenue, Hinweis, Bildbetrachter auf F2, Flugzeuge, F3, Beenden") {
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    REQUIRE(a.drawsCursor());
    const auto menu = shot(a);
    a.input(mouse(Input::MouseDown, 80, 66)); // FLY SINGLE MISSION: Druecken allein loest nichts aus
    a.input(mouse(Input::MouseUp, 80, 86));   // Loslassen auf CAREER MENU auch nicht
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    click(a, 80, 66);
    const auto sub = shot(a);
    CHECK(sub != menu);
    a.input(mouse(Input::MouseMove, 90, 45)); // FLY A HISTORIC MISSION hervorgehoben
    const auto hot = shot(a);
    CHECK(hot != sub);
    click(a, 90, 45);
    CHECK(shot(a) != hot); // Hinweis
    a.input(key(Key::Escape)); // schliesst nur den Hinweis
    CHECK(shot(a) == hot);
    click(a, 230, 170); // RETURN TO MAIN
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    // Tastatur im Untermenue: Leertaste loest aus wie Enter, Esc geht je eine Ebene zurueck.
    a.input(key(Key::Down));  // DOGFIGHT A FAMOUS ACE
    a.input(key(Key::Down));  // FLY SINGLE MISSION
    a.input(key(Key::Space));
    CHECK(shot(a) == sub);
    a.input(key(Key::Down));  // FLY A HISTORIC MISSION
    const auto selected = shot(a);
    CHECK(selected != sub);
    a.input(key(Key::Space)); // Hinweis
    CHECK(shot(a) != selected);
    a.input(key(Key::Escape));
    CHECK(shot(a) == selected);
    a.input(key(Key::Escape));
    REQUIRE(a.running());
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    a.input(key(Key::F2));
    CHECK_FALSE(a.drawsCursor()); // Bildbetrachter
    a.input(key(Key::Escape));
    CHECK(shot(a) == menu);
    // Tastatur: erste Pfeiltaste waehlt DOGFIGHT, dann drei nach unten auf VIEW AIRPLANES.
    for (int i = 0; i < 4; ++i) a.input(key(Key::Down));
    a.input(key(Key::Enter));
    const auto airplanes = shot(a); // VIEW AIRPLANES: Dialog VIEW WHOSE AIRPLANES?
    CHECK(airplanes.size() == 320u * 200u);
    CHECK(airplanes != menu);
    CHECK(a.drawsCursor());
    a.input(key(Key::Escape));
    REQUIRE(a.running());
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    a.input(key(Key::F3)); // eigener 3D-Betrachter
    CHECK(shot(a).size() == 1280u * 800u);
    a.input(key(Key::Escape));
    REQUIRE(a.running());
    a.input(key(Key::Escape)); // Esc und Rechtsklick im Hauptmenue tun nichts
    click(a, 200, 100);
    a.input(mouse(Input::MouseDown, 200, 100, 3));
    a.input(mouse(Input::MouseUp, 200, 100, 3));
    REQUIRE(a.running());
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    App b(game());
    b.push(makeMainMenu(b));
    b.applyChanges();
    b.input(mouse(Input::MouseDown, 80, 166)); // QUIT
    CHECK(b.running());
    b.input(mouse(Input::MouseUp, 80, 166));
    CHECK_FALSE(b.running());
}

TEST_CASE("Pfeiltasten laufen spaltenweise im Kreis, der Mauszeiger folgt") {
    using P = std::pair<double, double>;
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    a.input(key(Key::Down)); // DOGFIGHT A FAMOUS ACE, Knopf 17..142 x 38..55
    CHECK(a.takeMouseWarp() == P{79.5, 46.5});
    a.input(key(Key::Up)); // vom ersten auf den letzten: QUIT
    CHECK(a.takeMouseWarp() == P{79.5, 166.5});
    a.input(key(Key::Down)); // vom letzten wieder auf den ersten
    CHECK(a.takeMouseWarp() == P{79.5, 46.5});
    a.input(key(Key::Up));
    a.input(key(Key::Enter)); // QUIT
    CHECK_FALSE(a.running());

    App b(game());
    b.push(makeSingleMissionMenu(b));
    b.applyChanges();
    for (int i = 0; i < 7; ++i) b.input(key(Key::Down)); // links unten, BEST MISSIONS
    CHECK(b.takeMouseWarp() == P{89.5, 170.5});
    b.input(key(Key::Down)); // rechts oben, STOP A BOMBING RAID
    CHECK(b.takeMouseWarp() == P{228.5, 45.5});
    for (int i = 0; i < 6; ++i) b.input(key(Key::Down)); // rechts unten, RETURN TO MAIN
    CHECK(b.takeMouseWarp() == P{228.5, 170.5});
    b.input(key(Key::Down)); // wieder links oben
    CHECK(b.takeMouseWarp() == P{89.5, 45.5});
    b.input(key(Key::Right));
    CHECK(b.takeMouseWarp() == P{228.5, 45.5});
}

// Vergleich mit DOSBox-Screenshots des Originals (referenz/, nicht im Repository).
TEST_CASE("Menues gleichen den Screenshots des Originals pixelgenau") {
    struct Ref {
        const char* file;
        bool sub;
        int mx, my; // Mausposition im Screenshot
    };
    for (const Ref r : {Ref{"ps_000.png", false, 166, 63}, Ref{"ps_001.png", false, 131, 67},
                        Ref{"ps_002.png", true, 285, 25}, Ref{"ps_003.png", true, 139, 43}}) {
        const auto file = std::filesystem::path(RB_REFERENCE_DIR) / r.file;
        if (!std::filesystem::exists(file)) {
            MESSAGE("Uebersprungen, fehlt: " << file.string());
            continue;
        }
        SDL_Surface* png = SDL_LoadPNG(file.string().c_str());
        REQUIRE_MESSAGE(png, SDL_GetError());
        App a(game());
        a.push(r.sub ? makeSingleMissionMenu(a) : makeMainMenu(a));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, r.mx + 0.5, r.my + 0.5));
        Canvas c;
        a.draw(c);
        int wrong = -1;
        if (png->format == SDL_PIXELFORMAT_INDEX8 && png->w == 320 && png->h == 200) {
            wrong = 0;
            for (int y = 0; y < 200; ++y)
                for (int x = 0; x < 320; ++x)
                    wrong += static_cast<const Uint8*>(png->pixels)[y * png->pitch + x] != c.fb.px[c.fb.index(x, y)];
        }
        SDL_DestroySurface(png);
        INFO(r.file);
        CHECK(wrong == 0);
    }
}

TEST_CASE("VIEW AIRPLANES: blaettern im Kreis, Knoepfe, Pfeilraute, zurueck") {
    App b(game());
    b.push(makeMainMenu(b));
    b.applyChanges();
    click(b, 80, 106);  // VIEW AIRPLANES
    click(b, 150, 78);  // German Air Service
    REQUIRE(b.running());
    b.input(mouse(Input::MouseLeave, 0, 0));
    const auto first = shot(b);

    // Alle 10 deutschen Flugzeuge lassen sich zeigen, NEXT laeuft am Ende wieder auf das erste.
    std::set<Bytes> seen{first};
    for (int i = 0; i < 9; ++i) {
        click(b, 160, 186); // NEXT
        b.input(mouse(Input::MouseLeave, 0, 0));
        seen.insert(shot(b));
    }
    CHECK(seen.size() == 10u);
    click(b, 160, 186);
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == first);
    click(b, 55, 186); // PREVIOUS vom ersten auf das letzte
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) != first);
    b.input(key(Key::PageDown));
    CHECK(shot(b) == first);

    // Pfeilraute: Die Kamera gleitet, solange ein Pfeil gedrueckt ist (Wunsch des Nutzers; im
    // Original je Klick ein Schritt, hoch/runter Zoom). Ein kurzer Klick ohne Zeit dazwischen
    // bewegt nichts, ohne Eingabe bewegt sich nichts (wie ps_006/ps_007).
    click(b, 43, 159);
    click(b, 35, 167);
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == first);
    hold(b, 43, 159, 0.1); // rechts
    const auto right = shot(b);
    CHECK(right != first);
    b.update(5.0);
    CHECK(shot(b) == right);
    hold(b, 27, 159, 0.1); // links: zurueck
    CHECK(shot(b) == first);
    hold(b, 35, 167, 0.1); // runter
    CHECK(shot(b) != first);
    hold(b, 35, 151, 0.1); // hoch: wieder zurueck
    CHECK(shot(b) == first);
    hold(b, 35, 151, 2.0); // hoch bis zur Grenze
    const auto top = shot(b);
    CHECK(top != first);
    hold(b, 35, 151, 1.0);
    CHECK(shot(b) == top);
    b.input(mouse(Input::MouseDown, 35, 167)); // Mauszeiger verlaesst den Pfeil: Bewegung endet
    b.input(mouse(Input::MouseMove, 80, 120));
    CHECK_FALSE(b.animating());
    b.update(1.0);
    b.input(mouse(Input::MouseUp, 80, 120));
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == top);
    hold(b, 35, 167, 1.2); // von 0,6 zurueck auf 0
    CHECK(shot(b) == first);
    // Die Kameraposition bleibt beim Blaettern erhalten (Angabe des Nutzers zum Original).
    hold(b, 43, 159, 0.1);
    click(b, 160, 186); // NEXT
    click(b, 55, 186);  // PREVIOUS
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == right);
    hold(b, 27, 159, 0.1);
    CHECK(shot(b) == first);

    // ROTATE: Kamera kreist, bis der Knopf erneut gedrueckt wird; R schaltet ebenso.
    const auto still = shot(b);
    click(b, 284, 157);
    CHECK(b.animating());
    b.update(1.0);
    b.input(mouse(Input::MouseLeave, 0, 0));
    const auto turned = shot(b);
    CHECK(turned != still);
    b.input(key(Key::Char, 'A')); // Steuertaste, hier ohne Wirkung
    CHECK(b.animating());
    b.input(key(Key::Char, 'R'));
    CHECK_FALSE(b.animating());
    b.update(1.0);
    CHECK(shot(b) != turned); // ausgeschaltet: Knopf nicht mehr hervorgehoben, Bild steht
    const auto stopped = shot(b);
    b.update(1.0);
    CHECK(shot(b) == stopped);

    // Pfeiltasten waehlen die Knoepfe reihum (PREVIOUS, NEXT, BACK, ROTATE), der Mauszeiger
    // folgt; Enter loest aus.
    using P = std::pair<double, double>;
    b.input(key(Key::Right));
    CHECK(b.takeMouseWarp() == P{54.5, 186.5});
    b.input(key(Key::Left));
    CHECK(b.takeMouseWarp() == P{284.5, 157.5});
    b.input(key(Key::Enter));
    CHECK(b.animating());
    b.input(key(Key::Space));
    CHECK_FALSE(b.animating());
    b.input(key(Key::Left));
    CHECK(b.takeMouseWarp() == P{264.5, 186.5});
    b.input(key(Key::Enter)); // BACK: zurueck zur Auswahl (Wunsch des Nutzers)
    REQUIRE(b.running());
    b.input(mouse(Input::MouseLeave, 0, 0));
    App c(game());
    c.push(makeMainMenu(c));
    c.applyChanges();
    const auto menu = shot(c);
    click(c, 80, 106);
    c.input(mouse(Input::MouseLeave, 0, 0));
    const auto dialog = shot(c);
    CHECK(shot(b) == dialog);
    click(b, 150, 78); // German Air Service, Esc fuehrt ebenso zurueck
    b.input(key(Key::Escape));
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == dialog);
    click(b, 150, 78); // Rechtsklick ebenso
    b.input(mouse(Input::MouseDown, 160, 60, 3));
    b.input(mouse(Input::MouseUp, 160, 60, 3));
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == dialog);
    b.input(key(Key::Escape)); // aus der Auswahl ins Hauptmenue
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == menu);
}

TEST_CASE("VIEW WHOSE AIRPLANES?: Seiten, CANCEL, Famous Aces, Kamera bleibt in der Sitzung") {
    using P = std::pair<double, double>;
    auto fresh = [](const char* plane, int rightHolds) {
        App c(game());
        c.push(makeAirplaneViewer(c, plane));
        c.applyChanges();
        for (int i = 0; i < rightHolds; ++i) hold(c, 43, 159, 0.1);
        c.input(mouse(Input::MouseLeave, 0, 0));
        return shot(c);
    };
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    a.input(mouse(Input::MouseLeave, 0, 0));
    const auto menu = shot(a);
    click(a, 80, 106);
    a.input(mouse(Input::MouseLeave, 0, 0));
    const auto dialog = shot(a);
    CHECK(dialog != menu);
    CHECK(a.drawsCursor());
    click(a, 149, 140); // CANCEL
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    click(a, 80, 106);
    a.input(mouse(Input::MouseDown, 20, 20, 3)); // Rechtsklick wie CANCEL
    a.input(mouse(Input::MouseUp, 20, 20, 3));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);

    // Famous Aces: Liste der Asse, Esc fuehrt zur Auswahl zurueck.
    click(a, 80, 106);
    click(a, 150, 120);
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) != dialog);
    a.input(key(Key::Escape));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == dialog);

    // Tastatur: Knoepfe reihum, der Mauszeiger folgt; Royal Flying Corps beginnt mit der Nieuport 11 (ps_085).
    a.input(key(Key::Down));
    CHECK(a.takeMouseWarp() == P{152.5, 78.5});
    a.input(key(Key::Up));
    CHECK(a.takeMouseWarp() == P{149.5, 140.5});
    a.input(key(Key::Down));
    a.input(key(Key::Down));
    CHECK(a.takeMouseWarp() == P{152.5, 99.5});
    a.input(key(Key::Enter));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == fresh("Nieuport 11", 0));
    std::set<Bytes> seen;
    for (int i = 0; i < 12; ++i) {
        seen.insert(shot(a));
        a.input(key(Key::PageDown));
    }
    CHECK(seen.size() == 12u);

    // BACK fuehrt zur Auswahl zurueck (Wunsch des Nutzers). Die Kamera bleibt erhalten (Angabe
    // des Nutzers: Anfangsansicht nur nach Neustart), auch ueber das Hauptmenue hinweg.
    hold(a, 43, 159, 0.1); // rechts
    click(a, 264, 186); // BACK
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == dialog);
    click(a, 149, 140); // CANCEL
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    click(a, 80, 106);
    click(a, 150, 78); // German Air Service beginnt mit der Fokker Eindecker (ps_016 = ps_006)
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) != fresh("Fokker Eindecker", 0));
    CHECK(shot(a) == fresh("Fokker Eindecker", 1));
}

namespace {
// Abweichende Pixel eines Screenshots; skip: Pixel, die nicht verglichen werden.
template <class Skip>
std::pair<int, int> compareShot(const char* name, const Canvas& c, Skip skip) {
    const auto file = std::filesystem::path(RB_REFERENCE_DIR) / name;
    if (!std::filesystem::exists(file)) return {-2, 0};
    SDL_Surface* png = SDL_LoadPNG(file.string().c_str());
    REQUIRE_MESSAGE(png, SDL_GetError());
    int wrong = -1, compared = 0;
    if (png->format == SDL_PIXELFORMAT_INDEX8 && png->w == 320 && png->h == 200) {
        wrong = 0;
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                if (skip(x, y)) continue;
                ++compared;
                wrong += static_cast<const Uint8*>(png->pixels)[y * png->pitch + x] != c.fb.px[c.fb.index(x, y)];
            }
    }
    SDL_DestroySurface(png);
    return {wrong, compared};
}
} // namespace

TEST_CASE("VIEW WHOSE AIRPLANES?: gleicht ps_015 pixelgenau, German Air Service ps_016") {
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    click(a, 80, 106);
    a.input(mouse(Input::MouseMove, 0.5, 199.5)); // Mauszeiger wie im Screenshot
    Canvas c;
    a.draw(c);
    const auto [wrong, compared] = compareShot("ps_015.png", c, [](int, int) { return false; });
    if (wrong == -2) MESSAGE("Uebersprungen, fehlt: ps_015.png");
    else CHECK(wrong == 0);

    // Nach German Air Service: Rahmen wie ps_016 (gleich ps_006). Ausgenommen sind die Szene, das
    // geaenderte Textfeld und CONTINUE, unter dem im Screenshot der Mauszeiger steht (das Original
    // hebt nicht hervor).
    click(a, 150, 78);
    a.input(mouse(Input::MouseLeave, 0, 0));
    Canvas d;
    a.draw(d);
    const auto [wrong2, compared2] = compareShot("ps_016.png", d, [](int x, int y) {
        return (y >= 50 && y < 140) || (y >= 141 && y <= 175 && x >= 60) || (x >= 219 && x <= 310 && y >= 178 && y <= 195);
    });
    if (wrong2 == -2) MESSAGE("Uebersprungen, fehlt: ps_016.png");
    else {
        CHECK(compared2 > 24000);
        CHECK(wrong2 == 0);
    }
}

namespace {
// Innenflaeche des Knopfs BACK; das Original zeigt dort CONTINUE (Umbenennung auf Wunsch des
// Nutzers), der Knopfrand wird weiter verglichen.
bool backLabel(int x, int y) { return x >= 221 && x <= 308 && y >= 180 && y <= 193; }

// Hauptmenue -> VIEW AIRPLANES -> Famous Aces.
void openAceList(App& a) {
    a.push(makeMainMenu(a));
    a.applyChanges();
    click(a, 80, 106);
    click(a, 150, 120);
}
} // namespace

// Liste der Asse gegen ps_017 bis ps_022, ganzes Bild einschliesslich Mauszeiger. Auswahl und
// Bildlauf wie im Screenshot, hergestellt mit der Pfeiltaste.
TEST_CASE("Famous Aces: Liste gleicht ps_017 bis ps_022 pixelgenau") {
    struct Ref {
        const char* file;
        int downs, mx, my;
    };
    for (const Ref r : {Ref{"ps_017.png", 0, 316, 199}, Ref{"ps_018.png", 0, 0, 198}, Ref{"ps_019.png", 0, 0, 199},
                        Ref{"ps_020.png", 1, 0, 199}, Ref{"ps_021.png", 21, 0, 199}, Ref{"ps_022.png", 24, 0, 199}}) {
        App a(game());
        openAceList(a);
        for (int i = 0; i < r.downs; ++i) a.input(key(Key::Down));
        a.input(mouse(Input::MouseMove, r.mx + 0.5, r.my + 0.5));
        Canvas c;
        a.draw(c);
        const auto [wrong, compared] = compareShot(r.file, c, [](int, int) { return false; });
        INFO(r.file);
        if (wrong == -2) MESSAGE("Uebersprungen, fehlt: " << r.file);
        else {
            CHECK(compared == 64000);
            CHECK(wrong == 0);
        }
    }
}

TEST_CASE("Famous Aces: CANCEL, SELECT, BACK, Auswahl mit Maus und Pfeilen") {
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    click(a, 80, 106);
    a.input(mouse(Input::MouseLeave, 0, 0));
    const auto dialog = shot(a);
    click(a, 150, 120);
    a.input(mouse(Input::MouseLeave, 0, 0));
    const auto list = shot(a);
    CHECK(list != dialog);

    // CANCEL und Rechtsklick fuehren zur Auswahl zurueck (Wunsch des Nutzers; Original: Hauptmenue).
    click(a, 120, 188);
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == dialog);
    click(a, 150, 120);
    a.input(mouse(Input::MouseDown, 60, 150, 3));
    a.input(mouse(Input::MouseUp, 60, 150, 3));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == dialog);

    // Pfeilfeld unten wie die Pfeiltaste, Klick auf eine Zeile waehlt sie.
    click(a, 150, 120);
    click(a, 205, 96);
    a.input(mouse(Input::MouseLeave, 0, 0));
    const auto second = shot(a);
    CHECK(second != list);
    click(a, 205, 48); // Pfeilfeld oben
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == list);
    a.input(key(Key::Down));
    CHECK(shot(a) == second);
    click(a, 60, 46); // Zeile 1
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == second);
    click(a, 60, 40); // Zeile 0
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == list);

    // SELECT zeigt die Flugzeuge des Asses (Richthofen: Albatros D.III, D.Va, Fokker Dr.I);
    // BACK fuehrt zur Liste zurueck.
    click(a, 200, 188);
    a.input(mouse(Input::MouseLeave, 0, 0));
    const auto viewer = shot(a);
    CHECK(viewer != list);
    std::set<Bytes> seen;
    for (int i = 0; i < 3; ++i) {
        seen.insert(shot(a));
        a.input(key(Key::PageDown));
    }
    CHECK(seen.size() == 3u);
    CHECK(shot(a) == viewer);
    click(a, 264, 186);
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == list);
    a.input(key(Key::Enter)); // Enter wie SELECT
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == viewer);
}

// Ass-Ansicht: Titelleiste (Zeilen 0..11, darunter Himmel) und untere Leiste (ab Zeile 176) gegen
// ps_023 (von Richthofen, ACE.DAT 0) und ps_026 (Mannock, ACE.DAT 11). Szene, Lackierung und
// Textfeld (ROTATE auf Wunsch des Nutzers) sind noch nicht vergleichbar.
TEST_CASE("Famous Aces: Rahmen der Ass-Ansicht gleicht ps_023 und ps_026") {
    struct Ref {
        const char* file;
        std::size_t ace;
    };
    for (const Ref r : {Ref{"ps_023.png", 0}, Ref{"ps_026.png", 11}}) {
        App a(game());
        a.push(makeAceViewer(a, r.ace));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        Canvas c;
        a.draw(c);
        const auto [wrong, compared] = compareShot(r.file, c, [](int x, int y) { return (y > 11 && y < 176) || backLabel(x, y); });
        INFO(r.file);
        if (wrong == -2) MESSAGE("Uebersprungen, fehlt: " << r.file);
        else {
            CHECK(compared == 36 * 320 - 88 * 14);
            CHECK(wrong == 0);
        }
    }
}

// Je Ass das erste Bild (ps_028 bis ps_074): Titelleiste und Himmel (Zeilen 0..39) pixelgenau. Der
// Himmel haengt an der Horizontzeile des Asses; darunter beginnen Gelaende und Flugzeug.
TEST_CASE("Famous Aces: Titel und Himmel je Ass gleichen den Screenshots") {
    struct Ref {
        const char* file;
        std::size_t ace;
    };
    const Ref refs[] = {{"ps_028.png", 0},  {"ps_031.png", 1},  {"ps_038.png", 2},  {"ps_043.png", 3},  {"ps_051.png", 4},
                        {"ps_047.png", 5},  {"ps_054.png", 6},  {"ps_036.png", 7},  {"ps_042.png", 8},  {"ps_049.png", 9},
                        {"ps_050.png", 10}, {"ps_056.png", 11}, {"ps_058.png", 12}, {"ps_063.png", 13}, {"ps_069.png", 14},
                        {"ps_074.png", 15}, {"ps_055.png", 16}, {"ps_065.png", 17}, {"ps_072.png", 18}, {"ps_073.png", 19},
                        {"ps_068.png", 20}, {"ps_060.png", 21}, {"ps_064.png", 22}, {"ps_067.png", 23}, {"ps_071.png", 24}};
    for (const Ref r : refs) {
        App a(game());
        a.push(makeAceViewer(a, r.ace));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        Canvas c;
        a.draw(c);
        const auto [wrong, compared] = compareShot(r.file, c, [](int, int y) { return y > 39; });
        INFO(r.file);
        if (wrong == -2) MESSAGE("Uebersprungen, fehlt: " << r.file);
        else {
            CHECK(compared == 40 * 320);
            CHECK(wrong == 0);
        }
    }
}

// Die Tabelle der Ass-Lackierungen deckt jedes Flugzeug jedes Asses der losen Dateien genau einmal ab,
// jedes Ass hat eine Szene.
TEST_CASE("Famous Aces: Lackierung und Szene fuer jedes Ass-Flugzeug") {
    const auto aces = parseAces(game().load("ACE.DAT"), game().load("APLANE.DAT"));
    REQUIRE(aces.size() == 25u);
    std::size_t planes = 0;
    for (const auto& ace : aces) {
        INFO(ace.name);
        int scenes = 0;
        for (const auto& s : kAceScenes) scenes += ace.name == s.ace;
        CHECK(scenes == 1);
        for (const auto& p : ace.planes) {
            int found = 0;
            for (const auto& l : kAceLiveries) found += ace.name == l.ace && p.type == l.type;
            CHECK(found == 1);
            ++planes;
        }
    }
    CHECK(planes == std::size(kAceLiveries));
    // Die Lackierung wirkt: Richthofens Albatros D.III ist rot (Farbe 35), im normalen Betrachter
    // traegt die D.III die Standardfarben ohne Rot.
    auto count35 = [](App& app) {
        Canvas c;
        app.draw(c);
        return std::count(c.fb.px.begin(), c.fb.px.end(), std::uint8_t{35});
    };
    App a(game());
    a.push(makeAceViewer(a, 0));
    a.applyChanges();
    App b(game());
    b.push(makeAirplaneViewer(b, "Albatros D. III"));
    b.applyChanges();
    CHECK(count35(a) > 200);
    CHECK(count35(b) == 0);
}

// Abzeichen (Schalter 2) nur beim Ass, das sie im Original traegt. Udets Eindecker (ACE.DAT 1, ps_031)
// und Boelckes (ACE.DAT 5, ps_047) haben dieselbe Lackierung und Szene wie die Eindecker in VIEW
// AIRPLANES; nur Udets zeigt den roten Streifen (Gruppe 0). Verglichen wird die Szene unter der
// Titelleiste (Zeilen 40..139).
TEST_CASE("Famous Aces: Abzeichen nur beim eigenen Ass") {
    int marked = 0;
    for (const auto& l : kAceLiveries) {
        INFO(l.ace << " " << l.type);
        CHECK(l.marking >= -1);
        CHECK(l.marking <= 3);
        marked += l.marking >= 0;
    }
    CHECK(marked == 16);

    auto scene = [](std::unique_ptr<Screen> (*make)(App&, std::size_t), std::size_t ace) {
        App a(game());
        a.push(make(a, ace));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        Canvas c;
        a.draw(c);
        return std::vector<std::uint8_t>(c.fb.px.begin() + 40 * 320, c.fb.px.begin() + 140 * 320);
    };
    auto plain = [](const AirplaneOptions& o) {
        App a(game());
        a.push(makeAirplaneViewer(a, o));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        Canvas c;
        a.draw(c);
        return std::vector<std::uint8_t>(c.fb.px.begin() + 40 * 320, c.fb.px.begin() + 140 * 320);
    };
    AirplaneOptions o;
    o.first = "Fokker Eindecker";
    const auto normal = plain(o);
    const auto udet = scene(makeAceViewer, 1);
    const auto boelcke = scene(makeAceViewer, 5);
    auto differ = [](const std::vector<std::uint8_t>& x, const std::vector<std::uint8_t>& y) {
        int n = 0;
        for (std::size_t i = 0; i < x.size(); ++i) n += x[i] != y[i];
        return n;
    };
    CHECK(differ(boelcke, normal) == 0);
    int diff = 0, red = 0;
    for (std::size_t i = 0; i < normal.size(); ++i)
        if (udet[i] != normal[i]) {
            ++diff;
            red += udet[i] >= 24 && udet[i] <= 35; // Rotreihe von FIGHTER.PAL (85,0,0 bis 166,44,44)
        }
    CHECK(diff > 20);
    CHECK(red == diff);

    // Die D.VII zeigt in VIEW AIRPLANES kein "LO" (ps_084), obwohl das Modell es als Gruppe 0 enthaelt.
    o.first = "Fokker D. VII";
    const auto d7 = plain(o);
    o.marking = -1;
    CHECK(differ(plain(o), d7) == 0);
    o.marking = 0;
    CHECK(differ(plain(o), d7) > 20);
}

// Zone 5 der S.E.5a ist die Motorhaube: bei Ball rot (Farbe 26, ps_070), bei Mannock gruen wie in
// VIEW AIRPLANES (ps_057, ps_092). Farbe 26 traegt an Balls S.E.5a nur die Motorhaube.
TEST_CASE("Famous Aces: Motorhaube der S.E.5a") {
    auto count26 = [](std::size_t ace) {
        App a(game());
        a.push(makeAceViewer(a, ace));
        a.applyChanges();
        click(a, 160, 186); // NEXT: zweites Flugzeug, die S.E.5a
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        Canvas c;
        a.draw(c);
        return std::count(c.fb.px.begin() + 40 * 320, c.fb.px.begin() + 140 * 320, std::uint8_t{26});
    };
    CHECK(count26(14) > 200); // Ball
    CHECK(count26(11) == 0);  // Mannock
}

// GRAPHICS OPTIONS schaltet VIEW AIRPLANES auf 1280x800 und zurueck; die Einstellung gehoert zur Sitzung.
// Rahmen, Titel und untere Leiste sind die 320x200-Grafik, 4-fach vergroessert; das Flugzeug ist
// feiner gerechnet (4x4-Bloecke mit mehr als einer Farbe).
TEST_CASE("VIEW AIRPLANES: hohe Aufloesung aus GRAPHICS OPTIONS") {
    App a(game());
    a.push(makeAirplaneViewer(a, "Fokker Dr. I"));
    a.applyChanges();
    a.input(mouse(Input::MouseMove, 319.5, 199.5));
    Canvas lo;
    a.draw(lo);
    REQUIRE(lo.fb.width == 320);
    a.input(key(Key::Char, 'H')); // die frueheren Tasten H, F und M schalten nichts mehr
    a.input(key(Key::Char, 'F'));
    a.input(key(Key::Char, 'M'));
    CHECK(shot(a) == lo.fb.px);
    toggleGraphics(a, 1);
    a.input(mouse(Input::MouseMove, 319.5, 199.5));
    CHECK(a.airplaneHighRes);
    Canvas hi;
    a.draw(hi);
    REQUIRE(hi.fb.width == 1280);
    REQUIRE(hi.fb.height == 800);
    int frameWrong = 0, fineBlocks = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x) {
            const auto c0 = hi.fb.px[hi.fb.index(4 * x, 4 * y)];
            bool uniform = true;
            for (int j = 0; j < 4; ++j)
                for (int i = 0; i < 4; ++i) uniform &= hi.fb.px[hi.fb.index(4 * x + i, 4 * y + j)] == c0;
            if (y < 12 || y >= 140) frameWrong += !uniform || c0 != lo.fb.px[lo.fb.index(x, y)];
            else fineBlocks += !uniform;
        }
    CHECK(frameWrong == 0);
    CHECK(fineBlocks > 100);

    // Bleibt beim naechsten Oeffnen, das Menue schaltet zurueck auf das Bild des Originals.
    a.input(key(Key::Escape));
    a.applyChanges();
    a.push(makeAirplaneViewer(a, "Fokker Dr. I"));
    a.applyChanges();
    a.input(mouse(Input::MouseMove, 319.5, 199.5));
    Canvas again;
    a.draw(again);
    CHECK(again.fb.width == 1280);
    toggleGraphics(a, 1);
    a.input(mouse(Input::MouseMove, 319.5, 199.5));
    Canvas back;
    a.draw(back);
    CHECK(back.fb.width == 320);
    CHECK(back.fb.px == lo.fb.px);
}

// Blaettern durch beide Seiten: Titel und Himmel (Zeilen 0..35; der obere Fluegel des Dreideckers
// reicht bis Zeile 37) gleichen ps_075 bis ps_096 in der
// Reihenfolge der Screenshots (German Air Service ab ps_075, Royal Flying Corps ab ps_085).
TEST_CASE("VIEW AIRPLANES: Reihenfolge, Titel und Himmel gleichen ps_075 bis ps_096") {
    for (const auto [first, count, plane] : {std::tuple{75, 10, "Fokker Eindecker"}, std::tuple{85, 12, "Nieuport 11"}}) {
        App a(game());
        AirplaneOptions o;
        o.force = first == 75 ? AirForce::Central : AirForce::Allied;
        a.push(makeAirplaneViewer(a, o));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        for (int i = 0; i < count; ++i) {
            const std::string file = "ps_0" + std::to_string(first + i) + ".png";
            Canvas c;
            a.draw(c);
            const auto [wrong, compared] = compareShot(file.c_str(), c, [](int, int y) { return y > 35; });
            INFO(file);
            if (wrong == -2) MESSAGE("Uebersprungen, fehlt: " << file);
            else {
                CHECK(compared == 36 * 320);
                CHECK(wrong == 0);
            }
            a.input(key(Key::PageDown));
        }
        (void)plane;
    }
}

// Landschaft aus PTPLANE.TBL/.WLD: Schwerpunkte von Fahne, Hangar, Baeumen und Turm (je Farben in
// einem Ausschnitt) liegen hoechstens 3 Pixel neben denen der Screenshots. Die Drehwinkel von ps_009
// (-15,81 Grad) und ps_004 (88,74 Grad) stammen aus der gemeinsamen Anpassung aller gedrehten
// Bilder; die Flugzeugkamera allein ergibt fuer ps_004 88,9 Grad. Der Huegel fehlt, weil ihn das
// Flugzeug im Original teilweise verdeckt.
TEST_CASE("VIEW AIRPLANES: Landschaft steht wie in ps_075, ps_085, ps_009 und ps_004") {
    struct Obj {
        const char* name;
        std::vector<int> colors;
        int y0, y1, x0, x1;
    };
    struct Shot {
        const char* file;
        const char* plane;
        double turnDeg;
        std::vector<Obj> objs;
    };
    const std::vector<int> trees{133, 134, 120, 123};
    const std::vector<int> hangar{16, 21, 32, 65, 68, 72, 76, 79, 132, 73, 82, 12, 19, 20, 22, 23};
    const Shot shots[] = {
        {"ps_075.png", "Fokker Eindecker", 0,
         {{"Fahne", {78, 64, 84, 30, 135}, 55, 84, 40, 70}, {"Hangar", hangar, 65, 84, 95, 140}, {"Baeume", trees, 65, 84, 290, 320}}},
        {"ps_085.png", "Nieuport 11", 0,
         {{"Fahne", {78, 79, 29, 105, 20}, 50, 80, 40, 70}, {"Hangar", hangar, 61, 80, 95, 140}, {"Baeume", trees, 61, 80, 290, 320}}},
        {"ps_009.png", "Fokker Eindecker", -15.81, {{"Fahne", {78, 64, 84, 30, 135}, 55, 84, 85, 115}, {"Baeume", trees, 65, 84, 190, 260}}},
        {"ps_004.png", "Spad 7", 88.74, {{"Turm", {69, 66, 43, 124, 127}, 55, 78, 200, 270}, {"Baeume", trees, 55, 78, 40, 80}}}};
    for (const Shot& s : shots) {
        const auto file = std::filesystem::path(RB_REFERENCE_DIR) / s.file;
        if (!std::filesystem::exists(file)) {
            MESSAGE("Uebersprungen, fehlt: " << file.string());
            continue;
        }
        SDL_Surface* png = SDL_LoadPNG(file.string().c_str());
        REQUIRE_MESSAGE(png, SDL_GetError());
        REQUIRE(png->format == SDL_PIXELFORMAT_INDEX8);
        App a(game());
        a.airplaneCamera.heading = s.turnDeg * 3.14159265358979323846 / 180;
        a.push(makeAirplaneViewer(a, s.plane));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        Canvas c;
        a.draw(c);
        for (const Obj& o : s.objs) {
            double sum[2][3] = {};
            for (int y = o.y0; y < o.y1; ++y)
                for (int x = o.x0; x < o.x1; ++x) {
                    const int v[2] = {static_cast<const Uint8*>(png->pixels)[y * png->pitch + x], c.fb.px[c.fb.index(x, y)]};
                    for (int k = 0; k < 2; ++k)
                        if (std::find(o.colors.begin(), o.colors.end(), v[k]) != o.colors.end()) {
                            sum[k][0] += x;
                            sum[k][1] += y;
                            sum[k][2] += 1;
                        }
                }
            INFO(s.file << " " << o.name);
            REQUIRE(sum[0][2] > 20);
            REQUIRE(sum[1][2] > 20);
            CHECK(std::abs(sum[1][0] / sum[1][2] - sum[0][0] / sum[0][2]) <= 3);
            CHECK(std::abs(sum[1][1] / sum[1][2] - sum[0][1] / sum[0][2]) <= 3);
        }
        SDL_DestroySurface(png);
    }
}

// Boden am Horizont: Die ersten 3 Zeilen ab dem Horizont sind Farbe 119. Verglichen wird der linke
// Rand (x 0..37), wo im Original weder Landschaft noch Flugzeug steht.
TEST_CASE("VIEW AIRPLANES: Bodenband am Horizont gleicht ps_075 und ps_085") {
    struct Shot {
        const char* file;
        const char* plane;
        int horizon;
    };
    for (const Shot s : {Shot{"ps_075.png", "Fokker Eindecker", 78}, Shot{"ps_085.png", "Nieuport 11", 74}}) {
        App a(game());
        a.push(makeAirplaneViewer(a, s.plane));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        Canvas c;
        a.draw(c);
        const int h = s.horizon;
        const auto [wrong, compared] =
            compareShot(s.file, c, [h](int x, int y) { return x > 37 || y < h - 1 || y > h + 2; });
        INFO(s.file);
        if (wrong == -2) MESSAGE("Uebersprungen, fehlt: " << s.file);
        else {
            CHECK(compared == 38 * 4);
            CHECK(wrong == 0);
        }
        for (int y = h; y < h + 3; ++y) CHECK(c.fb.px[c.fb.index(0, y)] == 119);
        CHECK(c.fb.px[c.fb.index(0, h - 1)] == 63);
    }
}

// Abweichung auf Wunsch des Nutzers: Echtfarben fuer die Szene. Die Farbnummern bleiben genau die der
// 256-Farben-Ausgabe; Rahmen, Text und Mauszeiger behalten ihre Palettenfarben.
TEST_CASE("VIEW AIRPLANES: Echtfarben, GRAPHICS OPTIONS schaltet auf 256 Farben") {
    for (const bool high : {false, true}) {
        INFO("hoch " << high);
        App a(game());
        a.airplaneHighRes = high;
        a.push(makeAirplaneViewer(a, "Fokker Eindecker"));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, 300.5, 190.5));
        Canvas tc;
        a.draw(tc);
        const int k = high ? 4 : 1;
        REQUIRE(tc.fb.width == 320 * k);
        REQUIRE(tc.rgb.size() == tc.fb.px.size());
        toggleGraphics(a, 2);
        a.input(mouse(Input::MouseMove, 300.5, 190.5));
        Canvas plain;
        a.draw(plain);
        CHECK(plain.rgb.empty());
        CHECK(plain.fb.px == tc.fb.px);
        CHECK_FALSE(a.trueColor);

        auto rgbAt = [&](int x, int y) {
            const auto v = tc.rgb[tc.fb.index(x, y)];
            return Rgb{static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v)};
        };
        auto lum = [](Rgb c) { return 0.3 * c.r + 0.59 * c.g + 0.11 * c.b; };
        // Untere Leiste und Mauszeiger: Palettenfarben.
        int wrong = 0;
        for (int y = 140 * k; y < 200 * k; ++y)
            for (int x = 0; x < 320 * k; ++x) wrong += !(rgbAt(x, y) == tc.pal[tc.fb.px[tc.fb.index(x, y)]]);
        CHECK(wrong == 0);
        // Himmel am linken Rand (unter der Titelleiste bis zum Horizont 78): stufenlos, zum Horizont heller.
        std::set<std::tuple<int, int, int>> shades;
        for (int y = 12 * k; y < 78 * k; ++y) {
            const Rgb c = rgbAt(0, y), below = rgbAt(0, y + 1);
            shades.insert({c.r, c.g, c.b});
            if (y + 1 < 78 * k) CHECK(lum(below) >= lum(c));
        }
        CHECK(shades.size() >= 40u);
        // Schatten (Farbe 64) dunkelt den Boden nur ab, statt ihn schwarz zu faerben.
        int lighter = 0;
        for (int y = 100 * k; y < 140 * k; ++y)
            for (int x = 0; x < 320 * k; ++x)
                if (tc.fb.px[tc.fb.index(x, y)] == 64) lighter += lum(rgbAt(x, y)) > lum(tc.pal[64]) + 20;
        CHECK(lighter > 100 * k * k);
    }
}

// Verfeinerte Modelle (Wunsch des Nutzers): GRAPHICS OPTIONS schaltet auf die Modelle des Originals. Flugzeuge
// ohne verfeinertes Modell sehen in beiden Fassungen gleich aus.
TEST_CASE("VIEW AIRPLANES: verfeinerte Albatros D. III, GRAPHICS OPTIONS zeigt das Original") {
    auto shotOf = [](const char* plane, bool detailed) {
        App a(game());
        a.detailedModels = detailed;
        a.push(makeAirplaneViewer(a, plane));
        a.applyChanges();
        Canvas c;
        a.draw(c);
        return c.fb.px;
    };
    const auto fine = shotOf("Albatros D. III", true), plain = shotOf("Albatros D. III", false);
    int differ = 0;
    for (std::size_t i = 0; i < fine.size(); ++i) differ += fine[i] != plain[i];
    CHECK(differ > 200); // in 320x200 rund 400 Pixel (Umriss von Rumpf, Haube, Profilen)
    CHECK(shotOf("Sopwith Camel", true) == shotOf("Sopwith Camel", false));

    App a(game());
    a.push(makeAirplaneViewer(a, "Albatros D. III"));
    a.applyChanges();
    toggleGraphics(a, 4);
    CHECK_FALSE(a.detailedModels);
    Canvas c;
    a.draw(c);
    CHECK(c.fb.px == plain);
}

// Texturiertes Modell des Nutzers fuer den Fokker Eindecker (Wunsch des Nutzers): ersetzt in VIEW AIRPLANES das
// verfeinerte Modell; OFF bei Detailed Models zeigt das Original, die Asse behalten ihre Lackierung.
TEST_CASE("VIEW AIRPLANES: texturierter Fokker Eindecker") {
    const std::filesystem::path models = RB_MODEL_DIR;
    REQUIRE(std::filesystem::exists(models / "FOKE3.rbm"));
    auto canvasOf = [&](const char* plane, bool detailed, bool trueColor, bool high, const std::filesystem::path& dir) {
        App a(game());
        a.modelDir = dir;
        a.detailedScenery = false; // hier zaehlen nur die Flugzeuge
        a.detailedModels = detailed;
        a.trueColor = trueColor;
        a.airplaneHighRes = high;
        a.push(makeAirplaneViewer(a, plane));
        a.applyChanges();
        Canvas c;
        a.draw(c);
        return c;
    };
    auto differ = [](const Canvas& a, const Canvas& b) {
        int n = 0;
        for (std::size_t i = 0; i < a.fb.px.size(); ++i) n += a.fb.px[i] != b.fb.px[i];
        return n;
    };
    for (const bool high : {false, true}) {
        INFO("hoch " << high);
        const auto fresh = canvasOf("Fokker Eindecker", true, true, high, models);
        CHECK(differ(fresh, canvasOf("Fokker Eindecker", true, true, high, {})) > (high ? 20000 : 1200));
        CHECK(differ(fresh, canvasOf("Fokker Eindecker", true, false, high, models)) == 0); // Farbnummern wie bei 256 Farben
        CHECK(differ(canvasOf("Fokker Eindecker", false, true, high, models), canvasOf("Fokker Eindecker", false, true, high, {})) == 0);
    }
    // Andere Flugzeuge und ein Ordner ohne Modelle: unveraendert.
    CHECK(differ(canvasOf("Albatros D. III", true, true, false, models), canvasOf("Albatros D. III", true, true, false, {})) == 0);
    CHECK(differ(canvasOf("Fokker Eindecker", true, true, false, models / "leer"), canvasOf("Fokker Eindecker", true, true, false, {})) == 0);
    // Udets Eindecker mit Streifen: eigene Lackierung, daher ohne Textur.
    const auto aces = parseAces(game().load("ACE.DAT"), game().load("APLANE.DAT"));
    for (std::size_t i = 0; i < aces.size(); ++i) {
        INFO("Ass " << i);
        auto ace = [&](const std::filesystem::path& dir) {
            App a(game());
            a.modelDir = dir;
            a.detailedScenery = false; // hier zaehlt nur das Flugzeug
            a.push(makeAceViewer(a, i));
            a.applyChanges();
            return shot(a);
        };
        CHECK(ace(models) == ace({}));
    }
}

// Cockpitsicht (Wunsch des Nutzers): Knopf COCKPIT oder Taste C, nur beim texturierten Modell mit Augpunkt.
TEST_CASE("Cockpitsicht des Fokker Eindecker: oeffnen, umsehen, zurueck") {
    App a(game());
    a.modelDir = RB_MODEL_DIR;
    a.push(makeAirplaneViewer(a, "Fokker Eindecker"));
    a.applyChanges();
    const auto outside = shot(a);
    REQUIRE(a.depth() == 1);
    click(a, 284, 167); // COCKPIT unter ROTATE
    REQUIRE(a.depth() == 2);
    CHECK_FALSE(a.animating());
    Canvas c;
    a.draw(c);
    REQUIRE(c.fb.width == 320);
    REQUIRE(c.rgb.size() == c.fb.px.size());
    const auto front = shot(a);
    CHECK(front != outside);
    // Farbnummern in Echtfarben wie bei 256 Farben; hohe Aufloesung 1280x800.
    a.trueColor = false;
    Canvas p;
    a.draw(p);
    CHECK(p.fb.px == front);
    CHECK(p.rgb.empty());
    a.trueColor = true;
    a.airplaneHighRes = true;
    a.draw(c);
    CHECK(c.fb.width == 1280);
    CHECK(c.rgb.size() == 1280u * 800u);
    a.airplaneHighRes = false;

    // Umsehen: Tasten, ziehen mit der Maus, Rad; Pos1 stellt den Ausgangsblick wieder her.
    a.input(key(Key::Left));
    const auto left = shot(a);
    CHECK(left != front);
    a.input(key(Key::Right));
    CHECK(shot(a) == front);
    Input drag = mouse(Input::MouseMove, 100, 100);
    drag.dx = 30;
    drag.dy = 10;
    a.input(drag); // ohne Taste nur der Mauszeiger
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == front);
    a.input(mouse(Input::MouseDown, 100, 100));
    a.input(drag);
    a.input(mouse(Input::MouseUp, 100, 100));
    REQUIRE(a.cockpitLook);
    CHECK(a.cockpitLook->yaw > 0.1);
    Input wheel;
    wheel.type = Input::Wheel;
    wheel.wheel = 1;
    a.input(wheel);
    CHECK(a.cockpitLook->focal > 160);
    // Grenzen: kein Ueberschlag, Zoom begrenzt, in jeder Endlage ein Bild.
    for (const Key k : {Key::Up, Key::Right, Key::Down, Key::PageUp, Key::Left, Key::PageDown}) {
        for (int i = 0; i < 100; ++i) a.input(key(k));
        CHECK(shot(a).size() == 320u * 200u);
        CHECK(std::abs(a.cockpitLook->yaw) < 2.9);
        CHECK(a.cockpitLook->pitch > -1.32);
        CHECK(a.cockpitLook->pitch < 1.05);
        CHECK(a.cockpitLook->focal >= 120);
        CHECK(a.cockpitLook->focal <= 960);
    }
    a.input(key(Key::Home));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == front);

    // Esc, C und Rechtsklick fuehren zur unveraenderten Aussenansicht zurueck.
    for (int way = 0; way < 3; ++way) {
        INFO("Weg " << way);
        if (way == 0) a.input(key(Key::Escape));
        if (way == 1) a.input(key(Key::Char, 'C'));
        if (way == 2) {
            a.input(mouse(Input::MouseDown, 100, 100, 3));
            a.input(mouse(Input::MouseUp, 100, 100, 3));
        }
        REQUIRE(a.depth() == 1);
        a.input(mouse(Input::MouseLeave, 0, 0));
        CHECK(shot(a) == outside);
        a.input(key(Key::Char, 'C'));
        REQUIRE(a.depth() == 2);
        CHECK(shot(a) == front);
    }
    a.input(key(Key::Escape));

    // Ohne Cockpit weder Knopf noch Taste: andere Flugzeuge, Originalmodelle, fehlende Modelldatei.
    auto opens = [](App& b) {
        const auto d = b.depth();
        b.input(key(Key::Char, 'C'));
        return b.depth() != d;
    };
    a.detailedModels = false;
    CHECK_FALSE(opens(a));
    a.detailedModels = true;
    click(a, 160, 186); // NEXT
    CHECK_FALSE(opens(a));
    App none(game());
    none.push(makeAirplaneViewer(none, "Fokker Eindecker"));
    none.applyChanges();
    CHECK_FALSE(opens(none));
}

// Blickrichtung und Standort: Horizont, Seiten und Zifferblaetter liegen, wo sie hingehoeren.
TEST_CASE("Cockpitsicht: Kamera") {
    const Model original = loadModel(game(), "FOKE3").model;
    const RbmModel rbm = parseRbm(readFile(std::filesystem::path(RB_MODEL_DIR) / "FOKE3.rbm"));
    TexturedMesh t = fitToOriginal(rbm, original);
    REQUIRE(t.eye);
    CHECK(t.eye->x == doctest::Approx(0));
    CHECK(t.light.size() == t.pos.size());
    Landscape o, land;
    o.eyeX = 100, o.eyeY = 50, o.eyeZ = 130, o.yaw = 0.5, o.pivot = 600;
    GroundView outside;
    outside.landscape = &o;
    outside.heading = -0.8;
    outside.restOnTail = false; // waagrecht: Blickwinkel im Flugzeug = Winkel gegen den Horizont
    const auto ahead = cockpitView(t, original, {0, 0, 160}, outside, land);
    CHECK(horizonRow(ahead) == doctest::Approx(100));
    CHECK(ahead.heading == doctest::Approx(0));
    CHECK(land.yaw == doctest::Approx(0.5 - 0.8)); // Richtung der Nase
    CHECK(land.eyeZ > 100); // Augenhoehe rund 2 m, 64 Einheiten je Meter
    CHECK(land.eyeZ < 160);
    CHECK(std::hypot(land.eyeX - (100 + 600 * std::cos(0.5)), land.eyeY - (50 + 600 * std::sin(0.5))) ==
          doctest::Approx(std::abs(t.eye->y)));
    const auto down = cockpitView(t, original, {0.4, -0.3, 160}, outside, land);
    CHECK(down.pitch == doctest::Approx(0.3));
    CHECK(down.heading == doctest::Approx(-0.4));
    CHECK(land.yaw == doctest::Approx(0.5 - 0.8 + 0.4)); // nach links = gegen den Uhrzeigersinn
    outside.restOnTail = true; // auf dem Sporn: Nase hoch, der Horizont wandert nach unten
    CHECK(horizonRow(cockpitView(t, original, {0, 0, 160}, outside, land)) > 105);
    // Kompass: Beim Blick nach rechts geht der Kopf 20 cm mit und kommt hoeher.
    const auto lean = cockpitView(t, original, {-1.6, 0, 160}, outside, land);
    CHECK((lean.eye->x - t.eye->x) / t.unitsPerMeter == doctest::Approx(0.2));
    CHECK((lean.eye->z - t.eye->z) / t.unitsPerMeter == doctest::Approx(0.1));

    // Auf mehrere Threads verteilt entsteht dasselbe Bild.
    const Palette pal = parsePalette(game().load("FIGHTER.PAL"));
    const ColorMatch match(pal);
    const auto objects = parseModelCollection(game().load("PTPLANE.TBL"));
    const auto world = parseWorld(game().load("PTPLANE.WLD"));
    o.objects = &objects;
    o.world = &world;
    for (const double yaw : {0.0, -1.2, 2.0}) {
        INFO("Blick " << yaw);
        GroundView v = cockpitView(t, original, {yaw, -0.5, 200}, outside, land);
        v.textured = &t;
        v.index = &match;
        Framebuffer a(640, 400), b(640, 400);
        RgbImage ra, rb;
        ra.resize(640, 400);
        rb.resize(640, 400);
        TrueColor ta, tb;
        ta.pal = tb.pal = &pal;
        ta.out = &ra;
        tb.out = &rb;
        v.color = &ta;
        renderGroundScene(a, original, v);
        v.color = &tb;
        renderGroundSceneParallel(b, original, v);
        CHECK(a.px == b.px);
        CHECK(ra.px == rb.px);
        CHECK(std::count(a.px.begin(), a.px.end(), 0) < 640 * 300); // nicht leer
    }
    t.eye.reset();
    CHECK_THROWS_AS(cockpitView(t, original, {}, outside, land), FormatError);
}

// Entscheidung des Nutzers: an die Laenge des Spielmodells angepasst und nicht verzerrt.
TEST_CASE("Texturierter Eindecker: Laenge und Lage wie im Original, Drehpunkte auf der Achse") {
    const Model original = loadModel(game(), "FOKE3").model;
    const RbmModel rbm = parseRbm(readFile(std::filesystem::path(RB_MODEL_DIR) / "FOKE3.rbm"));
    const TexturedMesh t = fitToOriginal(rbm, original);
    auto range = [&](double Vec3::*c) {
        const auto [a, b] = std::minmax_element(t.pos.begin(), t.pos.end(), [&](auto& p, auto& q) { return p.*c < q.*c; });
        return std::pair{(*a).*c, (*b).*c};
    };
    CHECK(range(&Vec3::y).first == doctest::Approx(-388));  // Hinterkante des Seitenruders
    CHECK(range(&Vec3::y).second == doctest::Approx(73));   // Propeller
    CHECK(range(&Vec3::z).first == doctest::Approx(-84));   // Raeder
    CHECK(range(&Vec3::x).second - range(&Vec3::x).first == doctest::Approx(9.849 * t.unitsPerMeter).epsilon(0.001));
    CHECK(range(&Vec3::x).second == doctest::Approx(-range(&Vec3::x).first).epsilon(0.001));
    int found = 0;
    for (const auto& p : rbm.parts)
        if (p.name == "Propeller" || p.name == "Motor" || p.name == "Seitenleitwerk" || p.name == "Hoehenleitwerk") {
            ++found;
            CHECK(std::abs(p.pivot[0]) < 1e-4f);
        }
    CHECK(found == 4);
    // Alle Flaechen zeigen nach aussen: Die Normalen der Ecken passen zum Umlaufsinn.
    std::size_t inward = 0;
    for (std::size_t i = 0; i < t.index.size(); i += 3) {
        const Vec3 a = t.pos[t.index[i]], n = cross(t.pos[t.index[i + 1]] - a, t.pos[t.index[i + 2]] - a);
        inward += dot(n, t.nrm[t.index[i]] + t.nrm[t.index[i + 1]] + t.nrm[t.index[i + 2]]) < 0;
    }
    CHECK(inward * 100 < t.index.size() / 3); // hoechstens 1 % (schmale Dreiecke an Rundungen)
}

// Abweichung auf Wunsch des Nutzers: dunklerer Himmel ueber die Palette. Die Farbnummern bleiben die
// des Originals, GRAPHICS OPTIONS schaltet auf dessen Himmelsfarben um und bleibt fuer die Sitzung eingestellt.
TEST_CASE("VIEW AIRPLANES: dunklerer Himmel, GRAPHICS OPTIONS zeigt den des Originals") {
    const Palette original = parsePalette(game().load("FIGHTER.PAL"));
    App a(game());
    a.push(makeAirplaneViewer(a, "Fokker Eindecker"));
    a.applyChanges();
    Canvas dark;
    a.draw(dark);
    auto lum = [](Rgb c) { return 0.3 * c.r + 0.59 * c.g + 0.11 * c.b; };
    for (std::size_t i = 0; i < 256; ++i) {
        INFO(i);
        if (i >= 48 && i <= 63) {
            CHECK(lum(dark.pal[i]) < lum(original[i]));
            CHECK(dark.pal[i].b > dark.pal[i].r); // blau
            if (i > 48) CHECK(lum(dark.pal[i]) > lum(dark.pal[i - 1])); // zum Horizont heller
        } else
            CHECK(dark.pal[i] == original[i]);
    }
    toggleGraphics(a, 3);
    Canvas orig;
    a.draw(orig);
    CHECK(orig.pal == original);
    CHECK(orig.fb.px == dark.fb.px); // gleiche Farbnummern
    CHECK(a.originalSky);
}

// Rahmen von VIEW AIRPLANES gegen ps_004 (Spad 7), ps_005 (Nieuport 11) und die Fokker Eindecker. Die Szene ist nur
// angenaehert; verglichen werden die Titelleiste mit dem Himmel darunter und die untere Leiste
// ohne das auf Wunsch des Nutzers geaenderte Textfeld mit ROTATE (x ab 60, Zeilen 141..175) und
// ohne die Beschriftung BACK.
TEST_CASE("VIEW AIRPLANES: Rahmen gleicht den Screenshots pixelgenau") {
    struct Ref {
        const char* file;
        const char* plane;
        int mx, my, skyRows;
    };
    // ps_014: NEXT gedrueckt gehalten; das Original zeigt dann dieselbe Darstellung wie hier ein
    // Knopf unter dem Mauszeiger. ps_008: Mauszeiger auf dem rechten Pfeil.
    for (const Ref r : {Ref{"ps_004.png", "Spad 7", 309, 130, 56}, Ref{"ps_005.png", "Nieuport 11", 5, 149, 50},
                        Ref{"ps_008.png", "Fokker Eindecker", 43, 159, 50},
                        Ref{"ps_014.png", "Fokker Eindecker", 179, 187, 50}}) {
        const auto file = std::filesystem::path(RB_REFERENCE_DIR) / r.file;
        if (!std::filesystem::exists(file)) {
            MESSAGE("Uebersprungen, fehlt: " << file.string());
            continue;
        }
        SDL_Surface* png = SDL_LoadPNG(file.string().c_str());
        REQUIRE_MESSAGE(png, SDL_GetError());
        App a(game());
        a.push(makeAirplaneViewer(a, r.plane));
        a.applyChanges();
        a.input(mouse(Input::MouseMove, r.mx + 0.5, r.my + 0.5));
        Canvas c;
        a.draw(c);
        int wrong = -1, compared = 0;
        if (png->format == SDL_PIXELFORMAT_INDEX8 && png->w == 320 && png->h == 200) {
            wrong = 0;
            for (int y = 0; y < 200; ++y) {
                if (y >= r.skyRows && y < 140) continue;
                for (int x = 0; x < 320; ++x) {
                    if ((y >= 141 && y <= 175 && x >= 60) || backLabel(x, y)) continue;
                    ++compared;
                    wrong += static_cast<const Uint8*>(png->pixels)[y * png->pitch + x] != c.fb.px[c.fb.index(x, y)];
                }
            }
        }
        SDL_DestroySurface(png);
        INFO(r.file);
        CHECK(compared > 23500);
        CHECK(wrong == 0);
    }
}

// GRAPHICS OPTIONS (Wunsch des Nutzers): Taste G oeffnet das Menue auf jedem Bildschirm. Je Zeile eine
// Knopfgruppe ON | OFF wie die "Radio Button Group" von Salesforce, gewaehltes ON gruen; der Namensknopf
// schaltet um, die oberste Zeile schaltet alle. CONTINUE, Esc, Rechtsklick und G schliessen es.
TEST_CASE("GRAPHICS OPTIONS: Taste G ueberall, Knopfgruppen ON | OFF, Hauptschalter, schliessen") {
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    a.input(mouse(Input::MouseMove, 100.5, 60.5));
    const Bytes menu = shot(a);
    auto settings = [&] {
        return std::tuple{a.airplaneHighRes, a.trueColor, !a.originalSky, a.detailedModels, a.detailedScenery};
    };
    // Flaeche des Knopfs ON links neben der Schrift: gruen (Palette des Menues), wenn ON gewaehlt ist.
    auto radioOn = [&](int option) {
        Canvas c;
        a.draw(c);
        const Rgb q = c.pal[c.fb.px[c.fb.index(123, kGraphicsRow[option] - 4)]];
        return q.g > q.r + 40 && q.g > q.b + 40;
    };
    auto offChosen = [&](int option) { // OFF gewaehlt: eingedrueckt, dunkles Kupfer
        Canvas c;
        a.draw(c);
        return c.fb.px[c.fb.index(145, kGraphicsRow[option] - 4)] == 237;
    };

    a.input(key(Key::Char, 'G'));
    const Bytes opened = shot(a);
    CHECK(opened != menu);
    // Vorgabe: alles verbessert ausser der Aufloesung, daher ist der Hauptschalter aus.
    CHECK(settings() == std::tuple{false, true, true, true, true});
    CHECK_FALSE(radioOn(0));
    CHECK_FALSE(offChosen(0)); // gemischt: in der obersten Zeile ist keiner gewaehlt
    CHECK_FALSE(radioOn(1));
    CHECK(offChosen(1));
    for (int i = 2; i < 6; ++i) {
        CHECK(radioOn(i));
        CHECK_FALSE(offChosen(i));
    }
    // Hauptschalter: nicht alle an -> alle an, dann alle aus.
    click(a, 76.5, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{true, true, true, true, true});
    for (int i = 0; i < 6; ++i) CHECK(radioOn(i));
    click(a, 76.5, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{false, false, false, false, false});
    for (int i = 0; i < 6; ++i) CHECK_FALSE(radioOn(i));
    // Einzelne Schalter; sind alle fuenf an, ist es auch der Hauptschalter.
    for (int i = 1; i < 6; ++i) {
        CHECK_FALSE(radioOn(0));
        click(a, 76.5, kGraphicsRow[i] + 0.5);
        CHECK(radioOn(i));
    }
    CHECK(radioOn(0));
    CHECK(settings() == std::tuple{true, true, true, true, true});
    // ON und OFF setzen, statt umzuschalten; die oberste Zeile setzt alle.
    click(a, kOffX, kGraphicsRow[3] + 0.5);
    CHECK(settings() == std::tuple{true, true, false, true, true});
    click(a, kOffX, kGraphicsRow[3] + 0.5);
    CHECK(settings() == std::tuple{true, true, false, true, true});
    CHECK(offChosen(3));
    click(a, kOnX, kGraphicsRow[3] + 0.5);
    CHECK(settings() == std::tuple{true, true, true, true, true});
    click(a, kOffX, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{false, false, false, false, false});
    CHECK(offChosen(0));
    click(a, kOnX, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{true, true, true, true, true});
    // Ausgeloest wird erst beim Loslassen auf demselben Knopf, auch zwischen ON und OFF.
    a.input(mouse(Input::MouseDown, kOnX, kGraphicsRow[1] + 0.5));
    a.input(mouse(Input::MouseUp, kOffX, kGraphicsRow[1] + 0.5));
    CHECK(settings() == std::tuple{true, true, true, true, true});
    a.input(mouse(Input::MouseDown, 76.5, kGraphicsRow[1] + 0.5));
    a.input(mouse(Input::MouseUp, 76.5, kGraphicsRow[2] + 0.5));
    CHECK(settings() == std::tuple{true, true, true, true, true});
    // Tastatur: Pfeile waehlen reihum (der Mauszeiger springt mit), Enter schaltet.
    a.input(mouse(Input::MouseLeave, 0, 0));
    a.input(key(Key::Down));
    a.input(key(Key::Down));
    a.input(key(Key::Enter));
    CHECK_FALSE(a.airplaneHighRes);
    a.input(key(Key::Left)); // links ON, rechts OFF
    CHECK(a.airplaneHighRes);
    a.input(key(Key::Right));
    a.input(key(Key::Right));
    CHECK_FALSE(a.airplaneHighRes);
    a.input(key(Key::Up));
    a.input(key(Key::Up)); // vom ersten auf CONTINUE
    a.input(key(Key::Enter));
    CHECK(shot(a) != opened);
    a.input(mouse(Input::MouseMove, 100.5, 60.5));
    CHECK(shot(a) == menu); // wieder das Hauptmenue
    // Esc, Rechtsklick und G schliessen; die Einstellungen bleiben.
    a.input(key(Key::Char, 'G'));
    a.input(key(Key::Escape));
    a.input(key(Key::Char, 'G'));
    a.input(mouse(Input::MouseDown, 200.5, 100.5, 3));
    a.input(mouse(Input::MouseUp, 200.5, 100.5, 3));
    a.input(key(Key::Char, 'G'));
    a.input(key(Key::Char, 'G'));
    a.input(mouse(Input::MouseMove, 100.5, 60.5));
    CHECK(shot(a) == menu);
    CHECK(settings() == std::tuple{false, true, true, true, true});

    // Aus VIEW AIRPLANES: Nach CONTINUE zeigt der Betrachter die neue Einstellung, der Mauszeiger
    // steht dort, wo die Maus ist.
    a.push(makeAirplaneViewer(a, "Albatros D. III"));
    a.applyChanges();
    a.input(mouse(Input::MouseMove, 300.5, 190.5));
    const Bytes fine = shot(a);
    a.input(key(Key::Char, 'G'));
    click(a, 76.5, kGraphicsRow[4] + 0.5);
    click(a, 160.5, 178.5); // CONTINUE
    CHECK_FALSE(a.detailedModels);
    const Bytes withCursor = shot(a);
    CHECK(withCursor.size() == fine.size());
    CHECK(withCursor != fine);
    a.input(mouse(Input::MouseLeave, 0, 0));
    const Bytes noCursor = shot(a);
    int cursor = 0;
    for (int y = 178; y < 186; ++y)
        for (int x = 160; x < 168; ++x) cursor += withCursor[static_cast<std::size_t>(y * 320 + x)] != noCursor[static_cast<std::size_t>(y * 320 + x)];
    CHECK(cursor > 5);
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

// GRAPHICS OPTIONS bleibt ueber einen Neustart erhalten (Wunsch des Nutzers): jede Aenderung schreibt
// grafik.ini, beim Start wird sie gelesen. Fehlende oder kaputte Eintraege geben die Vorgaben.
TEST_CASE("GRAPHICS OPTIONS: Einstellungen werden gespeichert und wieder gelesen") {
    const auto dir = std::filesystem::temp_directory_path() / "rb_grafik_test";
    std::filesystem::create_directories(dir);
    const auto file = dir / "grafik.ini";
    std::filesystem::remove(file);
    const GraphicsSettings def = loadGraphics(file); // fehlt: Vorgaben
    CHECK_FALSE(def.highRes);
    CHECK_FALSE(def.originalSky);
    CHECK(def.trueColor);
    CHECK(def.detailedModels);
    CHECK(def.detailedScenery);
    {
        App a(game());
        a.graphicsFile = file;
        a.push(makeMainMenu(a));
        a.applyChanges();
        toggleGraphics(a, 1); // hohe Aufloesung an
        toggleGraphics(a, 4); // verfeinerte Modelle aus
        toggleGraphics(a, 5); // verfeinerte Landschaft aus
        CHECK(a.airplaneHighRes);
        CHECK_FALSE(a.detailedModels);
    }
    REQUIRE(std::filesystem::exists(file));
    CHECK_FALSE(std::filesystem::exists(dir / "grafik.ini.neu"));
    const GraphicsSettings s = loadGraphics(file);
    CHECK(s.highRes);
    CHECK_FALSE(s.detailedModels);
    CHECK_FALSE(s.detailedScenery);
    CHECK(s.trueColor);
    CHECK_FALSE(s.originalSky);
    App b(game());
    b.setGraphics(s);
    CHECK(b.airplaneHighRes);
    CHECK_FALSE(b.detailedModels);
    CHECK_FALSE(b.detailedScenery);
    {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f << "\xEF\xBB\xBF# Kommentar\nhohe_aufloesung = 1\nECHTFARBEN=ja\nVERFEINERTE_MODELLE\nORIGINAL_HIMMEL=1\n";
    }
    const GraphicsSettings k = loadGraphics(file);
    CHECK(k.highRes);
    CHECK(k.trueColor); // "ja" gilt nicht: Vorgabe
    CHECK(k.detailedModels);
    CHECK(k.originalSky);
    std::filesystem::remove_all(dir);
}

// Holzhangar des Nutzers (Blender) fuer Objekt 5 der Landschaft: Umriss, Tor und Seite wie im Original.
TEST_CASE("Landschaft: Holzhangar hat die Masse des Originals (Objekt 5 in PTPLANE)") {
    const auto objects = parseModelCollection(game().load("PTPLANE.TBL"));
    int ox = 0, oy = 0, oz = 0; // Ausdehnung der gezeichneten Flaechen, symmetrisch um den Ursprung
    for (const Part& part : objects.at(5).details.back().parts)
        for (const Face& f : part.faces)
            for (auto i : f.indices) {
                ox = std::max(ox, std::abs(int(part.points[i].x)));
                oy = std::max(oy, std::abs(int(part.points[i].y)));
                oz = std::max(oz, int(part.points[i].z));
            }
    CHECK(ox == 1458);
    CHECK(oy == 582);
    CHECK(oz == 418);
    for (const char* name : {"PTPLANE-5-0.rbm", "PTPLANE-5-1.rbm"}) {
        INFO(name);
        const RbmModel rbm = parseRbm(readFile(std::filesystem::path(RB_MODEL_DIR) / name));
        const TexturedMesh t = sceneryMesh(rbm);
        REQUIRE(t.pos.size() == t.light.size());
        CHECK(t.index.size() / 3 <= 3000); // Grenze fuer die Bildzeit
        auto box = [&](std::string_view part) {
            Vec3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
            for (const auto& g : rbm.groups)
                for (std::size_t i = g.first; rbm.parts[g.part].name.starts_with(part) && i < g.first + g.count; ++i) {
                    const Vec3 p = t.pos[t.index[i]];
                    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                }
            return std::pair{lo, hi};
        };
        const auto [w0, w1] = box("Waende");
        CHECK(w1.x == doctest::Approx(ox).epsilon(0.001));
        CHECK(-w0.x == doctest::Approx(ox).epsilon(0.001));
        CHECK(w1.y == doctest::Approx(oy).epsilon(0.001));
        CHECK(-w0.y == doctest::Approx(oy).epsilon(0.001));
        CHECK(w0.z == doctest::Approx(0));
        CHECK(std::abs(box("Dach").second.z - oz) < 3); // Ortbretter stehen 2 Einheiten ueber
        // Tor im Original bei x -1344..660 auf der Seite +y; offen stehen die Blaetter daneben vor der Wand.
        const auto [d0, d1] = box("Tor_");
        CHECK(d0.y > oy);
        CHECK(d0.x == doctest::Approx(660).epsilon(0.001));
        CHECK(d1.x < ox);
    }
}

TEST_CASE("VIEW AIRPLANES: Holzhangar, GRAPHICS OPTIONS zeigt die Landschaft des Originals") {
    auto canvasOf = [](const char* plane, bool scenery, bool trueColor, bool models) {
        App a(game());
        if (models) a.modelDir = RB_MODEL_DIR;
        a.detailedScenery = scenery;
        a.trueColor = trueColor;
        a.airplaneCamera.heading = 315 * 3.14159265358979323846 / 180; // Hangar rechts neben dem Flugzeug
        a.push(makeAirplaneViewer(a, plane));
        a.applyChanges();
        Canvas c;
        a.draw(c);
        return c;
    };
    for (const char* plane : {"Albatros D. III", "Spad 7"}) { // beide Seiten, Flugzeuge ohne RBM
        INFO(plane);
        const Canvas on = canvasOf(plane, true, true, true), off = canvasOf(plane, false, true, true);
        CHECK(off.fb.px == canvasOf(plane, true, true, false).fb.px); // ohne Dateien: Original
        CHECK(off.rgb == canvasOf(plane, true, true, false).rgb);
        CHECK(on.fb.px == canvasOf(plane, true, false, true).fb.px); // 256 Farben: dieselben Farbnummern
        int inside = 0, outside = 0;
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                const bool hangar = x >= 196 && x < 285 && y > 60 && y < 86;
                (hangar ? inside : outside) += on.fb.px[on.fb.index(x, y)] != off.fb.px[off.fb.index(x, y)];
            }
        CHECK(inside > 300);
        CHECK(outside == 0);
    }
    App a(game());
    a.modelDir = RB_MODEL_DIR;
    a.airplaneCamera.heading = 315 * 3.14159265358979323846 / 180;
    a.push(makeAirplaneViewer(a, "Albatros D. III"));
    a.applyChanges();
    toggleGraphics(a, 5);
    CHECK_FALSE(a.detailedScenery);
    Canvas c;
    a.draw(c);
    CHECK(c.fb.px == canvasOf("Albatros D. III", false, true, true).fb.px);
}

// Motor, Zeiger und Knueppel (Wunsch des Nutzers): Lage der beweglichen Teile am echten Modell.
TEST_CASE("Texturierter Eindecker: Propeller, Zeiger, Kompassrose und alle Ruder bewegen sich") {
    const RbmModel rbm = parseRbm(readFile(std::filesystem::path(RB_MODEL_DIR) / "FOKE3.rbm"));
    TexturedMesh t = fitToOriginal(rbm, loadModel(game(), "FOKE3").model);
    const auto rest = t.pos;
    const auto restWires = t.wires;
    REQUIRE(t.hasRotor());
    auto part = [&](std::string_view name) {
        std::vector<std::uint32_t> c;
        for (const auto& g : rbm.groups)
            if (rbm.parts[g.part].name == name) c.insert(c.end(), rbm.index.begin() + g.first, rbm.index.begin() + g.first + g.count);
        REQUIRE(!c.empty());
        return c;
    };
    auto farthest = [&](std::string_view name) {
        double d = 0;
        for (auto i : part(name)) d = std::max(d, std::sqrt(dot(t.pos[i] - rest[i], t.pos[i] - rest[i])));
        return d;
    };
    MotionState s;
    t.setMotion(s);
    CHECK(std::equal(rest.begin(), rest.end(), t.pos.begin(), [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }));

    // Viertel Drehung im Uhrzeigersinn vom Piloten aus: was oben war, ist jetzt rechts. Nur der Rotor dreht.
    s.rotor = 3.14159265358979323846 / 2;
    t.setMotion(s);
    const double k = t.unitsPerMeter;
    const auto prop = part("Propeller");
    const auto top = *std::max_element(prop.begin(), prop.end(), [&](auto a, auto b) { return rest[a].z < rest[b].z; });
    const double axis = rest[top].z - t.pos[top].x; // Hoehe der Drehachse
    CHECK(t.pos[top].x > 0.5 * k);
    CHECK(t.pos[top].y == doctest::Approx(rest[top].y));
    CHECK(t.pos[top].z == doctest::Approx(axis - rest[top].x));
    CHECK(farthest("Motor") > 0.3 * k);
    for (const char* n : {"Rumpf", "Motorhaube", "Zeiger_Hoehe", "Zeiger_Manometer", "Kompassrose", "Hoehenleitwerk"}) CHECK(farthest(n) == 0);
    // Die Kreisflaeche reicht bis an die Blattspitze und ist aussen durchscheinend.
    double reach = 0, thin = 1;
    for (const auto& f : t.swept) {
        CHECK(f.alpha > 0);
        CHECK(f.alpha <= 1);
        thin = std::min(thin, f.alpha);
        for (const auto& p : f.p) reach = std::max(reach, p.x);
    }
    CHECK(reach > 1.0 * k);
    CHECK(reach < 1.4 * k);
    CHECK(thin < 0.2);

    // Zeiger drehen auf dem Blatt; der Rest bleibt stehen.
    s = {};
    s.pressure = 0.5;
    t.setMotion(s);
    CHECK(farthest("Zeiger_Manometer") > 0.01 * k);
    CHECK(farthest("Zeiger_Hoehe") == 0);
    CHECK(farthest("Propeller") == 0);

    // Knueppel: Fluegel, Hoehenruder und Seile gehen mit; die Gegenrichtung geht andersherum.
    auto wiresMoved = [&] {
        int n = 0;
        for (std::size_t i = 0; i < t.wires.size(); ++i)
            n += dot(t.wires[i].a - restWires[i].a, t.wires[i].a - restWires[i].a) + dot(t.wires[i].b - restWires[i].b, t.wires[i].b - restWires[i].b) > 1e-6;
        return n;
    };
    for (const double d : {1.0, -1.0}) {
        s = {};
        s.warp = d;
        t.setMotion(s);
        CHECK(farthest("Fluegel_links") > 0.05 * k);
        CHECK(farthest("Knueppel") > 0.05 * k);
        CHECK(farthest("Hoehenleitwerk") == 0);
        CHECK(wiresMoved() >= 4);
        s = {};
        s.elevator = d;
        t.setMotion(s);
        CHECK(farthest("Fluegel_links") == 0);
        CHECK(farthest("Knueppel") > 0.05 * k);
        // Gezogen geht die Hinterkante des Hoehenruders nach oben.
        const auto tail = part("Hoehenleitwerk");
        const auto back = *std::min_element(tail.begin(), tail.end(), [&](auto a, auto b) { return rest[a].y < rest[b].y; });
        CHECK((t.pos[back].z - rest[back].z) * d > 0.05 * k);
        s = {};
        s.rudder = d;
        t.setMotion(s);
        CHECK(farthest("Fluegel_links") == 0);
        CHECK(farthest("Knueppel") == 0);
        CHECK(farthest("Hoehenleitwerk") == 0);
        CHECK(wiresMoved() >= 2);
        // Rechts: Hinterkante des Seitenruders nach rechts, rechter Fuss nach vorn.
        const auto fin = part("Seitenleitwerk");
        const auto edge = *std::min_element(fin.begin(), fin.end(), [&](auto a, auto b) { return rest[a].y < rest[b].y; });
        CHECK((t.pos[edge].x - rest[edge].x) * d > 0.1 * k);
        const auto bar = part("Fusshebel");
        const auto foot = *std::max_element(bar.begin(), bar.end(), [&](auto a, auto b) { return rest[a].x < rest[b].x; });
        CHECK((t.pos[foot].y - rest[foot].y) * d > 0.03 * k);
    }

    // Kompassrose: Viertel Drehung im Uhrzeigersinn von oben, was vorn war, ist rechts. Im verwundenen
    // Fluegel bleibt sie eine ebene Scheibe an ihrem Platz.
    const auto rose = part("Kompassrose");
    auto middle = [&](const std::vector<Vec3>& p) {
        Vec3 m{};
        for (auto i : rose) m = m + p[i] * (1.0 / static_cast<double>(rose.size()));
        return m;
    };
    const auto ahead = *std::max_element(rose.begin(), rose.end(), [&](auto a, auto b) { return rest[a].y < rest[b].y; });
    const double radius = rest[ahead].y - middle(rest).y;
    CHECK(radius == doctest::Approx(0.08 * k).epsilon(0.03));
    s = {};
    s.compass = 3.14159265358979323846 / 2;
    t.setMotion(s);
    CHECK(t.pos[ahead].x - middle(rest).x == doctest::Approx(radius).epsilon(0.02));
    CHECK(farthest("Kompass") == 0);
    CHECK(farthest("Zeiger_Hoehe") == 0);
    for (const double d : {1.0, -1.0}) {
        s = {};
        s.warp = d;
        t.setMotion(s);
        const auto level = t.pos;
        s.compass = 2.1;
        t.setMotion(s);
        const Vec3 m0 = middle(level), m1 = middle(t.pos);
        CHECK(std::sqrt(dot(m1 - m0, m1 - m0)) < 0.0005 * k);
        // Abstand von der Ebene der ungedrehten Rose: hoechstens ihre Dicke von 2 mm, wie ungedreht
        Vec3 n{};
        for (std::size_t i = 0; i + 2 < rose.size(); ++i) {
            Vec3 c = cross(level[rose[i]] - m0, level[rose[i + 1]] - m0);
            n = n + (c.z < 0 ? c * -1.0 : c);
        }
        n = normalized(n);
        double off = 0;
        for (auto i : rose) off = std::max(off, std::abs(dot(t.pos[i] - m0, n)));
        CHECK(off < 0.0022 * k);
    }
}

TEST_CASE("Joystick: Kennlinie, Zuordnung der Geraete, Einstellungen") {
    const JoystickSettings s;
    // Mitte: Der Stick des Nutzers meldet in Ruhe 961 von 32767.
    CHECK(stickCurve(961 / 32767.0, s) == 0);
    CHECK(stickCurve(-0.05, s) == 0);
    CHECK(stickCurve(0.051, s) < 0.002); // kein Sprung am Rand der Totzone
    CHECK(stickCurve(1, s) == 1);
    CHECK(stickCurve(-1, s) == -1);
    CHECK(stickCurve(0.25, s) == doctest::Approx(0.133).epsilon(0.02)); // leicht bewegt: leichter Ausschlag
    double before = -1.1;
    for (int i = -100; i <= 100; ++i) { // stetig, ungerade, nie fallend
        const double v = stickCurve(i / 100.0, s);
        CHECK(v >= before);
        CHECK(v == -stickCurve(-i / 100.0, s));
        if (i > -100) CHECK(v - before < 0.025);
        before = v;
    }
    CHECK(stickCurve(0.5, {0, 0, false, false, false}) == doctest::Approx(0.5 / 0.99)); // gerade

    const JoystickDevice ursa{0x4098, 0xBC2A, {0.5, -1, 0.3, 1, 1, 1}}; // Ministick zaehlt nicht, Schieber: Standgas
    const JoystickDevice pedals{0x044F, 0xB679, {1, 1, -1}};           // Zehenbremsen zaehlen nicht
    const JoystickDevice other{1, 2, {-1, 1, 1, 1}};
    CHECK(readSticks({}, s) == StickState{});
    StickState r = readSticks(std::array{ursa}, s);
    CHECK(r == StickState{stickCurve(0.5, s), -1, stickCurve(0.3, s), 0.0});
    r = readSticks(std::array{pedals, other, ursa}, s); // Pedale staerker als der Drehgriff
    CHECK(r == StickState{stickCurve(0.5, s), -1, -1, 0.0});
    CHECK(readSticks(std::array{other, pedals}, s) == StickState{-1, 1, -1});
    CHECK(readSticks(std::array{JoystickDevice{1, 2, {}}}, s) == StickState{});
    JoystickSettings inverted;
    inverted.invertRoll = inverted.invertPitch = inverted.invertYaw = true;
    CHECK(readSticks(std::array{ursa}, inverted) == StickState{-stickCurve(0.5, s), 1, -stickCurve(0.3, s), 0.0});

    const auto dir = std::filesystem::temp_directory_path() / "rb_joystick_test";
    std::filesystem::create_directories(dir);
    auto load = [&](const char* text) {
        std::ofstream(dir / "redbaron.ini", std::ios::binary) << text;
        return loadConfig(dir).joystick;
    };
    JoystickSettings c = load("totzone = 10\r\nkennlinie=0\r\nseite_umkehren = 1\r\n");
    CHECK(c.deadZone == doctest::Approx(0.1));
    CHECK(c.curve == 0);
    CHECK(c.invertYaw);
    CHECK_FALSE(c.invertRoll);
    c = load("totzone = 51\nkennlinie = 4x\n"); // unbrauchbar: Vorgabe
    CHECK(c.deadZone == s.deadZone);
    CHECK(c.curve == s.curve);
    std::filesystem::remove(dir / "redbaron.ini");
    std::filesystem::remove(dir);
}

TEST_CASE("Joystick: Ruder folgen stufenlos, Tasten gehen vor") {
    AircraftMotion m;
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    m.steer({-0.2, 0.1, 0.35});
    CHECK(m.moving());
    m.update(1 / 60.0);
    CHECK(m.state().warp < -0.05); // folgt sofort, aber weich
    CHECK(m.state().warp > -0.2);
    run(0.4);
    CHECK(m.state().warp == -0.2); // bleibt beim kleinen Ausschlag stehen
    CHECK(m.state().elevator == 0.1);
    CHECK(m.state().rudder == 0.35);
    CHECK_FALSE(m.moving());
    m.steer({-0.2004, 0.1, 0.35}); // Rauschen bewegt nichts
    CHECK_FALSE(m.moving());
    m.control('D', true);
    run(1);
    CHECK(m.state().warp == 1);
    CHECK(m.state().elevator == 0.1);
    m.control('D', false);
    run(1);
    CHECK(m.state().warp == -0.2); // zurueck zur Lage des Sticks
    m.steer({});
    run(0.5);
    CHECK_FALSE(m.moving());
    CHECK(m.state() == MotionState{});
}

TEST_CASE("Motor: Hochlaufen, Auslaufen, Druck, Knueppel, Seitenruder, Kompassrose, Klang") {
    AircraftMotion m;
    CHECK_FALSE(m.moving());
    CHECK(m.state() == MotionState{});
    m.toggleEngine();
    CHECK(m.moving());
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    run(0.05);
    CHECK(m.state().blur == 0); // erst einzelne Blaetter
    m.control('9', true);
    run(8);
    CHECK(m.speed() == doctest::Approx(125.66).epsilon(0.01));
    CHECK(m.state().blur == 1);
    CHECK(m.state().pressure == doctest::Approx(0.56).epsilon(0.05));
    CHECK(m.state().altitude < 0.005);
    CHECK(m.state().altitude >= 0);
    m.toggleEngine();
    run(2);
    CHECK(m.speed() > 0); // laeuft aus
    run(40);
    CHECK(m.speed() == 0);
    CHECK(m.state().blur == 0);
    CHECK(m.state().pressure == 0);
    CHECK_FALSE(m.moving());
    // Knueppel: begrenzte Geschwindigkeit, voller Ausschlag, Rueckkehr nach dem Loslassen.
    CHECK(m.control('D', true));
    CHECK(m.control('W', true));
    CHECK_FALSE(m.control('E', true));
    m.update(0.1);
    CHECK(m.state().warp > 0.2);
    CHECK(m.state().warp < 0.5);
    run(1);
    CHECK(m.state().warp == 1);
    CHECK(m.state().elevator == -1);
    CHECK_FALSE(m.moving());
    m.control('A', true); // beide Richtungen zugleich heben sich auf
    run(1);
    CHECK(m.state().warp == 0);
    m.control('A', false);
    m.control('D', false);
    m.control('W', false);
    CHECK(m.moving());
    run(1);
    CHECK(m.state().warp == 0);
    CHECK(m.state().elevator == 0);
    CHECK_FALSE(m.moving());
    // Seitenruder: X rechts, Y links. Ohne Motor bleibt die Kompassrose in Ruhe.
    for (const auto& [key, side] : {std::pair{'X', 1.0}, std::pair{'Y', -1.0}}) {
        m.control(key, true);
        run(1);
        CHECK(m.state().rudder == side);
        CHECK(m.state().compass == 0);
        m.control(key, false);
        run(1);
        CHECK(m.state().rudder == 0);
    }
    CHECK_FALSE(m.moving());
    // Mit laufendem Motor stoesst das Anlassen die Rose an, und das Seitenruder dreht sie: Flugzeug nach
    // rechts, Rose nach links. Nach dem Loslassen pendelt sie zurueck.
    CHECK_FALSE(m.tone(false).running);
    m.toggleEngine();
    CHECK(m.throttle() == 0); // das Vollgas von vorhin gilt nicht mehr
    m.control('9', true);
    double kick = 0;
    for (int i = 0; i < 120; ++i) m.update(1 / 60.0), kick = std::max(kick, std::abs(m.state().compass));
    CHECK(kick > 0.05);
    CHECK(kick < 0.6);
    run(15);
    CHECK(std::abs(m.state().compass) < 0.02);
    CHECK(m.tone(true).running);
    CHECK(m.tone(true).outside);
    CHECK(m.tone(false).revs == doctest::Approx(1).epsilon(0.001));
    m.control('X', true);
    run(15);
    CHECK(m.state().compass == doctest::Approx(-0.21).epsilon(0.05));
    m.control('X', false);
    run(15);
    CHECK(std::abs(m.state().compass) < 0.02);
    m.toggleEngine();
    CHECK_FALSE(m.tone(false).running);
    CHECK(m.tone(false).revs > 0.9); // laeuft hoerbar aus
    run(40);
    CHECK_FALSE(m.moving());
    MotionState stopped;
    stopped.rotor = m.state().rotor; // der Propeller bleibt stehen, wo er auslaeuft
    CHECK(m.state() == stopped);
}

TEST_CASE("Gas: Standgas nach dem Anlassen, Zifferntasten des Originals, Schubregler") {
    constexpr double rpm = 6.283185307179586 / 60;
    AircraftMotion m;
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    m.toggleEngine();
    run(12);
    CHECK(m.speed() / rpm == doctest::Approx(550).epsilon(0.001));
    CHECK(m.tone(true).running);
    CHECK(m.tone(true).revs < 0.001);
    CHECK(m.state().pressure == doctest::Approx(0.56).epsilon(0.05));
    // Tasten 1 bis 9 und 0: Gas laut RB.EXE; Tonhoehe 4000 + 11000 * (3/4 Gas) wie im Original am Boden.
    const std::pair<char, int> steps[] = {{'1', 0},   {'2', 43},  {'3', 86},  {'4', 128}, {'5', 160},
                                          {'6', 180}, {'7', 200}, {'8', 232}, {'9', 256}, {'0', 256}};
    for (const auto& [key, gas] : steps) {
        INFO(key);
        CHECK(m.control(key, true));
        CHECK(m.control(key, false)); // Loslassen aendert nichts
        run(15);
        CHECK(m.throttle() == gas / 256.0);
        CHECK(m.speed() / rpm == doctest::Approx(550 + 650 * gas / 256.0).epsilon(0.001));
        CHECK(std::abs(EngineSound::bend(m.tone(false).revs) - (4000 + gas * 12 * 11000 / 4096)) < 8);
    }
    // Schubregler: Steht er beim Anlassen auf Vollgas, bleibt es beim Standgas, bis er sich bewegt.
    StickState s;
    s.throttle = 1;
    m.toggleEngine();
    m.toggleEngine();
    m.steer(s);
    CHECK(m.throttle() == 0);
    s.throttle = 0.99; // zittert nur
    m.steer(s);
    CHECK(m.throttle() == 0);
    s.throttle = 0.9;
    m.steer(s);
    CHECK(m.throttle() == 0.9);
    s.throttle = 0.895; // danach folgt das Gas stufenlos
    m.steer(s);
    CHECK(m.throttle() == 0.895);
    m.control('3', true); // die Taste gilt, bis der Regler sich wieder bewegt
    m.steer(s);
    CHECK(m.throttle() == 86 / 256.0);
    s.throttle = 0.5;
    m.steer(s);
    CHECK(m.throttle() == 0.5);
    s.throttle.reset(); // abgesteckt: Gas bleibt
    m.steer(s);
    CHECK(m.throttle() == 0.5);

    // Regler des URSA MINOR ist die sechste Achse; +1 = Standgas. Die Pedale haben keinen.
    auto lever = [](double axis, bool invert = false) {
        JoystickSettings set;
        set.invertThrottle = invert;
        return readSticks(std::array{JoystickDevice{0x044F, 0xB679, {0, 0, 0}},
                                     JoystickDevice{0x4098, 0xBC2A, {0, 0, 0, 0, 0, axis}}}, set).throttle;
    };
    CHECK(lever(1) == 0.0);
    CHECK(lever(-1) == 1.0);
    CHECK(lever(0).value() == doctest::Approx(0.5));
    CHECK(lever(1, true) == 1.0);
    CHECK_FALSE(readSticks(std::array{JoystickDevice{0x044F, 0xB679, {0, 0, 0}}}, {}).throttle);
}

TEST_CASE("Joystick: Knoepfe fuer MG und Blip") {
    JoystickDevice ursa{0x4098, 0xBC2A, {0, 0, 0, 0, 0, 1}, std::vector<bool>(128)};
    const JoystickDevice other{1, 2, {0, 0}, std::vector<bool>(128, true)};
    auto read = [&](const JoystickSettings& s = {}) { return readSticks(std::array{ursa, other}, s); }; // other zaehlt nicht
    CHECK_FALSE(read().gun);
    CHECK_FALSE(read().blip);
    ursa.buttons[36] = true; // Knopf 37
    CHECK(read().gun);
    CHECK_FALSE(read().blip);
    ursa.buttons[36] = false, ursa.buttons[38] = true; // Knopf 39
    CHECK_FALSE(read().gun);
    CHECK(read().blip);
    JoystickSettings s;
    s.gunButton = 39, s.blipButton = 0; // 0 = keiner
    CHECK(read(s).gun);
    CHECK_FALSE(read(s).blip);
    s.gunButton = 129; // gibt es nicht
    CHECK_FALSE(read(s).gun);
    CHECK_FALSE(readSticks(std::array{JoystickDevice{0x4098, 0xBC2A, {}, {}}}, {}).gun);

    const auto dir = std::filesystem::temp_directory_path() / "rb_knopf_test";
    std::filesystem::create_directories(dir);
    auto load = [&](const char* text) {
        std::ofstream(dir / "redbaron.ini", std::ios::binary) << text;
        return loadConfig(dir).joystick;
    };
    JoystickSettings c = load("totzone = 5\n");
    CHECK(c.gunButton == 37);
    CHECK(c.blipButton == 39);
    c = load("knopf_mg = 1\r\nknopf_blip = 0\r\n");
    CHECK(c.gunButton == 1);
    CHECK(c.blipButton == 0);
    c = load("knopf_mg = 129\nknopf_blip = x\n"); // unbrauchbar: Vorgabe
    CHECK(c.gunButton == 37);
    CHECK(c.blipButton == 39);
    std::filesystem::remove(dir / "redbaron.ini");
    std::filesystem::remove(dir);
}

TEST_CASE("Blip: Zuendung unterbrochen, Motor faengt sich oder bleibt stehen") {
    AircraftMotion m;
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    StickState pressed;
    pressed.blip = true;
    m.steer(pressed); // ohne Motor ohne Wirkung
    CHECK_FALSE(m.moving());
    m.toggleEngine(); // mit unterbrochener Zuendung springt er nicht an
    run(0.1);
    CHECK_FALSE(m.engineOn());
    CHECK(m.speed() == 0);
    m.steer({});
    m.toggleEngine();
    m.control('9', true);
    run(10);
    const double full = m.speed();
    m.steer(pressed);
    CHECK(m.tone(false).cut); // sofort still
    run(1);
    CHECK(m.engineOn());
    CHECK(m.speed() < 0.6 * full);
    CHECK(m.speed() > 0.3 * full);
    m.steer({});
    CHECK_FALSE(m.tone(false).cut);
    CHECK(m.throttle() == 1);
    run(6);
    CHECK(m.speed() == doctest::Approx(full).epsilon(0.002)); // wieder auf dem eingestellten Gas
    m.steer(pressed);
    run(5);
    CHECK(m.speed() == 0);
    CHECK_FALSE(m.engineOn());
    m.steer({});
    run(30);
    CHECK_FALSE(m.moving());
    // Waehrend der Unterbrechung abgestellt: bleibt nach dem Loslassen still.
    m.toggleEngine();
    m.control('9', true);
    run(5);
    m.steer(pressed);
    m.toggleEngine();
    m.steer({});
    run(0.1);
    CHECK(m.tone(false).cut);
    m.toggleEngine();
    CHECK_FALSE(m.tone(false).cut);
}

TEST_CASE("MG: Schussfolge, Muendungsfeuer") {
    AircraftMotion m;
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    StickState fire;
    fire.gun = true;
    m.steer(fire);
    CHECK(m.moving()); // weckt das Bild
    CHECK(m.shots() == 0);
    m.update(1 / 60.0);
    CHECK(m.shots() == 1); // ohne Verzoegerung
    CHECK(m.state().flash == 1);
    CHECK(m.state().shot == 1);
    run(3);
    CHECK(m.shots() == 21); // 400 je Minute
    CHECK(m.tone(false).shots == 21u);
    CHECK_FALSE(m.tone(false).running); // schiesst auch bei stehendem Motor
    m.steer({});
    run(1);
    CHECK(m.shots() == 21);
    CHECK_FALSE(m.moving());
    CHECK(m.state() == MotionState{});
    // Leertaste: Auch gedrueckt und losgelassen zwischen zwei Bildern gibt genau einen Schuss. Schnelles Tippen
    // schiesst nicht schneller.
    m.control(' ', true);
    m.control(' ', false);
    run(0.5);
    CHECK(m.shots() == 22);
    for (int i = 0; i < 60; ++i) {
        m.steer(i % 2 ? fire : StickState{});
        m.update(1 / 60.0);
    }
    CHECK(m.shots() >= 28);
    CHECK(m.shots() <= 29);
    m.steer({});
    m.reset();
    CHECK(m.shots() == 0);
    CHECK_FALSE(m.moving());
}

TEST_CASE("MG in VIEW AIRPLANES und im Cockpit") {
    App a(game());
    a.modelDir = RB_MODEL_DIR;
    a.push(makeAirplaneViewer(a, "Fokker Eindecker"));
    a.applyChanges();
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) a.update(1 / 60.0); };
    StickState fire;
    fire.gun = true;
    auto check = [&](auto press, auto release) { // Feuer blitzt auf, mit und ohne Echtfarben gleich, und erlischt
        const auto still = shot(a);
        const auto depth = a.depth();
        CHECK_FALSE(a.animating());
        press();
        CHECK(a.animating());
        a.update(1 / 60.0);
        const auto first = shot(a);
        CHECK(first != still);
        a.trueColor = false;
        CHECK(shot(a) == first);
        a.trueColor = true;
        run(0.15);
        CHECK(shot(a) != first); // der naechste Schuss sieht anders aus
        CHECK(a.depth() == depth);
        CHECK(a.engineTone().shots.value() >= 2);
        release();
        run(1);
        CHECK_FALSE(a.animating());
        CHECK(shot(a) == still);
    };
    auto byStick = [&] { check([&] { a.steer(fire); }, [&] { a.steer({}); }); };
    a.airplaneCamera.heading = 2.9; // von vorn, 320x200
    a.airplaneCamera.zoom = 3;
    byStick();
    auto up = key(Key::Space);
    up.type = Input::KeyUp;
    // Der angeschlossene, ruhige Stick stellt das Feuer der Taste nicht ab.
    auto byKey = [&] { check([&] { a.input(key(Key::Space)), a.steer({}); }, [&] { a.input(up); }); };
    byKey();
    a.input(key(Key::Char, 'C'));
    REQUIRE(a.depth() == 2);
    byStick();
    byKey();
    // Leertaste im Cockpit gehalten, draussen losgelassen: Das Feuer endet.
    a.input(key(Key::Space));
    a.input(key(Key::Char, 'C'));
    a.applyChanges();
    REQUIRE(a.depth() == 1);
    CHECK(a.animating());
    a.input(up);
    run(1);
    CHECK_FALSE(a.animating());
    // Andere Flugzeuge haben noch keine beweglichen Teile.
    a.input(key(Key::PageDown));
    a.steer(fire);
    CHECK_FALSE(a.animating());
    CHECK_FALSE(a.engineTone().shots);
    a.input(key(Key::PageUp));
    // Beim Eindecker feuert die Leertaste auch dann, wenn ein Knopf gewaehlt ist; Enter loest ihn aus.
    a.input(mouse(Input::MouseMove, 275, 184)); // BACK
    a.input(key(Key::Space));
    CHECK(a.depth() == 1);
    CHECK(a.animating());
    a.input(up);
    a.input(key(Key::Enter));
    CHECK_FALSE(a.running());
}

TEST_CASE("Taste E und Steuertasten in VIEW AIRPLANES und im Cockpit") {
    App a(game());
    a.modelDir = RB_MODEL_DIR;
    a.push(makeAirplaneViewer(a, "Fokker Eindecker"));
    a.applyChanges();
    a.airplaneCamera.heading = 2.9; // von vorn, der Propeller ist gut zu sehen
    const auto still = shot(a);
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) a.update(1 / 60.0); };
    auto up = [](char ch) {
        Input i = key(Key::Char, ch);
        i.type = Input::KeyUp;
        return i;
    };
    // Farbnummern mit und ohne Echtfarben gleich, auch in der durchscheinenden Kreisflaeche.
    auto sameColors = [&] {
        const auto color = shot(a);
        a.trueColor = false;
        CHECK(shot(a) == color);
        a.trueColor = true;
    };
    CHECK_FALSE(a.animating());
    // Steuerung in der Aussenansicht; A dreht die Kamera nicht mehr, das macht R.
    for (const char ch : {'W', 'A', 'S', 'D', 'Y', 'X'}) {
        INFO(ch);
        a.input(key(Key::Char, ch));
        CHECK(a.animating());
        run(1);
        CHECK_FALSE(a.animating());
        CHECK(shot(a) != still);
        a.input(up(ch));
        run(1);
        CHECK_FALSE(a.animating());
        CHECK(shot(a) == still);
    }
    a.input(key(Key::Char, 'R'));
    CHECK(a.animating());
    a.input(key(Key::Char, 'R'));
    CHECK_FALSE(a.animating());
    CHECK_FALSE(a.engineTone().running);
    a.input(key(Key::Char, 'E'));
    CHECK(a.animating());
    CHECK(a.engineTone().running);
    CHECK(a.engineTone().outside);
    run(0.1);
    CHECK(shot(a) != still);
    run(0.15);
    sameColors(); // Uebergang
    run(4);
    CHECK(shot(a) != still);
    sameColors();
    // Der Motor laeuft im Cockpit weiter, dort schaltet ihn E aus; nach dem Auslaufen steht das Bild.
    a.input(key(Key::Char, 'C'));
    REQUIRE(a.depth() == 2);
    CHECK(a.animating());
    CHECK(a.engineTone().running);
    CHECK_FALSE(a.engineTone().outside);
    a.input(key(Key::Char, 'G')); // unter dem Menue steht alles, auch der Klang
    CHECK_FALSE(a.engineTone().running);
    a.input(key(Key::Char, 'G'));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(a.engineTone().running);
    sameColors();
    const auto before = shot(a);
    run(0.1);
    CHECK(shot(a) != before); // Zeiger zittern
    a.input(key(Key::Char, 'E'));
    run(40);
    CHECK_FALSE(a.animating());
    // Knueppel folgt der gehaltenen Taste und federt zurueck.
    const auto front = shot(a);
    for (const char ch : {'W', 'A', 'S', 'D'}) {
        INFO(ch);
        a.input(key(Key::Char, ch));
        CHECK(a.animating());
        run(1);
        CHECK_FALSE(a.animating());
        CHECK(shot(a) != front);
        a.input(up(ch));
        CHECK(a.animating());
        run(1);
        CHECK_FALSE(a.animating());
        CHECK(shot(a) == front);
    }
    // Loslassen unter einem Menue oder nach dem Verlassen: Es bleibt keine Taste haengen.
    a.input(key(Key::Char, 'D'));
    run(1);
    a.input(key(Key::Char, 'G'));
    REQUIRE(a.depth() == 3);
    a.input(up('D'));
    a.input(key(Key::Char, 'G'));
    REQUIRE(a.depth() == 2);
    run(1);
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == front);
    a.input(key(Key::Char, 'S'));
    run(1);
    a.input(key(Key::Escape));
    REQUIRE(a.depth() == 1);
    run(1);
    CHECK_FALSE(a.animating());
    const auto pulled = shot(a); // S ist noch gedrueckt und wirkt aussen weiter
    a.input(up('S'));
    CHECK(a.animating());
    run(1);
    CHECK_FALSE(a.animating());
    CHECK(shot(a) != pulled);

    // Blaettern stellt den Motor ab; andere Flugzeuge und die Originalmodelle haben keinen.
    a.input(key(Key::Char, 'E'));
    run(1);
    a.input(key(Key::PageDown));
    CHECK_FALSE(a.animating());
    CHECK_FALSE(a.engineTone().running);
    a.input(key(Key::Char, 'E'));
    a.input(key(Key::Char, 'D'));
    CHECK_FALSE(a.animating());
    a.input(up('D'));
    a.input(key(Key::PageUp));
    CHECK(shot(a) == still);
    a.detailedModels = false;
    a.input(key(Key::Char, 'E'));
    CHECK_FALSE(a.animating());
}

// Zoom der Aussenansicht (Wunsch des Nutzers): alle Flugzeuge, Vergroesserung um das Flugzeug.
TEST_CASE("Mausrad in VIEW AIRPLANES: vergroessern, Grenzen, zurueck") {
    App a(game());
    a.modelDir = RB_MODEL_DIR;
    Input wheel;
    wheel.type = Input::Wheel;
    for (const char* name : {"Fokker Eindecker", "Spad 7"}) {
        INFO(name);
        a.push(makeAirplaneViewer(a, name));
        a.applyChanges();
        const auto normal = shot(a);
        wheel.wheel = 1;
        a.input(wheel);
        CHECK(a.airplaneCamera.zoom == doctest::Approx(1.15));
        CHECK(shot(a) != normal);
        wheel.wheel = -1;
        a.input(wheel);
        CHECK(a.airplaneCamera.zoom == 1);
        CHECK(shot(a) == normal);
        for (const double way : {1.0, -1.0}) {
            wheel.wheel = way;
            for (int i = 0; i < 40; ++i) a.input(wheel);
            CHECK(a.airplaneCamera.zoom == (way > 0 ? 6 : 0.6));
            CHECK(shot(a).size() == 320u * 200u);
        }
        a.input(key(Key::Home));
        CHECK(shot(a) == normal);
    }
}
