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
#include "app/ui.h"
#include "formats/aces.h"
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
constexpr int kGraphicsRow[] = {32, 66, 94, 122, 150};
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

    // ROTATE: Kamera kreist, bis der Knopf erneut gedrueckt wird; A schaltet ebenso.
    const auto still = shot(b);
    click(b, 284, 157);
    CHECK(b.animating());
    b.update(1.0);
    b.input(mouse(Input::MouseLeave, 0, 0));
    const auto turned = shot(b);
    CHECK(turned != still);
    b.input(key(Key::Char, 'A'));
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
    a.input(key(Key::Char, 'R')); // die frueheren Tasten R, H, F und M schalten nichts mehr
    a.input(key(Key::Char, 'H'));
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
        return std::tuple{a.airplaneHighRes, a.trueColor, !a.originalSky, a.detailedModels};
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
    CHECK(settings() == std::tuple{false, true, true, true});
    CHECK_FALSE(radioOn(0));
    CHECK_FALSE(offChosen(0)); // gemischt: in der obersten Zeile ist keiner gewaehlt
    CHECK_FALSE(radioOn(1));
    CHECK(offChosen(1));
    for (int i = 2; i < 5; ++i) {
        CHECK(radioOn(i));
        CHECK_FALSE(offChosen(i));
    }
    // Hauptschalter: nicht alle an -> alle an, dann alle aus.
    click(a, 76.5, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{true, true, true, true});
    for (int i = 0; i < 5; ++i) CHECK(radioOn(i));
    click(a, 76.5, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{false, false, false, false});
    for (int i = 0; i < 5; ++i) CHECK_FALSE(radioOn(i));
    // Einzelne Schalter; sind alle vier an, ist es auch der Hauptschalter.
    for (int i = 1; i < 5; ++i) {
        CHECK_FALSE(radioOn(0));
        click(a, 76.5, kGraphicsRow[i] + 0.5);
        CHECK(radioOn(i));
    }
    CHECK(radioOn(0));
    CHECK(settings() == std::tuple{true, true, true, true});
    // ON und OFF setzen, statt umzuschalten; die oberste Zeile setzt alle.
    click(a, kOffX, kGraphicsRow[3] + 0.5);
    CHECK(settings() == std::tuple{true, true, false, true});
    click(a, kOffX, kGraphicsRow[3] + 0.5);
    CHECK(settings() == std::tuple{true, true, false, true});
    CHECK(offChosen(3));
    click(a, kOnX, kGraphicsRow[3] + 0.5);
    CHECK(settings() == std::tuple{true, true, true, true});
    click(a, kOffX, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{false, false, false, false});
    CHECK(offChosen(0));
    click(a, kOnX, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{true, true, true, true});
    // Ausgeloest wird erst beim Loslassen auf demselben Knopf, auch zwischen ON und OFF.
    a.input(mouse(Input::MouseDown, kOnX, kGraphicsRow[1] + 0.5));
    a.input(mouse(Input::MouseUp, kOffX, kGraphicsRow[1] + 0.5));
    CHECK(settings() == std::tuple{true, true, true, true});
    a.input(mouse(Input::MouseDown, 76.5, kGraphicsRow[1] + 0.5));
    a.input(mouse(Input::MouseUp, 76.5, kGraphicsRow[2] + 0.5));
    CHECK(settings() == std::tuple{true, true, true, true});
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
    CHECK(settings() == std::tuple{false, true, true, true});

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
    {
        App a(game());
        a.graphicsFile = file;
        a.push(makeMainMenu(a));
        a.applyChanges();
        toggleGraphics(a, 1); // hohe Aufloesung an
        toggleGraphics(a, 4); // verfeinerte Modelle aus
        CHECK(a.airplaneHighRes);
        CHECK_FALSE(a.detailedModels);
    }
    REQUIRE(std::filesystem::exists(file));
    CHECK_FALSE(std::filesystem::exists(dir / "grafik.ini.neu"));
    const GraphicsSettings s = loadGraphics(file);
    CHECK(s.highRes);
    CHECK_FALSE(s.detailedModels);
    CHECK(s.trueColor);
    CHECK_FALSE(s.originalSky);
    App b(game());
    b.setGraphics(s);
    CHECK(b.airplaneHighRes);
    CHECK_FALSE(b.detailedModels);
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
