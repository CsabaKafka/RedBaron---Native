// Rasterizer, switches of the models and operation of the screens, without a window.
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
// Left click: press and release at the same spot.
void click(App& a, double x, double y) {
    a.input(mouse(Input::MouseDown, x, y));
    if (a.running()) a.input(mouse(Input::MouseUp, x, y));
}
// Hold an arrow of the arrow diamond: the camera glides as long as it is pressed.
void hold(App& a, double x, double y, double seconds) {
    a.input(mouse(Input::MouseDown, x, y));
    CHECK(a.animating());
    a.update(seconds);
    a.input(mouse(Input::MouseUp, x, y));
    CHECK_FALSE(a.animating());
    a.input(mouse(Input::MouseLeave, 0, 0));
}
// Center of the name button of an option in GRAPHICS OPTIONS: 0 all, 1 resolution, 2 true color, 3 sky, 4 models; plus
// the centers of the buttons ON and OFF next to it.
constexpr int kGraphicsRow[] = {30, 56, 80, 104, 128, 152};
constexpr double kOnX = 131.5, kOffX = 152.5;
// Toggles an option in the menu GRAPHICS OPTIONS: G key, click, G key. Afterwards the mouse is outside the window, the
// test puts it back itself.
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

TEST_CASE("Polygon: concave, hidden, near plane") {
    Framebuffer fb(100, 100);
    Raster r(fb, 100, 1.0);
    // L shape at depth 100: the missing corner at the top right stays empty.
    r.polygon({{-40, 100, -40}, {40, 100, -40}, {40, 100, 0}, {0, 100, 0}, {0, 100, 40}, {-40, 100, 40}}, 7, 0);
    CHECK(fb.px[fb.index(20, 20)] == 7);
    CHECK(fb.px[fb.index(80, 80)] == 7);
    CHECK(fb.px[fb.index(80, 20)] == 0);
    // A face behind it hides nothing, one in front does.
    r.polygon({{-90, 200, -90}, {90, 200, -90}, {90, 200, 90}, {-90, 200, 90}}, 9, 1);
    CHECK(fb.px[fb.index(20, 80)] == 7);
    CHECK(fb.px[fb.index(80, 20)] == 9);
    // Reaches behind the camera: gets clipped, no crash.
    r.polygon({{-50, -100, -10}, {50, -100, -10}, {0, 300, -10}}, 3, 0);
    r.line({0, -10, 0}, {0, 50, 5}, 4, 0, 2);
}

TEST_CASE("Damage switches alternatives instead of drawing both") {
    const auto m = loadModel(game(), "FOKDR1").model;
    ModelView v;
    v.yaw = 2.5;
    v.pitch = 0.4;
    v.detail = 3;
    const auto whole = render(m, v);
    v.state[1] = 1;
    CHECK(render(m, v) != whole);
    // Every part with switch 1 and two groups occurs only once.
    int switched = 0;
    for (const auto& p : m.details[3].parts) switched += p.switchId == 1 && p.groupCount == 2;
    CHECK(switched == 3);
}

TEST_CASE("All models, detail levels and states can be drawn") {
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

TEST_CASE("Main menu: submenu, notice, image viewer on F2, airplanes, F3, quit") {
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    REQUIRE(a.drawsCursor());
    const auto menu = shot(a);
    a.input(mouse(Input::MouseDown, 80, 66)); // FLY SINGLE MISSION: pressing alone triggers nothing
    a.input(mouse(Input::MouseUp, 80, 86));   // neither does releasing on CAREER MENU
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    click(a, 80, 66);
    const auto sub = shot(a);
    CHECK(sub != menu);
    a.input(mouse(Input::MouseMove, 90, 45)); // FLY A HISTORIC MISSION highlighted
    const auto hot = shot(a);
    CHECK(hot != sub);
    click(a, 90, 45);
    CHECK(shot(a) != hot); // notice
    a.input(key(Key::Escape)); // closes only the notice
    CHECK(shot(a) == hot);
    click(a, 230, 170); // RETURN TO MAIN
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    // Keyboard in the submenu: space triggers like Enter, Esc goes back one level at a time.
    a.input(key(Key::Down));  // DOGFIGHT A FAMOUS ACE
    a.input(key(Key::Down));  // FLY SINGLE MISSION
    a.input(key(Key::Space));
    CHECK(shot(a) == sub);
    a.input(key(Key::Down));  // FLY A HISTORIC MISSION
    const auto selected = shot(a);
    CHECK(selected != sub);
    a.input(key(Key::Space)); // notice
    CHECK(shot(a) != selected);
    a.input(key(Key::Escape));
    CHECK(shot(a) == selected);
    a.input(key(Key::Escape));
    REQUIRE(a.running());
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    a.input(key(Key::F2));
    CHECK_FALSE(a.drawsCursor()); // image viewer
    a.input(key(Key::Escape));
    CHECK(shot(a) == menu);
    // Keyboard: the first arrow key selects DOGFIGHT, then three down to VIEW AIRPLANES.
    for (int i = 0; i < 4; ++i) a.input(key(Key::Down));
    a.input(key(Key::Enter));
    const auto airplanes = shot(a); // VIEW AIRPLANES: dialog VIEW WHOSE AIRPLANES?
    CHECK(airplanes.size() == 320u * 200u);
    CHECK(airplanes != menu);
    CHECK(a.drawsCursor());
    a.input(key(Key::Escape));
    REQUIRE(a.running());
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    a.input(key(Key::F3)); // our own 3D viewer
    CHECK(shot(a).size() == 1280u * 800u);
    a.input(key(Key::Escape));
    REQUIRE(a.running());
    a.input(key(Key::Escape)); // Esc and right click do nothing in the main menu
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

TEST_CASE("Arrow keys cycle column by column, the mouse pointer follows") {
    using P = std::pair<double, double>;
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    a.input(key(Key::Down)); // DOGFIGHT A FAMOUS ACE, button 17..142 x 38..55
    CHECK(a.takeMouseWarp() == P{79.5, 46.5});
    a.input(key(Key::Up)); // from the first to the last: QUIT
    CHECK(a.takeMouseWarp() == P{79.5, 166.5});
    a.input(key(Key::Down)); // from the last back to the first
    CHECK(a.takeMouseWarp() == P{79.5, 46.5});
    a.input(key(Key::Up));
    a.input(key(Key::Enter)); // QUIT
    CHECK_FALSE(a.running());

    App b(game());
    b.push(makeSingleMissionMenu(b));
    b.applyChanges();
    for (int i = 0; i < 7; ++i) b.input(key(Key::Down)); // bottom left, BEST MISSIONS
    CHECK(b.takeMouseWarp() == P{89.5, 170.5});
    b.input(key(Key::Down)); // top right, STOP A BOMBING RAID
    CHECK(b.takeMouseWarp() == P{228.5, 45.5});
    for (int i = 0; i < 6; ++i) b.input(key(Key::Down)); // bottom right, RETURN TO MAIN
    CHECK(b.takeMouseWarp() == P{228.5, 170.5});
    b.input(key(Key::Down)); // top left again
    CHECK(b.takeMouseWarp() == P{89.5, 45.5});
    b.input(key(Key::Right));
    CHECK(b.takeMouseWarp() == P{228.5, 45.5});
}

// Comparison with DOSBox screenshots of the original (referenz/, not in the repository).
TEST_CASE("Menus match the screenshots of the original pixel by pixel") {
    struct Ref {
        const char* file;
        bool sub;
        int mx, my; // mouse position in the screenshot
    };
    for (const Ref r : {Ref{"ps_000.png", false, 166, 63}, Ref{"ps_001.png", false, 131, 67},
                        Ref{"ps_002.png", true, 285, 25}, Ref{"ps_003.png", true, 139, 43}}) {
        const auto file = std::filesystem::path(RB_REFERENCE_DIR) / r.file;
        if (!std::filesystem::exists(file)) {
            MESSAGE("Skipped, missing: " << file.string());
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

TEST_CASE("VIEW AIRPLANES: paging in a circle, buttons, arrow diamond, back") {
    App b(game());
    b.push(makeMainMenu(b));
    b.applyChanges();
    click(b, 80, 106);  // VIEW AIRPLANES
    click(b, 150, 78);  // German Air Service
    REQUIRE(b.running());
    b.input(mouse(Input::MouseLeave, 0, 0));
    const auto first = shot(b);

    // All 10 German airplanes can be shown, NEXT wraps to the first one at the end.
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
    click(b, 55, 186); // PREVIOUS from the first to the last
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) != first);
    b.input(key(Key::PageDown));
    CHECK(shot(b) == first);

    // Arrow diamond: the camera glides as long as an arrow is pressed (our choice; in the original one step per click,
    // up/down zoom). A short click without time in between moves nothing, without input nothing moves (as in
    // ps_006/ps_007).
    click(b, 43, 159);
    click(b, 35, 167);
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == first);
    hold(b, 43, 159, 0.1); // right
    const auto right = shot(b);
    CHECK(right != first);
    b.update(5.0);
    CHECK(shot(b) == right);
    hold(b, 27, 159, 0.1); // left: back
    CHECK(shot(b) == first);
    hold(b, 35, 167, 0.1); // down
    CHECK(shot(b) != first);
    hold(b, 35, 151, 0.1); // up: back again
    CHECK(shot(b) == first);
    hold(b, 35, 151, 2.0); // up to the limit
    const auto top = shot(b);
    CHECK(top != first);
    hold(b, 35, 151, 1.0);
    CHECK(shot(b) == top);
    b.input(mouse(Input::MouseDown, 35, 167)); // mouse pointer leaves the arrow: the movement ends
    b.input(mouse(Input::MouseMove, 80, 120));
    CHECK_FALSE(b.animating());
    b.update(1.0);
    b.input(mouse(Input::MouseUp, 80, 120));
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == top);
    hold(b, 35, 167, 1.2); // from 0.6 back to 0
    CHECK(shot(b) == first);
    // The camera position is kept when paging (confirmed by playing the original).
    hold(b, 43, 159, 0.1);
    click(b, 160, 186); // NEXT
    click(b, 55, 186);  // PREVIOUS
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == right);
    hold(b, 27, 159, 0.1);
    CHECK(shot(b) == first);

    // ROTATE: the camera orbits until the button is pressed again; R toggles as well.
    const auto still = shot(b);
    click(b, 284, 157);
    CHECK(b.animating());
    b.update(1.0);
    b.input(mouse(Input::MouseLeave, 0, 0));
    const auto turned = shot(b);
    CHECK(turned != still);
    b.input(key(Key::Char, 'A')); // control key, no effect here
    CHECK(b.animating());
    b.input(key(Key::Char, 'R'));
    CHECK_FALSE(b.animating());
    b.update(1.0);
    CHECK(shot(b) != turned); // switched off: button no longer highlighted, the image stands still
    const auto stopped = shot(b);
    b.update(1.0);
    CHECK(shot(b) == stopped);

    // Arrow keys cycle through the buttons (PREVIOUS, NEXT, BACK, ROTATE), the mouse pointer follows; Enter triggers.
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
    b.input(key(Key::Enter)); // BACK: back to the selection (our choice)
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
    click(b, 150, 78); // German Air Service, Esc leads back as well
    b.input(key(Key::Escape));
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == dialog);
    click(b, 150, 78); // right click too
    b.input(mouse(Input::MouseDown, 160, 60, 3));
    b.input(mouse(Input::MouseUp, 160, 60, 3));
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == dialog);
    b.input(key(Key::Escape)); // from the selection to the main menu
    b.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(b) == menu);
}

TEST_CASE("VIEW WHOSE AIRPLANES?: sides, CANCEL, Famous Aces, camera is kept in the session") {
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
    a.input(mouse(Input::MouseDown, 20, 20, 3)); // right click like CANCEL
    a.input(mouse(Input::MouseUp, 20, 20, 3));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);

    // Famous Aces: list of aces, Esc leads back to the selection.
    click(a, 80, 106);
    click(a, 150, 120);
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) != dialog);
    a.input(key(Key::Escape));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == dialog);

    // Keyboard: cycles through the buttons, the mouse pointer follows; Royal Flying Corps starts with the Nieuport 11
    // (ps_085).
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

    // BACK leads back to the selection (our choice). The camera is kept (confirmed by playing the original: the initial
    // view only appears after a restart), even across the main menu.
    hold(a, 43, 159, 0.1); // right
    click(a, 264, 186); // BACK
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == dialog);
    click(a, 149, 140); // CANCEL
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == menu);
    click(a, 80, 106);
    click(a, 150, 78); // German Air Service starts with the Fokker Eindecker (ps_016 = ps_006)
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) != fresh("Fokker Eindecker", 0));
    CHECK(shot(a) == fresh("Fokker Eindecker", 1));
}

namespace {
// Differing pixels of a screenshot; skip: pixels that are not compared.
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

TEST_CASE("VIEW WHOSE AIRPLANES?: matches ps_015 pixel by pixel, German Air Service ps_016") {
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    click(a, 80, 106);
    a.input(mouse(Input::MouseMove, 0.5, 199.5)); // mouse pointer as in the screenshot
    Canvas c;
    a.draw(c);
    const auto [wrong, compared] = compareShot("ps_015.png", c, [](int, int) { return false; });
    if (wrong == -2) MESSAGE("Skipped, missing: ps_015.png");
    else CHECK(wrong == 0);

    // After German Air Service: frame as in ps_016 (same as ps_006). Excluded are the scene, the changed text field and
    // CONTINUE, below which the mouse pointer stands in the screenshot (the original does not highlight).
    click(a, 150, 78);
    a.input(mouse(Input::MouseLeave, 0, 0));
    Canvas d;
    a.draw(d);
    const auto [wrong2, compared2] = compareShot("ps_016.png", d, [](int x, int y) {
        return (y >= 50 && y < 140) || (y >= 141 && y <= 175 && x >= 60) || (x >= 219 && x <= 310 && y >= 178 && y <= 195);
    });
    if (wrong2 == -2) MESSAGE("Skipped, missing: ps_016.png");
    else {
        CHECK(compared2 > 24000);
        CHECK(wrong2 == 0);
    }
}

namespace {
// Inner area of the button BACK; the original shows CONTINUE there (renamed, our choice), the edge of the button is
// still compared.
bool backLabel(int x, int y) { return x >= 221 && x <= 308 && y >= 180 && y <= 193; }

// Main menu -> VIEW AIRPLANES -> Famous Aces.
void openAceList(App& a) {
    a.push(makeMainMenu(a));
    a.applyChanges();
    click(a, 80, 106);
    click(a, 150, 120);
}
} // namespace

// List of aces against ps_017 to ps_022, whole image including the mouse pointer. Selection and scrolling as in the
// screenshot, reached with the arrow key.
TEST_CASE("Famous Aces: list matches ps_017 to ps_022 pixel by pixel") {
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
        if (wrong == -2) MESSAGE("Skipped, missing: " << r.file);
        else {
            CHECK(compared == 64000);
            CHECK(wrong == 0);
        }
    }
}

TEST_CASE("Famous Aces: CANCEL, SELECT, BACK, selection with mouse and arrows") {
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

    // CANCEL and right click lead back to the selection (our choice; original: main menu).
    click(a, 120, 188);
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == dialog);
    click(a, 150, 120);
    a.input(mouse(Input::MouseDown, 60, 150, 3));
    a.input(mouse(Input::MouseUp, 60, 150, 3));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == dialog);

    // Lower arrow field like the arrow key, a click on a row selects it.
    click(a, 150, 120);
    click(a, 205, 96);
    a.input(mouse(Input::MouseLeave, 0, 0));
    const auto second = shot(a);
    CHECK(second != list);
    click(a, 205, 48); // upper arrow field
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == list);
    a.input(key(Key::Down));
    CHECK(shot(a) == second);
    click(a, 60, 46); // row 1
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == second);
    click(a, 60, 40); // row 0
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == list);

    // SELECT shows the airplanes of the ace (Richthofen: Albatros D.III, D.Va, Fokker Dr.I); BACK leads back to the
    // list.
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
    a.input(key(Key::Enter)); // Enter like SELECT
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(shot(a) == viewer);
}

// Ace view: title bar (rows 0..11, sky below) and lower bar (from row 176) against ps_023 (von Richthofen, ACE.DAT 0)
// and ps_026 (Mannock, ACE.DAT 11). Scene, livery and text field (ROTATE is our addition) cannot be compared yet.
TEST_CASE("Famous Aces: frame of the ace view matches ps_023 and ps_026") {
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
        if (wrong == -2) MESSAGE("Skipped, missing: " << r.file);
        else {
            CHECK(compared == 36 * 320 - 88 * 14);
            CHECK(wrong == 0);
        }
    }
}

// The first image per ace (ps_028 to ps_074): title bar and sky (rows 0..39) pixel by pixel. The sky depends on the
// horizon row of the ace; terrain and airplane start below.
TEST_CASE("Famous Aces: title and sky of every ace match the screenshots") {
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
        if (wrong == -2) MESSAGE("Skipped, missing: " << r.file);
        else {
            CHECK(compared == 40 * 320);
            CHECK(wrong == 0);
        }
    }
}

// The table of ace liveries covers every airplane of every ace in the loose files exactly once, every ace has a scene.
TEST_CASE("Famous Aces: livery and scene for every ace airplane") {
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
    // The livery takes effect: Richthofen's Albatros D.III is red (color 35), in the normal viewer the D.III carries
    // the standard colors without red.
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

// Markings (switch 2) only for the ace who carries them in the original. Udet's Eindecker (ACE.DAT 1, ps_031) and
// Boelcke's (ACE.DAT 5, ps_047) have the same livery and scene as the Eindecker in VIEW AIRPLANES; only Udet's shows
// the red stripe (group 0). The scene below the title bar (rows 40..139) is compared.
TEST_CASE("Famous Aces: markings only for their own ace") {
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
            red += udet[i] >= 24 && udet[i] <= 35; // red row of FIGHTER.PAL (85,0,0 to 166,44,44)
        }
    CHECK(diff > 20);
    CHECK(red == diff);

    // The D.VII shows no "LO" in VIEW AIRPLANES (ps_084), although the model contains it as group 0.
    o.first = "Fokker D. VII";
    const auto d7 = plain(o);
    o.marking = -1;
    CHECK(differ(plain(o), d7) == 0);
    o.marking = 0;
    CHECK(differ(plain(o), d7) > 20);
}

// Zone 5 of the S.E.5a is the cowling: red on Ball's (color 26, ps_070), green on Mannock's as in VIEW AIRPLANES
// (ps_057, ps_092). On Ball's S.E.5a only the cowling carries color 26.
TEST_CASE("Famous Aces: cowling of the S.E.5a") {
    auto count26 = [](std::size_t ace) {
        App a(game());
        a.push(makeAceViewer(a, ace));
        a.applyChanges();
        click(a, 160, 186); // NEXT: second airplane, the S.E.5a
        a.input(mouse(Input::MouseMove, 319.5, 199.5));
        Canvas c;
        a.draw(c);
        return std::count(c.fb.px.begin() + 40 * 320, c.fb.px.begin() + 140 * 320, std::uint8_t{26});
    };
    CHECK(count26(14) > 200); // Ball
    CHECK(count26(11) == 0);  // Mannock
}

// GRAPHICS OPTIONS switches VIEW AIRPLANES to 1280x800 and back; the setting belongs to the session. Frame, title and
// lower bar are the 320x200 graphics magnified 4 times; the airplane is computed finer (4x4 blocks with more than one
// color).
TEST_CASE("VIEW AIRPLANES: high resolution from GRAPHICS OPTIONS") {
    App a(game());
    a.push(makeAirplaneViewer(a, "Fokker Dr. I"));
    a.applyChanges();
    a.input(mouse(Input::MouseMove, 319.5, 199.5));
    Canvas lo;
    a.draw(lo);
    REQUIRE(lo.fb.width == 320);
    a.input(key(Key::Char, 'H')); // the former keys H, F and M no longer switch anything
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

    // Is kept the next time it opens, the menu switches back to the image of the original.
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

// Paging through both sides: title and sky (rows 0..35; the upper wing of the triplane reaches row 37) match ps_075 to
// ps_096 in the order of the screenshots (German Air Service from ps_075, Royal Flying Corps from ps_085 on).
TEST_CASE("VIEW AIRPLANES: order, title and sky match ps_075 to ps_096") {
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
            if (wrong == -2) MESSAGE("Skipped, missing: " << file);
            else {
                CHECK(compared == 36 * 320);
                CHECK(wrong == 0);
            }
            a.input(key(Key::PageDown));
        }
        (void)plane;
    }
}

// Landscape from PTPLANE.TBL/.WLD: the centers of flag, hangar, trees and tower (each by colors in a section) are at
// most 3 pixels off those of the screenshots. The rotations of ps_009 (-15.81 degrees) and ps_004 (88.74 degrees) come
// from the joint fit of all rotated images; the airplane camera alone yields 88.9 degrees for ps_004. The hill is
// missing because the airplane partly hides it in the original.
TEST_CASE("VIEW AIRPLANES: landscape stands as in ps_075, ps_085, ps_009 and ps_004") {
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
         {{"Flag", {78, 64, 84, 30, 135}, 55, 84, 40, 70}, {"Hangar", hangar, 65, 84, 95, 140}, {"Trees", trees, 65, 84, 290, 320}}},
        {"ps_085.png", "Nieuport 11", 0,
         {{"Flag", {78, 79, 29, 105, 20}, 50, 80, 40, 70}, {"Hangar", hangar, 61, 80, 95, 140}, {"Trees", trees, 61, 80, 290, 320}}},
        {"ps_009.png", "Fokker Eindecker", -15.81, {{"Flag", {78, 64, 84, 30, 135}, 55, 84, 85, 115}, {"Trees", trees, 65, 84, 190, 260}}},
        {"ps_004.png", "Spad 7", 88.74, {{"Tower", {69, 66, 43, 124, 127}, 55, 78, 200, 270}, {"Trees", trees, 55, 78, 40, 80}}}};
    for (const Shot& s : shots) {
        const auto file = std::filesystem::path(RB_REFERENCE_DIR) / s.file;
        if (!std::filesystem::exists(file)) {
            MESSAGE("Skipped, missing: " << file.string());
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

// Ground at the horizon: the first 3 rows from the horizon on are color 119. The left edge (x 0..37) is compared, where
// the original shows neither landscape nor airplane.
TEST_CASE("VIEW AIRPLANES: ground band at the horizon matches ps_075 and ps_085") {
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
        if (wrong == -2) MESSAGE("Skipped, missing: " << s.file);
        else {
            CHECK(compared == 38 * 4);
            CHECK(wrong == 0);
        }
        for (int y = h; y < h + 3; ++y) CHECK(c.fb.px[c.fb.index(0, y)] == 119);
        CHECK(c.fb.px[c.fb.index(0, h - 1)] == 63);
    }
}

// Deliberate change from the original: true color for the scene. The color numbers stay exactly those of the 256-color
// output; frame, text and mouse pointer keep their palette colors.
TEST_CASE("VIEW AIRPLANES: true color, GRAPHICS OPTIONS switches to 256 colors") {
    for (const bool high : {false, true}) {
        INFO("high " << high);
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
        // lower bar and mouse pointer: palette colors.
        int wrong = 0;
        for (int y = 140 * k; y < 200 * k; ++y)
            for (int x = 0; x < 320 * k; ++x) wrong += !(rgbAt(x, y) == tc.pal[tc.fb.px[tc.fb.index(x, y)]]);
        CHECK(wrong == 0);
        // Sky at the left edge (below the title bar down to the horizon 78): continuous, brighter toward the horizon.
        std::set<std::tuple<int, int, int>> shades;
        for (int y = 12 * k; y < 78 * k; ++y) {
            const Rgb c = rgbAt(0, y), below = rgbAt(0, y + 1);
            shades.insert({c.r, c.g, c.b});
            if (y + 1 < 78 * k) CHECK(lum(below) >= lum(c));
        }
        CHECK(shades.size() >= 40u);
        // The shadow (color 64) only darkens the ground instead of painting it black.
        int lighter = 0;
        for (int y = 100 * k; y < 140 * k; ++y)
            for (int x = 0; x < 320 * k; ++x)
                if (tc.fb.px[tc.fb.index(x, y)] == 64) lighter += lum(rgbAt(x, y)) > lum(tc.pal[64]) + 20;
        CHECK(lighter > 100 * k * k);
    }
}

// Refined models (our addition): GRAPHICS OPTIONS switches to the models of the original. Airplanes without a refined
// model look the same in both versions.
TEST_CASE("VIEW AIRPLANES: refined Albatros D. III, GRAPHICS OPTIONS shows the original") {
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
    CHECK(differ > 200); // about 400 pixels in 320x200 (outline of fuselage, spinner, airfoils)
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

// Textured model of our own for the Fokker Eindecker: replaces the refined model in VIEW AIRPLANES; OFF for Detailed
// Models shows the original, the aces keep their livery.
TEST_CASE("VIEW AIRPLANES: textured Fokker Eindecker") {
    const std::filesystem::path models = RB_MODEL_DIR;
    REQUIRE(std::filesystem::exists(models / "FOKE3.rbm"));
    auto canvasOf = [&](const char* plane, bool detailed, bool trueColor, bool high, const std::filesystem::path& dir) {
        App a(game());
        a.modelDir = dir;
        a.detailedScenery = false; // only the airplanes count here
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
        INFO("high " << high);
        const auto fresh = canvasOf("Fokker Eindecker", true, true, high, models);
        CHECK(differ(fresh, canvasOf("Fokker Eindecker", true, true, high, {})) > (high ? 20000 : 1200));
        CHECK(differ(fresh, canvasOf("Fokker Eindecker", true, false, high, models)) == 0); // color numbers as with 256 colors
        CHECK(differ(canvasOf("Fokker Eindecker", false, true, high, models), canvasOf("Fokker Eindecker", false, true, high, {})) == 0);
    }
    // Other airplanes and a folder without models: unchanged.
    CHECK(differ(canvasOf("Albatros D. III", true, true, false, models), canvasOf("Albatros D. III", true, true, false, {})) == 0);
    CHECK(differ(canvasOf("Fokker Eindecker", true, true, false, models / "empty"), canvasOf("Fokker Eindecker", true, true, false, {})) == 0);
    // Udet's Eindecker with stripe: its own livery, therefore without texture.
    const auto aces = parseAces(game().load("ACE.DAT"), game().load("APLANE.DAT"));
    for (std::size_t i = 0; i < aces.size(); ++i) {
        INFO("Ass " << i);
        auto ace = [&](const std::filesystem::path& dir) {
            App a(game());
            a.modelDir = dir;
            a.detailedScenery = false; // only the airplane counts here
            a.push(makeAceViewer(a, i));
            a.applyChanges();
            return shot(a);
        };
        CHECK(ace(models) == ace({}));
    }
}

// Cockpit view (our addition): button COCKPIT or C key, only for the textured model with an eye point.
TEST_CASE("Cockpit view of the Fokker Eindecker: open, look around, back") {
    App a(game());
    a.modelDir = RB_MODEL_DIR;
    a.push(makeAirplaneViewer(a, "Fokker Eindecker"));
    a.applyChanges();
    const auto outside = shot(a);
    REQUIRE(a.depth() == 1);
    click(a, 284, 167); // COCKPIT below ROTATE
    REQUIRE(a.depth() == 2);
    CHECK_FALSE(a.animating());
    Canvas c;
    a.draw(c);
    REQUIRE(c.fb.width == 320);
    REQUIRE(c.rgb.size() == c.fb.px.size());
    const auto front = shot(a);
    CHECK(front != outside);
    // color numbers in true color as with 256 colors; high resolution 1280x800.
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

    // Looking around: keys, dragging with the mouse, wheel; Home restores the initial view.
    a.input(key(Key::Left));
    const auto left = shot(a);
    CHECK(left != front);
    a.input(key(Key::Right));
    CHECK(shot(a) == front);
    Input drag = mouse(Input::MouseMove, 100, 100);
    drag.dx = 30;
    drag.dy = 10;
    a.input(drag); // without a button only the mouse pointer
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
    // Limits: no somersault, zoom limited, an image in every extreme position.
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

    // Esc, C and right click lead back to the unchanged outside view.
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

    // Without a cockpit neither button nor key: other airplanes, original models, missing model file.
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

// Viewing direction and position: horizon, sides and dials lie where they belong.
TEST_CASE("Cockpit view: camera") {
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
    outside.restOnTail = false; // level: viewing angle in the airplane = angle against the horizon
    const auto ahead = cockpitView(t, original, {0, 0, 160}, outside, land);
    CHECK(horizonRow(ahead) == doctest::Approx(100));
    CHECK(ahead.heading == doctest::Approx(0));
    CHECK(land.yaw == doctest::Approx(0.5 - 0.8)); // direction of the nose
    CHECK(land.eyeZ > 100); // eye height about 2 m, 64 units per meter
    CHECK(land.eyeZ < 160);
    CHECK(std::hypot(land.eyeX - (100 + 600 * std::cos(0.5)), land.eyeY - (50 + 600 * std::sin(0.5))) ==
          doctest::Approx(std::abs(t.eye->y)));
    const auto down = cockpitView(t, original, {0.4, -0.3, 160}, outside, land);
    CHECK(down.pitch == doctest::Approx(0.3));
    CHECK(down.heading == doctest::Approx(-0.4));
    CHECK(land.yaw == doctest::Approx(0.5 - 0.8 + 0.4)); // to the left = counterclockwise
    outside.restOnTail = true; // on the tail skid: nose up, the horizon moves down
    CHECK(horizonRow(cockpitView(t, original, {0, 0, 160}, outside, land)) > 105);
    // Compass: when looking to the right the head moves 20 cm along and gets higher.
    const auto lean = cockpitView(t, original, {-1.6, 0, 160}, outside, land);
    CHECK((lean.eye->x - t.eye->x) / t.unitsPerMeter == doctest::Approx(0.2));
    CHECK((lean.eye->z - t.eye->z) / t.unitsPerMeter == doctest::Approx(0.1));

    // Split across several threads the same image results.
    const Palette pal = parsePalette(game().load("FIGHTER.PAL"));
    const ColorMatch match(pal);
    const auto objects = parseModelCollection(game().load("PTPLANE.TBL"));
    const auto world = parseWorld(game().load("PTPLANE.WLD"));
    o.objects = &objects;
    o.world = &world;
    for (const double yaw : {0.0, -1.2, 2.0}) {
        INFO("View " << yaw);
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
        CHECK(std::count(a.px.begin(), a.px.end(), 0) < 640 * 300); // not empty
    }
    t.eye.reset();
    CHECK_THROWS_AS(cockpitView(t, original, {}, outside, land), FormatError);
}

// Our decision: fitted to the length of the game model and not distorted.
TEST_CASE("Textured Eindecker: length and position as in the original, pivots on the axis") {
    const Model original = loadModel(game(), "FOKE3").model;
    const RbmModel rbm = parseRbm(readFile(std::filesystem::path(RB_MODEL_DIR) / "FOKE3.rbm"));
    const TexturedMesh t = fitToOriginal(rbm, original);
    auto range = [&](double Vec3::*c) {
        const auto [a, b] = std::minmax_element(t.pos.begin(), t.pos.end(), [&](auto& p, auto& q) { return p.*c < q.*c; });
        return std::pair{(*a).*c, (*b).*c};
    };
    CHECK(range(&Vec3::y).first == doctest::Approx(-388));  // trailing edge of the rudder
    CHECK(range(&Vec3::y).second == doctest::Approx(73));   // propeller
    CHECK(range(&Vec3::z).first == doctest::Approx(-84));   // wheels
    CHECK(range(&Vec3::x).second - range(&Vec3::x).first == doctest::Approx(9.849 * t.unitsPerMeter).epsilon(0.001));
    CHECK(range(&Vec3::x).second == doctest::Approx(-range(&Vec3::x).first).epsilon(0.001));
    int found = 0;
    for (const auto& p : rbm.parts)
        if (p.name == "Propeller" || p.name == "Engine" || p.name == "Vertical_tail" || p.name == "Tailplane") {
            ++found;
            CHECK(std::abs(p.pivot[0]) < 1e-4f);
        }
    CHECK(found == 4);
    // All faces point outward: the normals of the corners match the winding.
    std::size_t inward = 0;
    for (std::size_t i = 0; i < t.index.size(); i += 3) {
        const Vec3 a = t.pos[t.index[i]], n = cross(t.pos[t.index[i + 1]] - a, t.pos[t.index[i + 2]] - a);
        inward += dot(n, t.nrm[t.index[i]] + t.nrm[t.index[i + 1]] + t.nrm[t.index[i + 2]]) < 0;
    }
    CHECK(inward * 100 < t.index.size() / 3); // at most 1 % (narrow triangles at roundings)
}

// Deliberate change from the original: darker sky through the palette. The color numbers stay those of the original,
// GRAPHICS OPTIONS switches to its sky colors and stays set for the session.
TEST_CASE("VIEW AIRPLANES: darker sky, GRAPHICS OPTIONS shows that of the original") {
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
            CHECK(dark.pal[i].b > dark.pal[i].r); // blue
            if (i > 48) CHECK(lum(dark.pal[i]) > lum(dark.pal[i - 1])); // brighter toward the horizon
        } else
            CHECK(dark.pal[i] == original[i]);
    }
    toggleGraphics(a, 3);
    Canvas orig;
    a.draw(orig);
    CHECK(orig.pal == original);
    CHECK(orig.fb.px == dark.fb.px); // same color numbers
    CHECK(a.originalSky);
}

// Frame of VIEW AIRPLANES against ps_004 (Spad 7), ps_005 (Nieuport 11) and the Fokker Eindecker. The scene is only
// approximated; compared are the title bar with the sky below it and the lower bar without our changed text field with
// ROTATE (x from 60, rows 141..175) and without the label BACK.
TEST_CASE("VIEW AIRPLANES: frame matches the screenshots pixel by pixel") {
    struct Ref {
        const char* file;
        const char* plane;
        int mx, my, skyRows;
    };
    // ps_014: NEXT held down; the original then looks like a button below the mouse pointer does here. ps_008: mouse
    // pointer on the right arrow.
    for (const Ref r : {Ref{"ps_004.png", "Spad 7", 309, 130, 56}, Ref{"ps_005.png", "Nieuport 11", 5, 149, 50},
                        Ref{"ps_008.png", "Fokker Eindecker", 43, 159, 50},
                        Ref{"ps_014.png", "Fokker Eindecker", 179, 187, 50}}) {
        const auto file = std::filesystem::path(RB_REFERENCE_DIR) / r.file;
        if (!std::filesystem::exists(file)) {
            MESSAGE("Skipped, missing: " << file.string());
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

// GRAPHICS OPTIONS (our addition): the G key opens the menu on every screen. Every row has a button group ON | OFF like
// the "Radio Button Group" of Salesforce, a selected ON is green; the name button toggles, the top row switches all.
// CONTINUE, Esc, right click and G close it.
TEST_CASE("GRAPHICS OPTIONS: G key everywhere, button groups ON | OFF, main switch, closing") {
    App a(game());
    a.push(makeMainMenu(a));
    a.applyChanges();
    a.input(mouse(Input::MouseMove, 100.5, 60.5));
    const Bytes menu = shot(a);
    auto settings = [&] {
        return std::tuple{a.airplaneHighRes, a.trueColor, !a.originalSky, a.detailedModels, a.detailedScenery};
    };
    // Area of the button ON to the left of the text: green (palette of the menu) if ON is selected.
    auto radioOn = [&](int option) {
        Canvas c;
        a.draw(c);
        const Rgb q = c.pal[c.fb.px[c.fb.index(123, kGraphicsRow[option] - 4)]];
        return q.g > q.r + 40 && q.g > q.b + 40;
    };
    auto offChosen = [&](int option) { // OFF selected: pressed in, dark copper
        Canvas c;
        a.draw(c);
        return c.fb.px[c.fb.index(145, kGraphicsRow[option] - 4)] == 237;
    };

    a.input(key(Key::Char, 'G'));
    const Bytes opened = shot(a);
    CHECK(opened != menu);
    // Default: everything enhanced except the resolution, so the main switch is off.
    CHECK(settings() == std::tuple{false, true, true, true, true});
    CHECK_FALSE(radioOn(0));
    CHECK_FALSE(offChosen(0)); // mixed: nothing is selected in the top row
    CHECK_FALSE(radioOn(1));
    CHECK(offChosen(1));
    for (int i = 2; i < 6; ++i) {
        CHECK(radioOn(i));
        CHECK_FALSE(offChosen(i));
    }
    // Main switch: not all on -> all on, then all off.
    click(a, 76.5, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{true, true, true, true, true});
    for (int i = 0; i < 6; ++i) CHECK(radioOn(i));
    click(a, 76.5, kGraphicsRow[0] + 0.5);
    CHECK(settings() == std::tuple{false, false, false, false, false});
    for (int i = 0; i < 6; ++i) CHECK_FALSE(radioOn(i));
    // Individual switches; if all five are on, so is the main switch.
    for (int i = 1; i < 6; ++i) {
        CHECK_FALSE(radioOn(0));
        click(a, 76.5, kGraphicsRow[i] + 0.5);
        CHECK(radioOn(i));
    }
    CHECK(radioOn(0));
    CHECK(settings() == std::tuple{true, true, true, true, true});
    // ON and OFF set instead of toggling; the top row sets all.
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
    // Triggered only by releasing on the same button, also between ON and OFF.
    a.input(mouse(Input::MouseDown, kOnX, kGraphicsRow[1] + 0.5));
    a.input(mouse(Input::MouseUp, kOffX, kGraphicsRow[1] + 0.5));
    CHECK(settings() == std::tuple{true, true, true, true, true});
    a.input(mouse(Input::MouseDown, 76.5, kGraphicsRow[1] + 0.5));
    a.input(mouse(Input::MouseUp, 76.5, kGraphicsRow[2] + 0.5));
    CHECK(settings() == std::tuple{true, true, true, true, true});
    // Keyboard: arrows cycle (the mouse pointer jumps along), Enter toggles.
    a.input(mouse(Input::MouseLeave, 0, 0));
    a.input(key(Key::Down));
    a.input(key(Key::Down));
    a.input(key(Key::Enter));
    CHECK_FALSE(a.airplaneHighRes);
    a.input(key(Key::Left)); // left ON, right OFF
    CHECK(a.airplaneHighRes);
    a.input(key(Key::Right));
    a.input(key(Key::Right));
    CHECK_FALSE(a.airplaneHighRes);
    a.input(key(Key::Up));
    a.input(key(Key::Up)); // from the first to CONTINUE
    a.input(key(Key::Enter));
    CHECK(shot(a) != opened);
    a.input(mouse(Input::MouseMove, 100.5, 60.5));
    CHECK(shot(a) == menu); // the main menu again
    // Esc, right click and G close; the settings stay.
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

    // From VIEW AIRPLANES: after CONTINUE the viewer shows the new setting, the mouse pointer stands where the mouse
    // is.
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

TEST_CASE("Image viewer pages through all 60 images") {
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

TEST_CASE("Airplane viewer: all models, color a zone, resolution") {
    App a(game());
    a.push(makeModelViewer(a, "FOKDR1"));
    a.applyChanges();
    const auto before = shot(a);
    CHECK(before.size() == 1280u * 800u);
    a.input(key(Key::Char, '1'));
    a.input(mouse(Input::MouseDown, 65, 25)); // color 0 in the selection
    a.input(key(Key::Escape));                // closes only the selection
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

TEST_CASE("Output into the game folder is refused") {
    const auto& g = game();
    CHECK(isInside(g.folder() / "x" / "y.png", g.folder()));
    CHECK(isInside(g.folder(), g.folder()));
    CHECK_FALSE(isInside(std::filesystem::temp_directory_path() / "y.png", g.folder()));
    const auto target = g.folder() / "forbidden";
    const auto u8 = target.u8string();
    CHECK_THROWS_AS(runCommand({"--export-images", std::string(u8.begin(), u8.end())}, g, [](const std::string&) {}), FormatError);
    CHECK_FALSE(std::filesystem::exists(target));
}

// GRAPHICS OPTIONS survives a restart (our addition): every change writes graphics.ini, it is read at the start.
// Missing or broken entries give the defaults.
TEST_CASE("GRAPHICS OPTIONS: settings are saved and read again") {
    const auto dir = std::filesystem::temp_directory_path() / "rb_graphics_test";
    std::filesystem::create_directories(dir);
    const auto file = dir / "graphics.ini";
    std::filesystem::remove(file);
    const GraphicsSettings def = loadGraphics(file); // missing: defaults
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
        toggleGraphics(a, 1); // high resolution on
        toggleGraphics(a, 4); // refined models off
        toggleGraphics(a, 5); // refined scenery off
        CHECK(a.airplaneHighRes);
        CHECK_FALSE(a.detailedModels);
    }
    REQUIRE(std::filesystem::exists(file));
    CHECK_FALSE(std::filesystem::exists(dir / "graphics.ini.new"));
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
        f << "\xEF\xBB\xBF# Comment\nhigh_resolution = 1\nTRUE_COLOR=yes\nDETAILED_MODELS\nORIGINAL_SKY=1\n";
    }
    const GraphicsSettings k = loadGraphics(file);
    CHECK(k.highRes);
    CHECK(k.trueColor); // "yes" is not valid: default
    CHECK(k.detailedModels);
    CHECK(k.originalSky);
    // File and keys of earlier versions, only as long as there is no graphics.ini.
    std::ofstream(dir / "grafik.ini", std::ios::binary) << "HOHE_AUFLOESUNG=1\r\nECHTFARBEN=0\r\nVERFEINERTE_MODELLE=0\r\n";
    CHECK(loadGraphics(file).trueColor); // graphics.ini takes precedence
    std::filesystem::remove(file);
    const GraphicsSettings old = loadGraphics(file);
    CHECK(old.highRes);
    CHECK_FALSE(old.trueColor);
    CHECK_FALSE(old.detailedModels);
    CHECK(old.detailedScenery);
    std::filesystem::remove_all(dir);
}

// Our wooden hangar (Blender) for object 5 of the landscape: outline, door and side as in the original.
TEST_CASE("Landscape: wooden hangar has the dimensions of the original (object 5 in PTPLANE)") {
    const auto objects = parseModelCollection(game().load("PTPLANE.TBL"));
    int ox = 0, oy = 0, oz = 0; // extent of the drawn faces, symmetric around the origin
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
        CHECK(t.index.size() / 3 <= 3000); // limit for the frame time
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
        const auto [w0, w1] = box("Walls");
        CHECK(w1.x == doctest::Approx(ox).epsilon(0.001));
        CHECK(-w0.x == doctest::Approx(ox).epsilon(0.001));
        CHECK(w1.y == doctest::Approx(oy).epsilon(0.001));
        CHECK(-w0.y == doctest::Approx(oy).epsilon(0.001));
        CHECK(w0.z == doctest::Approx(0));
        CHECK(std::abs(box("Roof").second.z - oz) < 3); // barge boards stick out by 2 units
        // Door in the original at x -1344..660 on the side +y; when open, the leaves stand next to it in front of the
        // wall.
        const auto [d0, d1] = box("Door_");
        CHECK(d0.y > oy);
        CHECK(d0.x == doctest::Approx(660).epsilon(0.001));
        CHECK(d1.x < ox);
    }
}

// Our tent hangar (Blender) for object 6 of the landscape, German side only: footprint and opening as in the original,
// roof deliberately higher.
TEST_CASE("Landscape: tent hangar has the footprint of the original (object 6 in PTPLANE)") {
    const auto objects = parseModelCollection(game().load("PTPLANE.TBL"));
    int ox = 0, oy = 0, oz = 0, front = 0; // extent of the German tent (group 0); front = x of the opening
    for (const Part& part : objects.at(6).details.back().parts)
        for (const Face& f : part.faces) {
            if (f.group != 0) continue;
            for (auto i : f.indices) {
                ox = std::max(ox, std::abs(int(part.points[i].x)));
                oy = std::max(oy, std::abs(int(part.points[i].y)));
                oz = std::max(oz, int(part.points[i].z));
            }
            if (f.color1 == 64) front = part.points[f.indices[0]].x; // dark opening
        }
    CHECK(ox == 498);
    CHECK(oy == 460);
    CHECK(oz == 280);
    CHECK(front == -498);
    CHECK_FALSE(std::filesystem::exists(std::filesystem::path(RB_MODEL_DIR) / "PTPLANE-6-1.rbm")); // Allied: original
    const RbmModel rbm = parseRbm(readFile(std::filesystem::path(RB_MODEL_DIR) / "PTPLANE-6-0.rbm"));
    const TexturedMesh t = sceneryMesh(rbm);
    REQUIRE(t.pos.size() == t.light.size());
    CHECK(t.index.size() / 3 <= 3000); // limit for the frame time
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
    const auto [c0, c1] = box("Canvas");
    CHECK(-c0.x == doctest::Approx(ox).epsilon(0.002));
    CHECK(c1.x == doctest::Approx(ox).epsilon(0.002));
    CHECK(-c0.y == doctest::Approx(oy).epsilon(0.002));
    CHECK(c1.y == doctest::Approx(oy).epsilon(0.002));
    CHECK(std::abs(c0.z) < 0.5); // the inner side of the leaning walls reaches 2.5 mm below the ground
    CHECK(c1.z > oz + 100); // steep roof: ridge 6.62 m instead of 4.38 m
    const auto [g0, g1] = box("Curtains"); // gathered curtains stand in front of the opening
    CHECK(g1.x < front);
    // inside darker than outside: the corners of the canvas get their share of open sky
    float darkest = 1, brightest = 0;
    for (float l : t.light) darkest = std::min(darkest, l), brightest = std::max(brightest, l);
    CHECK(darkest < 0.6f);
    CHECK(brightest > 0.95f);
}

// Our watch tower (Blender) for object 10 of the landscape, one file for both sides: legs, cabin and top as in the
// original. Object 10 has scale 1, our model is in world units already.
TEST_CASE("Landscape: watch tower has the dimensions of the original (object 10 in PTPLANE)") {
    const auto objects = parseModelCollection(game().load("PTPLANE.TBL"));
    const Model& m = objects.at(10);
    const int s = 1 << m.shift;
    CHECK(s == 2);
    int x0 = 0, x1 = 0, top = 0, c0 = 1 << 20, c1 = -(1 << 20), floor = 1 << 20; // c: cabin (faces, not lines)
    for (const Part& part : m.details.back().parts)
        for (const Face& f : part.faces)
            for (auto i : f.indices) {
                const auto& p = part.points[i];
                x0 = std::min(x0, int(p.x));
                x1 = std::max(x1, int(p.x));
                top = std::max(top, int(p.z));
                if (f.indices.size() < 3) continue;
                c0 = std::min(c0, int(p.x));
                c1 = std::max(c1, int(p.x));
                floor = std::min(floor, int(p.z));
            }
    CHECK(x0 == -140);
    CHECK(x1 == 120);
    CHECK(top == 420);
    CHECK(c0 == -80);
    CHECK(c1 == 60);
    CHECK(floor == 300);
    const auto dir = std::filesystem::path(RB_MODEL_DIR);
    CHECK_FALSE(std::filesystem::exists(dir / "PTPLANE-10-0.rbm")); // the same file for both sides
    CHECK_FALSE(std::filesystem::exists(dir / "PTPLANE-10-1.rbm"));
    const RbmModel rbm = parseRbm(readFile(dir / "PTPLANE-10.rbm"));
    const TexturedMesh t = sceneryMesh(rbm);
    REQUIRE(t.pos.size() == t.light.size());
    CHECK(t.index.size() / 3 <= 3000); // limit for the frame time
    auto box = [&](std::string_view part) {
        Vec3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
        for (const auto& g : rbm.groups)
            for (std::size_t i = g.first; rbm.parts[g.part].name == part && i < g.first + g.count; ++i) {
                const Vec3 p = t.pos[t.index[i]];
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
            }
        return std::pair{lo, hi};
    };
    const auto [w0, w1] = box("Cabin"); // with the window sills, 3.8 units outside
    for (double v : {w0.x, w0.y}) CHECK(std::abs(v - c0 * s) < 5);
    for (double v : {w1.x, w1.y}) CHECK(std::abs(v - c1 * s) < 5);
    CHECK(w0.z < floor * s); // the box of the cabin covers the beams below the floor
    CHECK(w0.z > floor * s - 20);
    CHECK(box("Roof").second.z == doctest::Approx(top * s).epsilon(0.001));
    const auto [f0, f1] = box("Frame"); // legs from the corners of the original, frames stick out a little
    for (double v : {f0.x, f0.y}) CHECK(std::abs(v - x0 * s) < 30);
    for (double v : {f1.x, f1.y}) CHECK(std::abs(v - x1 * s) < 30);
    CHECK(f0.z < 0);
}

// One file for both sides: the tower is ours on the German and on the Allied side; legs and braces stay visible as
// lines from afar.
TEST_CASE("VIEW AIRPLANES: the watch tower is ours on both sides") {
    auto canvasOf = [](const char* plane, bool scenery) {
        App a(game());
        a.modelDir = RB_MODEL_DIR;
        a.detailedScenery = scenery;
        a.airplaneCamera.heading = 150 * 3.14159265358979323846 / 180; // tower to the left of the airplane
        a.push(makeAirplaneViewer(a, plane));
        a.applyChanges();
        Canvas c;
        a.draw(c);
        return c;
    };
    for (const char* plane : {"Albatros D. III", "Spad 7"}) {
        INFO(plane);
        const Canvas on = canvasOf(plane, true), off = canvasOf(plane, false);
        int tower = 0, frame = 0;
        for (int y = 62; y < 84; ++y)
            for (int x = 80; x < 105; ++x) {
                const auto i = on.fb.index(x, y);
                tower += on.fb.px[i] != off.fb.px[i];
                const std::uint32_t c = on.rgb[i];
                // dark timber between the cabin and the horizon (sky and ground are brighter)
                frame += y >= 71 && y < 78 && ((c >> 16) & 255) < 110 && ((c >> 8) & 255) < 110 && (c & 255) < 110;
            }
        CHECK(tower > 100);
        CHECK(frame > 50); // without the lines about 30: the legs fall apart into dots
    }
}

// Our flagpole (Blender) for object 8 of the landscape, one file per side: pole, flag at the pole and fly as in the
// original; a mound instead of the pyramid.
TEST_CASE("Landscape: flagpole has the dimensions of the original (object 8 in PTPLANE)") {
    const auto objects = parseModelCollection(game().load("PTPLANE.TBL"));
    const Model& m = objects.at(8);
    CHECK(m.shift == 0);
    int top = 0, fly = 0, base = 0, apex = 0; // pole and flag; pyramid (faces of three corners with color 133)
    for (const Part& part : m.details.back().parts)
        for (const Face& f : part.faces)
            for (auto i : f.indices) {
                const auto& p = part.points[i];
                top = std::max(top, int(p.z));
                fly = std::max(fly, int(p.x));
                if (f.color1 != 133) continue;
                base = std::max(base, std::abs(int(p.x)));
                apex = std::max(apex, int(p.z));
            }
    CHECK(top == 750);
    CHECK(fly == 160);
    CHECK(base == 100);
    CHECK(apex == 200);
    const auto dir = std::filesystem::path(RB_MODEL_DIR);
    CHECK_FALSE(std::filesystem::exists(dir / "PTPLANE-8.rbm")); // different flags: one file per side
    for (int side : {0, 1}) {
        INFO("side " << side);
        const RbmModel rbm = parseRbm(readFile(dir / ("PTPLANE-8-" + std::to_string(side) + ".rbm")));
        const TexturedMesh t = sceneryMesh(rbm);
        REQUIRE(t.pos.size() == t.light.size());
        CHECK(t.index.size() / 3 <= 3000); // limit for the frame time
        auto points = [&](std::string_view part) {
            std::vector<Vec3> v;
            for (const auto& g : rbm.groups)
                for (std::size_t i = g.first; rbm.parts[g.part].name == part && i < g.first + g.count; ++i)
                    v.push_back(t.pos[t.index[i]]);
            return v;
        };
        auto box = [&](std::string_view part) {
            Vec3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
            for (const Vec3& p : points(part)) {
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
            }
            return std::pair{lo, hi};
        };
        const auto [p0, p1] = box("Pole"); // with the ball on top, 0.13 m above the pole of the original
        CHECK(p1.z > top);
        CHECK(p1.z < top + 11);
        for (double v : {p0.x, p0.y, p1.x, p1.y}) CHECK(std::abs(v) < 20); // the collar at the foot
        const auto [f0, f1] = box("Flag"); // just below the ball, flies toward +x like the original
        CHECK(f1.z < top);
        CHECK(f1.z > top - 10);
        CHECK(f0.x > 0);
        CHECK(std::abs(f1.x - fly) < 20); // squarer in the original (3:4), ours 2:3 and 3:5
        double h0 = 1e9, h1 = -1e9; // height at the pole: German as in the original
        for (const Vec3& p : points("Flag"))
            if (p.x < f0.x + 1) h0 = std::min(h0, p.z), h1 = std::max(h1, p.z);
        CHECK(h1 - h0 == doctest::Approx(side == 0 ? 120 : 108).epsilon(0.01));
        const auto [m0, m1] = box("Mound"); // a little wider and lower than the pyramid
        CHECK(std::abs(m1.x - base) < 10);
        CHECK(std::abs(-m0.y - base) < 10);
        CHECK(m1.z < apex);
        CHECK(m0.z == doctest::Approx(0));
    }
}

// One file per side: black, white and red on the German side, the Union Jack on the Allied side.
TEST_CASE("VIEW AIRPLANES: the flag is ours on both sides") {
    auto canvasOf = [](const char* plane, bool scenery) {
        App a(game());
        a.modelDir = RB_MODEL_DIR;
        a.detailedScenery = scenery;
        a.airplaneCamera.heading = 270 * 3.14159265358979323846 / 180; // flag to the right of the airplane
        a.push(makeAirplaneViewer(a, plane));
        a.applyChanges();
        Canvas c;
        a.draw(c);
        return c;
    };
    for (const char* plane : {"Albatros D. III", "Spad 7"}) {
        INFO(plane);
        const bool german = plane[0] == 'A';
        const Canvas on = canvasOf(plane, true), off = canvasOf(plane, false);
        int flag = 0, red = 0, dark = 0, blue = 0;
        for (int y = 52; y < 86; ++y)
            for (int x = 262; x < 288; ++x) {
                const auto i = on.fb.index(x, y);
                flag += on.fb.px[i] != off.fb.px[i];
                const int r = (on.rgb[i] >> 16) & 255, g = (on.rgb[i] >> 8) & 255, b = on.rgb[i] & 255;
                red += r > 110 && g < 80 && b < 80;
                dark += r < 70 && g < 70 && b < 70;
                blue += b > r + 25 && b > g + 10 && r < 100;
            }
        CHECK(flag > 50);
        CHECK(red > 6);
        if (german) CHECK(dark > 4);
        else CHECK(blue > 3);
    }
}

TEST_CASE("VIEW AIRPLANES: wooden hangar, GRAPHICS OPTIONS shows the scenery of the original") {
    auto canvasOf = [](const char* plane, bool scenery, bool trueColor, bool models) {
        App a(game());
        if (models) a.modelDir = RB_MODEL_DIR;
        a.detailedScenery = scenery;
        a.trueColor = trueColor;
        a.airplaneCamera.heading = 315 * 3.14159265358979323846 / 180; // hangar to the right of the airplane
        a.push(makeAirplaneViewer(a, plane));
        a.applyChanges();
        Canvas c;
        a.draw(c);
        return c;
    };
    for (const char* plane : {"Albatros D. III", "Spad 7"}) { // both sides, airplanes without RBM
        INFO(plane);
        const bool german = plane[0] == 'A';
        const Canvas on = canvasOf(plane, true, true, true), off = canvasOf(plane, false, true, true);
        CHECK(off.fb.px == canvasOf(plane, true, true, false).fb.px); // without files: original
        CHECK(off.rgb == canvasOf(plane, true, true, false).rgb);
        CHECK(on.fb.px == canvasOf(plane, true, false, true).fb.px); // 256 colors: the same color numbers
        int inside = 0, tents = 0, outside = 0;
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                const bool hangar = x >= 196 && x < 285 && y > 60 && y < 86;
                const bool tent = x >= 40 && x < 140 && y > 60 && y < 90; // the tent hangars (object 6) on the left
                const bool flag = x >= 155 && x < 170 && y > 55 && y < 80; // the Allied flag (object 8), far away
                if (flag) continue;
                (hangar ? inside : tent ? tents : outside) += on.fb.px[on.fb.index(x, y)] != off.fb.px[off.fb.index(x, y)];
            }
        CHECK(inside > 300);
        if (german) CHECK(tents > 300);
        else CHECK(tents == 0); // only the German tent is ours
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

// Engine, needles and stick (our addition): position of the moving parts on the real model.
TEST_CASE("Textured Eindecker: propeller, needles, compass card and all control surfaces move") {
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

    // Quarter turn clockwise as seen by the pilot: what was up is now on the right. Only the rotor turns.
    s.rotor = 3.14159265358979323846 / 2;
    t.setMotion(s);
    const double k = t.unitsPerMeter;
    const auto prop = part("Propeller");
    const auto top = *std::max_element(prop.begin(), prop.end(), [&](auto a, auto b) { return rest[a].z < rest[b].z; });
    const double axis = rest[top].z - t.pos[top].x; // height of the axis of rotation
    CHECK(t.pos[top].x > 0.5 * k);
    CHECK(t.pos[top].y == doctest::Approx(rest[top].y));
    CHECK(t.pos[top].z == doctest::Approx(axis - rest[top].x));
    CHECK(farthest("Engine") > 0.3 * k);
    for (const char* n : {"Fuselage", "Cowling", "Needle_Altimeter", "Needle_Gauge", "Compass_card", "Tailplane"}) CHECK(farthest(n) == 0);
    // The disc reaches the blade tip and is translucent at its edge.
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

    // Needles turn on the dial; the rest stands still.
    s = {};
    s.pressure = 0.5;
    t.setMotion(s);
    CHECK(farthest("Needle_Gauge") > 0.01 * k);
    CHECK(farthest("Needle_Altimeter") == 0);
    CHECK(farthest("Propeller") == 0);

    // Stick: wing, elevator and cables move along; the opposite direction goes the other way.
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
        CHECK(farthest("Wing_left") > 0.05 * k);
        CHECK(farthest("Stick") > 0.05 * k);
        CHECK(farthest("Tailplane") == 0);
        CHECK(wiresMoved() >= 4);
        s = {};
        s.elevator = d;
        t.setMotion(s);
        CHECK(farthest("Wing_left") == 0);
        CHECK(farthest("Stick") > 0.05 * k);
        // When pulled the trailing edge of the elevator goes up.
        const auto tail = part("Tailplane");
        const auto back = *std::min_element(tail.begin(), tail.end(), [&](auto a, auto b) { return rest[a].y < rest[b].y; });
        CHECK((t.pos[back].z - rest[back].z) * d > 0.05 * k);
        s = {};
        s.rudder = d;
        t.setMotion(s);
        CHECK(farthest("Wing_left") == 0);
        CHECK(farthest("Stick") == 0);
        CHECK(farthest("Tailplane") == 0);
        CHECK(wiresMoved() >= 2);
        // Right: trailing edge of the rudder to the right, right foot forward.
        const auto fin = part("Vertical_tail");
        const auto edge = *std::min_element(fin.begin(), fin.end(), [&](auto a, auto b) { return rest[a].y < rest[b].y; });
        CHECK((t.pos[edge].x - rest[edge].x) * d > 0.1 * k);
        const auto bar = part("Rudder_bar");
        const auto foot = *std::max_element(bar.begin(), bar.end(), [&](auto a, auto b) { return rest[a].x < rest[b].x; });
        CHECK((t.pos[foot].y - rest[foot].y) * d > 0.03 * k);
    }

    // Compass card: quarter turn clockwise from above, what was in front is on the right. In the warped wing it stays a
    // flat disc in its place.
    const auto rose = part("Compass_card");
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
    CHECK(farthest("Compass") == 0);
    CHECK(farthest("Needle_Altimeter") == 0);
    for (const double d : {1.0, -1.0}) {
        s = {};
        s.warp = d;
        t.setMotion(s);
        const auto level = t.pos;
        s.compass = 2.1;
        t.setMotion(s);
        const Vec3 m0 = middle(level), m1 = middle(t.pos);
        CHECK(std::sqrt(dot(m1 - m0, m1 - m0)) < 0.0005 * k);
        // Distance from the plane of the card at rest: at most its thickness of 2 mm, as when not turned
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

TEST_CASE("Joystick: curve, assignment of the devices, settings") {
    const JoystickSettings s;
    // Center: our test stick reports 961 of 32767 at rest.
    CHECK(stickCurve(961 / 32767.0, s) == 0);
    CHECK(stickCurve(-0.05, s) == 0);
    CHECK(stickCurve(0.051, s) < 0.002); // no jump at the edge of the dead zone
    CHECK(stickCurve(1, s) == 1);
    CHECK(stickCurve(-1, s) == -1);
    CHECK(stickCurve(0.25, s) == doctest::Approx(0.133).epsilon(0.02)); // moved slightly: small deflection
    double before = -1.1;
    for (int i = -100; i <= 100; ++i) { // continuous, odd, never falling
        const double v = stickCurve(i / 100.0, s);
        CHECK(v >= before);
        CHECK(v == -stickCurve(-i / 100.0, s));
        if (i > -100) CHECK(v - before < 0.025);
        before = v;
    }
    CHECK(stickCurve(0.5, {0, 0, false, false, false}) == doctest::Approx(0.5 / 0.99)); // straight

    const JoystickDevice ursa{0x4098, 0xBC2A, {0.5, -1, 0.3, 1, 1, 1}}; // mini stick does not count, slider: idle
    const JoystickDevice pedals{0x044F, 0xB679, {1, 1, -1}};           // toe brakes do not count
    const JoystickDevice other{1, 2, {-1, 1, 1, 1}};
    CHECK(readSticks({}, s) == StickState{});
    StickState r = readSticks(std::array{ursa}, s);
    CHECK(r == StickState{stickCurve(0.5, s), -1, stickCurve(0.3, s), 0.0});
    r = readSticks(std::array{pedals, other, ursa}, s); // pedals stronger than the twist grip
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
    JoystickSettings c = load("dead_zone = 10\r\ncurve=0\r\ninvert_yaw = 1\r\n");
    CHECK(c.deadZone == doctest::Approx(0.1));
    CHECK(c.curve == 0);
    CHECK(c.invertYaw);
    CHECK_FALSE(c.invertRoll);
    c = load("dead_zone = 51\ncurve = 4x\n"); // unusable: default
    CHECK(c.deadZone == s.deadZone);
    CHECK(c.curve == s.curve);
    c = load("totzone = 10\nseite_umkehren = 1\n"); // keys of earlier versions
    CHECK(c.deadZone == doctest::Approx(0.1));
    CHECK(c.invertYaw);
    std::filesystem::remove(dir / "redbaron.ini");
    std::filesystem::remove(dir);
}

TEST_CASE("Joystick: controls follow continuously, keys take precedence") {
    AircraftMotion m;
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    m.steer({-0.2, 0.1, 0.35});
    CHECK(m.moving());
    m.update(1 / 60.0);
    CHECK(m.state().warp < -0.05); // follows at once, but smoothly
    CHECK(m.state().warp > -0.2);
    run(0.4);
    CHECK(m.state().warp == -0.2); // stays at the small deflection
    CHECK(m.state().elevator == 0.1);
    CHECK(m.state().rudder == 0.35);
    CHECK_FALSE(m.moving());
    m.steer({-0.2004, 0.1, 0.35}); // noise moves nothing
    CHECK_FALSE(m.moving());
    m.control('D', true);
    run(1);
    CHECK(m.state().warp == 1);
    CHECK(m.state().elevator == 0.1);
    m.control('D', false);
    run(1);
    CHECK(m.state().warp == -0.2); // back to the position of the stick
    m.steer({});
    run(0.5);
    CHECK_FALSE(m.moving());
    CHECK(m.state() == MotionState{});
}

TEST_CASE("Engine: spinning up, running down, pressure, stick, rudder, compass card, sound") {
    AircraftMotion m;
    CHECK_FALSE(m.moving());
    CHECK(m.state() == MotionState{});
    m.toggleEngine();
    CHECK(m.moving());
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    run(0.05);
    CHECK(m.state().blur == 0); // separate blades first
    m.control('9', true);
    run(8);
    CHECK(m.speed() == doctest::Approx(125.66).epsilon(0.01));
    CHECK(m.state().blur == 1);
    CHECK(m.state().pressure == doctest::Approx(0.56).epsilon(0.05));
    CHECK(m.state().altitude < 0.005);
    CHECK(m.state().altitude >= 0);
    m.toggleEngine();
    run(2);
    CHECK(m.speed() > 0); // runs down
    run(40);
    CHECK(m.speed() == 0);
    CHECK(m.state().blur == 0);
    CHECK(m.state().pressure == 0);
    CHECK_FALSE(m.moving());
    // Stick: limited speed, full deflection, return after releasing.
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
    m.control('A', true); // both directions at once cancel each other out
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
    // Rudder: X right, Y left. Without the engine the compass card stays at rest.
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
    // With the engine running the start gives the card a nudge, and the rudder turns it: airplane to the right, card to
    // the left. After releasing it swings back.
    CHECK_FALSE(m.tone(false).running);
    m.toggleEngine();
    CHECK(m.throttle() == 0); // the full throttle from before no longer applies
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
    CHECK(m.tone(false).revs > 0.9); // audibly runs down
    run(40);
    CHECK_FALSE(m.moving());
    MotionState stopped;
    stopped.rotor = m.state().rotor; // the propeller stays where it runs out
    CHECK(m.state() == stopped);
}

TEST_CASE("Throttle: idle after the start, number keys of the original, throttle axis") {
    constexpr double rpm = 6.283185307179586 / 60;
    AircraftMotion m;
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    m.toggleEngine();
    run(12);
    CHECK(m.speed() / rpm == doctest::Approx(550).epsilon(0.001));
    CHECK(m.tone(true).running);
    CHECK(m.tone(true).revs < 0.001);
    CHECK(m.state().pressure == doctest::Approx(0.56).epsilon(0.05));
    // Keys 1 to 9 and 0: throttle according to RB.EXE; pitch 4000 + 11000 * (3/4 throttle) as in the original on the
    // ground.
    const std::pair<char, int> steps[] = {{'1', 0},   {'2', 43},  {'3', 86},  {'4', 128}, {'5', 160},
                                          {'6', 180}, {'7', 200}, {'8', 232}, {'9', 256}, {'0', 256}};
    for (const auto& [key, gas] : steps) {
        INFO(key);
        CHECK(m.control(key, true));
        CHECK(m.control(key, false)); // releasing changes nothing
        run(15);
        CHECK(m.throttle() == gas / 256.0);
        CHECK(m.speed() / rpm == doctest::Approx(550 + 650 * gas / 256.0).epsilon(0.001));
        CHECK(std::abs(EngineSound::bend(m.tone(false).revs) - (4000 + gas * 12 * 11000 / 4096)) < 8);
    }
    // Throttle axis: if it stands at full throttle at the start, the engine stays at idle until it moves.
    StickState s;
    s.throttle = 1;
    m.toggleEngine();
    m.toggleEngine();
    m.steer(s);
    CHECK(m.throttle() == 0);
    s.throttle = 0.99; // only trembles
    m.steer(s);
    CHECK(m.throttle() == 0);
    s.throttle = 0.9;
    m.steer(s);
    CHECK(m.throttle() == 0.9);
    s.throttle = 0.895; // afterwards the engine follows the throttle continuously
    m.steer(s);
    CHECK(m.throttle() == 0.895);
    m.control('3', true); // the key applies until the axis moves again
    m.steer(s);
    CHECK(m.throttle() == 86 / 256.0);
    s.throttle = 0.5;
    m.steer(s);
    CHECK(m.throttle() == 0.5);
    s.throttle.reset(); // unplugged: the throttle stays
    m.steer(s);
    CHECK(m.throttle() == 0.5);

    // The throttle of the URSA MINOR is the sixth axis; +1 = idle. The pedals have none.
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

TEST_CASE("Joystick: buttons for gun and blip") {
    JoystickDevice ursa{0x4098, 0xBC2A, {0, 0, 0, 0, 0, 1}, std::vector<bool>(128)};
    const JoystickDevice other{1, 2, {0, 0}, std::vector<bool>(128, true)};
    auto read = [&](const JoystickSettings& s = {}) { return readSticks(std::array{ursa, other}, s); }; // other does not count
    CHECK_FALSE(read().gun);
    CHECK_FALSE(read().blip);
    ursa.buttons[36] = true; // button 37
    CHECK(read().gun);
    CHECK_FALSE(read().blip);
    ursa.buttons[36] = false, ursa.buttons[38] = true; // button 39
    CHECK_FALSE(read().gun);
    CHECK(read().blip);
    JoystickSettings s;
    s.gunButton = 39, s.blipButton = 0; // 0 = none
    CHECK(read(s).gun);
    CHECK_FALSE(read(s).blip);
    s.gunButton = 129; // does not exist
    CHECK_FALSE(read(s).gun);
    CHECK_FALSE(readSticks(std::array{JoystickDevice{0x4098, 0xBC2A, {}, {}}}, {}).gun);

    const auto dir = std::filesystem::temp_directory_path() / "rb_button_test";
    std::filesystem::create_directories(dir);
    auto load = [&](const char* text) {
        std::ofstream(dir / "redbaron.ini", std::ios::binary) << text;
        return loadConfig(dir).joystick;
    };
    JoystickSettings c = load("dead_zone = 5\n");
    CHECK(c.gunButton == 37);
    CHECK(c.blipButton == 39);
    c = load("button_gun = 1\r\nbutton_blip = 0\r\n");
    CHECK(c.gunButton == 1);
    CHECK(c.blipButton == 0);
    c = load("button_gun = 129\nbutton_blip = x\n"); // unusable: default
    CHECK(c.gunButton == 37);
    CHECK(c.blipButton == 39);
    std::filesystem::remove(dir / "redbaron.ini");
    std::filesystem::remove(dir);
}

TEST_CASE("Blip: ignition cut, the engine recovers or stops") {
    AircraftMotion m;
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    StickState pressed;
    pressed.blip = true;
    m.steer(pressed); // no effect without the engine
    CHECK_FALSE(m.moving());
    m.toggleEngine(); // with the ignition cut it does not start
    run(0.1);
    CHECK_FALSE(m.engineOn());
    CHECK(m.speed() == 0);
    m.steer({});
    m.toggleEngine();
    m.control('9', true);
    run(10);
    const double full = m.speed();
    m.steer(pressed);
    CHECK(m.tone(false).cut); // silent at once
    run(1);
    CHECK(m.engineOn());
    CHECK(m.speed() < 0.6 * full);
    CHECK(m.speed() > 0.3 * full);
    m.steer({});
    CHECK_FALSE(m.tone(false).cut);
    CHECK(m.throttle() == 1);
    run(6);
    CHECK(m.speed() == doctest::Approx(full).epsilon(0.002)); // back at the selected throttle
    m.steer(pressed);
    run(5);
    CHECK(m.speed() == 0);
    CHECK_FALSE(m.engineOn());
    m.steer({});
    run(30);
    CHECK_FALSE(m.moving());
    // Switched off during the cut: stays silent after releasing.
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

TEST_CASE("Gun: rate of fire, muzzle flash") {
    AircraftMotion m;
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) m.update(1 / 60.0); };
    StickState fire;
    fire.gun = true;
    m.steer(fire);
    CHECK(m.moving()); // wakes up the image
    CHECK(m.shots() == 0);
    m.update(1 / 60.0);
    CHECK(m.shots() == 1); // without delay
    CHECK(m.state().flash == 1);
    CHECK(m.state().shot == 1);
    run(3);
    CHECK(m.shots() == 21); // 400 per minute
    CHECK(m.tone(false).shots == 21u);
    CHECK_FALSE(m.tone(false).running); // also fires with the engine stopped
    m.steer({});
    run(1);
    CHECK(m.shots() == 21);
    CHECK_FALSE(m.moving());
    CHECK(m.state() == MotionState{});
    // Space: even pressed and released between two frames it gives exactly one shot. Fast tapping does not fire faster.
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

TEST_CASE("Gun in VIEW AIRPLANES and in the cockpit") {
    App a(game());
    a.modelDir = RB_MODEL_DIR;
    a.push(makeAirplaneViewer(a, "Fokker Eindecker"));
    a.applyChanges();
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) a.update(1 / 60.0); };
    StickState fire;
    fire.gun = true;
    auto check = [&](auto press, auto release) { // the flash lights up, the same with and without true color, and goes
                                                 // out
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
        CHECK(shot(a) != first); // the next shot looks different
        CHECK(a.depth() == depth);
        CHECK(a.engineTone().shots.value() >= 2);
        release();
        run(1);
        CHECK_FALSE(a.animating());
        CHECK(shot(a) == still);
    };
    auto byStick = [&] { check([&] { a.steer(fire); }, [&] { a.steer({}); }); };
    a.airplaneCamera.heading = 2.9; // from the front, 320x200
    a.airplaneCamera.zoom = 3;
    byStick();
    auto up = key(Key::Space);
    up.type = Input::KeyUp;
    // The connected, resting stick does not stop the fire of the key.
    auto byKey = [&] { check([&] { a.input(key(Key::Space)), a.steer({}); }, [&] { a.input(up); }); };
    byKey();
    a.input(key(Key::Char, 'C'));
    REQUIRE(a.depth() == 2);
    byStick();
    byKey();
    // Space held in the cockpit, released outside: the fire ends.
    a.input(key(Key::Space));
    a.input(key(Key::Char, 'C'));
    a.applyChanges();
    REQUIRE(a.depth() == 1);
    CHECK(a.animating());
    a.input(up);
    run(1);
    CHECK_FALSE(a.animating());
    // Other airplanes have no moving parts yet.
    a.input(key(Key::PageDown));
    a.steer(fire);
    CHECK_FALSE(a.animating());
    CHECK_FALSE(a.engineTone().shots);
    a.input(key(Key::PageUp));
    // On the Eindecker space also fires when a button is selected; Enter triggers it.
    a.input(mouse(Input::MouseMove, 275, 184)); // BACK
    a.input(key(Key::Space));
    CHECK(a.depth() == 1);
    CHECK(a.animating());
    a.input(up);
    a.input(key(Key::Enter));
    CHECK_FALSE(a.running());
}

TEST_CASE("E key and control keys in VIEW AIRPLANES and in the cockpit") {
    App a(game());
    a.modelDir = RB_MODEL_DIR;
    a.push(makeAirplaneViewer(a, "Fokker Eindecker"));
    a.applyChanges();
    a.airplaneCamera.heading = 2.9; // from the front, the propeller is easy to see
    const auto still = shot(a);
    auto run = [&](double s) { for (int i = 0; i < std::lround(s * 60); ++i) a.update(1 / 60.0); };
    auto up = [](char ch) {
        Input i = key(Key::Char, ch);
        i.type = Input::KeyUp;
        return i;
    };
    // color numbers the same with and without true color, also in the translucent disc.
    auto sameColors = [&] {
        const auto color = shot(a);
        a.trueColor = false;
        CHECK(shot(a) == color);
        a.trueColor = true;
    };
    CHECK_FALSE(a.animating());
    // Controls in the outside view; A no longer rotates the camera, R does that.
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
    sameColors(); // transition
    run(4);
    CHECK(shot(a) != still);
    sameColors();
    // The engine keeps running in the cockpit, E switches it off there; after it ran down the image stands still.
    a.input(key(Key::Char, 'C'));
    REQUIRE(a.depth() == 2);
    CHECK(a.animating());
    CHECK(a.engineTone().running);
    CHECK_FALSE(a.engineTone().outside);
    a.input(key(Key::Char, 'G')); // everything stands still below the menu, also the sound
    CHECK_FALSE(a.engineTone().running);
    a.input(key(Key::Char, 'G'));
    a.input(mouse(Input::MouseLeave, 0, 0));
    CHECK(a.engineTone().running);
    sameColors();
    const auto before = shot(a);
    run(0.1);
    CHECK(shot(a) != before); // needles tremble
    a.input(key(Key::Char, 'E'));
    run(40);
    CHECK_FALSE(a.animating());
    // The stick follows the held key and springs back.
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
    // Released below a menu or after leaving: no key gets stuck.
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
    const auto pulled = shot(a); // S is still pressed and keeps working outside
    a.input(up('S'));
    CHECK(a.animating());
    run(1);
    CHECK_FALSE(a.animating());
    CHECK(shot(a) != pulled);

    // Paging stops the engine; other airplanes and the original models have none.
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

// Zoom of the outside view (our addition): all airplanes, magnification around the airplane.
TEST_CASE("Mouse wheel in VIEW AIRPLANES: magnify, limits, back") {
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
