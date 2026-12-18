// Hauptmenue und Untermenue FLY SINGLE MISSION nach den DOSBox-Screenshots in referenz/.
// Hintergrund (MAINMENU.SCR), Palette, Schriften und Zierteile (PARTS.BMP, ESNTL.BMP) kommen aus
// den Spieldaten. Lage und Farben von Tafel, Knoepfen und Leisten sind aus den Screenshots
// vermessen (ANNAHME, docs/OFFEN.md); test_ui.cpp vergleicht pixelgenau, wenn referenz/ da ist.
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <limits>

#include "app/ui.h"
#include "render/menustyle.h"

namespace rb {
namespace {

constexpr const char* kLater = "KOMMT IN EINER SPÄTEREN STUFE";

struct Button {
    Box box;
    std::string text;
    std::function<void(App&)> action; // leer = spaetere Stufe
};

struct Ornament {
    int part, x, y; // Bild in PARTS.BMP, linke obere Ecke
    bool mirror = false;
};

struct Layout {
    Box panel;
    std::string title;
    int titleX = 0, titleTop = 0;            // Text des Titelschilds bei (titleX, titleTop + 2)
    std::vector<std::array<int, 3>> grooves; // x0, x1, y
    std::vector<Ornament> ornaments;
    std::vector<Button> buttons;
    std::function<void(App&)> back; // Esc und rechte Maustaste; leer = nichts tun
};

class Menu : public Screen {
public:
    Menu(App& app, Layout layout)
        : layout_(std::move(layout)), font_(parseFont(app.data.load("FONT1.FNT"))), titleFont_(app.menuFont),
          background_(parseScr(app.data.load("MAINMENU.SCR"))), pal_(parsePalette(app.data.load("MAINMENU.PAL"))),
          parts_(parseBmp(app.data.load("PARTS.BMP"))) {
        if (background_.width != 320 || background_.height != 200)
            throw FormatError("MAINMENU.SCR: unerwartete Größe");
        for (const auto& o : layout_.ornaments)
            if (o.part < 0 || o.part >= static_cast<int>(parts_.size()))
                throw FormatError("PARTS.BMP: Bild " + std::to_string(o.part) + " fehlt");
        const auto essentials = parseBmp(app.data.load("ESNTL.BMP"));
        if (essentials.empty()) throw FormatError("ESNTL.BMP: kein Mauszeiger enthalten");
        cursor_ = essentials.front();
    }

    bool drawsCursor() const override { return true; }

    void input(const Input& in, App& app) override {
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            mouseX_ = static_cast<int>(std::floor(in.x));
            mouseY_ = static_cast<int>(std::floor(in.y));
            mouseSeen_ = true;
        }
        if (in.type == Input::MouseLeave) {
            mouseSeen_ = false;
            hot_ = -1;
            return;
        }
        if (message_) { // Hinweis mit beliebiger Taste oder Klick schliessen
            if (in.type == Input::KeyDown || in.type == Input::MouseDown) {
                message_ = false;
                pressed_ = -1; // das Loslassen dieses Klicks loest nichts aus
                pressedRight_ = false;
            }
            if (in.type != Input::MouseMove) return;
        }
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            // Bewusste Abweichung (Wunsch des Nutzers): Das Original hebt beim Darueberfahren nichts hervor.
            hot_ = buttonAt(mouseX_, mouseY_);
            // Wie im Original loest erst das Loslassen aus. ANNAHME: nur, wenn auf demselben Knopf
            // gedrueckt und losgelassen wurde.
            if (in.type == Input::MouseDown && in.button == 1) pressed_ = hot_;
            if (in.type == Input::MouseDown && in.button == 3) pressedRight_ = true;
            if (in.type == Input::MouseUp && in.button == 1) {
                const bool same = pressed_ >= 0 && pressed_ == hot_;
                pressed_ = -1;
                if (same) choose(app);
            }
            if (in.type == Input::MouseUp && in.button == 3 && pressedRight_) {
                pressedRight_ = false;
                if (layout_.back) layout_.back(app);
            }
        } else if (in.type == Input::KeyDown) {
            switch (in.key) {
            case Key::Up: move(0, -1); break;
            case Key::Down: move(0, 1); break;
            case Key::Left: move(-1, 0); break;
            case Key::Right: move(1, 0); break;
            case Key::Enter:
            case Key::Space:
                if (hot_ >= 0) choose(app);
                break;
            case Key::Escape: // eine Ebene zurueck, im Hauptmenue nichts (docs/OFFEN.md)
                if (layout_.back) layout_.back(app);
                break;
            case Key::F2: app.push(makeImageViewer(app)); break;
            default: break;
            }
        }
    }

    void draw(Canvas& c) override {
        c.pal = pal_;
        auto& fb = c.fb;
        fb.resize(320, 200);
        fb.blit(background_, 0, 0);
        drawPanel(fb, layout_.panel);
        for (int i = 0; i < static_cast<int>(layout_.buttons.size()); ++i) {
            const auto& b = layout_.buttons[static_cast<std::size_t>(i)];
            drawButton(fb, font_, b.box, b.text, i == hot_ && !message_);
        }
        drawTitlePlate(fb, titleFont_, layout_.title, layout_.titleX, layout_.titleTop);
        for (const auto& g : layout_.grooves) drawGroove(fb, g[0], g[1], g[2]);
        for (const auto& o : layout_.ornaments)
            drawSprite(fb, parts_[static_cast<std::size_t>(o.part)], o.x, o.y, o.mirror);
        if (message_) drawMessage(fb);
        if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
    }

private:
    int buttonAt(int x, int y) const {
        for (int i = 0; i < static_cast<int>(layout_.buttons.size()); ++i)
            if (layout_.buttons[static_cast<std::size_t>(i)].box.contains(x, y)) return i;
        return -1;
    }

    // Pfeiltasten waehlen den Knopf, Enter und Leertaste loesen aus wie ein Linksklick (Angabe des
    // Nutzers zum Original). ANNAHME: Welcher Knopf in welcher Richtung folgt und dass ohne Auswahl
    // die erste Pfeiltaste den ersten Knopf waehlt, ist nicht belegt.
    void move(int dx, int dy) {
        if (layout_.buttons.empty()) return;
        if (hot_ < 0) {
            hot_ = 0;
            return;
        }
        const Box& from = layout_.buttons[static_cast<std::size_t>(hot_)].box;
        int best = -1;
        long bestCost = std::numeric_limits<long>::max();
        for (int i = 0; i < static_cast<int>(layout_.buttons.size()); ++i) {
            const Box& to = layout_.buttons[static_cast<std::size_t>(i)].box;
            const long ddx = (to.x0 + to.x1) - (from.x0 + from.x1), ddy = (to.y0 + to.y1) - (from.y0 + from.y1);
            const long along = dx != 0 ? ddx * dx : ddy * dy, across = dx != 0 ? ddy : ddx;
            if (along <= 0) continue;
            const long cost = along + 4 * std::labs(across);
            if (cost < bestCost) bestCost = cost, best = i;
        }
        if (best >= 0) hot_ = best;
    }

    void choose(App& app) {
        const auto& b = layout_.buttons[static_cast<std::size_t>(hot_)];
        if (b.action) b.action(app);
        else message_ = true;
    }

    // Hinweis im Stil der Knoepfe. ANNAHME: eigene Gestaltung, das Original hat diesen Fall nicht.
    void drawMessage(Framebuffer& fb) const {
        const int w = textWidth(font_, kLater) + 24;
        const Box box{160 - w / 2, 92, 160 - w / 2 + w - 1, 109};
        drawPanel(fb, {box.x0 - 8, box.y0 - 8, box.x1 + 8, box.y1 + 8});
        drawButton(fb, font_, box, kLater, false);
    }

    Layout layout_;
    Font font_;              // FONT1.FNT, Knopfschrift
    const Font& titleFont_;  // FONT2.FNT
    Image background_;
    Palette pal_;
    std::vector<Image> parts_;
    Image cursor_;
    int hot_ = -1, pressed_ = -1; // pressed_: Knopf, auf dem die linke Taste gedrueckt wurde
    bool pressedRight_ = false;
    bool message_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

// Knopf mit 18 Zeilen Hoehe.
Button button(int x0, int x1, int y, std::string text) { return {{x0, y, x1, y + 17}, std::move(text), {}}; }

} // namespace

std::unique_ptr<Screen> makeMainMenu(App& app) {
    Layout l;
    l.panel = {6, 18, 153, 182};
    l.title = "MAIN MENU";
    l.titleX = 51;
    l.titleTop = 1;
    l.grooves = {{27, 132, 23}, {39, 120, 28}, {36, 123, 183}, {54, 105, 186}};
    l.ornaments = {{5, 65, 15},       {6, 117, 2},  {6, 25, 2, true},   {7, 71, 183},  {7, 64, 183, true},
                   {8, 133, 23},      {8, 121, 28}, {8, 19, 23, true},  {8, 31, 28, true},
                   {9, 124, 183},     {9, 106, 186}, {9, 28, 183, true}, {9, 46, 186, true}};
    const char* names[] = {"DOGFIGHT A FAMOUS ACE", "FLY SINGLE MISSION", "CAREER MENU", "VIEW AIRPLANES",
                           "OTHER OPTIONS",         "MISSION RECORDER",   "QUIT"};
    for (int i = 0; i < 7; ++i) l.buttons.push_back(button(17, 142, 38 + 20 * i, names[i]));
    l.buttons[1].action = [](App& a) { a.push(makeSingleMissionMenu(a)); };
    l.buttons[3].action = [](App& a) { a.push(makeModelViewer(a)); };
    l.buttons[6].action = [](App& a) { a.quit(); };
    // Esc und Rechtsklick tun im Hauptmenue nichts; beendet wird nur ueber QUIT.
    return std::make_unique<Menu>(app, std::move(l));
}

std::unique_ptr<Screen> makeSingleMissionMenu(App& app) {
    Layout l;
    l.panel = {14, 17, 304, 185};
    l.title = "FLY SINGLE MISSION";
    l.titleX = 109;
    l.titleTop = 0;
    l.grooves = {{53, 264, 22}, {65, 252, 27}, {71, 246, 186}, {89, 228, 189}};
    l.ornaments = {{10, 35, 180},     {5, 144, 14},  {6, 218, 1},        {6, 83, 1, true},  {7, 150, 186},
                   {7, 143, 186, true}, {8, 265, 22}, {8, 253, 27},      {8, 45, 22, true}, {8, 57, 27, true},
                   {9, 247, 186},     {9, 229, 189}, {9, 63, 186, true}, {9, 81, 189, true}};
    const char* left[] = {"FLY A HISTORIC MISSION", "DOGFIGHT A FAMOUS ACE", "DOGFIGHT A SQUADRON",
                          "PATROL THE FRONT",       "ESCORT A BOMBING RAID", "BUILD A CUSTOM MISSION",
                          "BEST MISSIONS"};
    const char* right[] = {"STOP A BOMBING RAID", "HUNT A ZEPPELIN",  "ESCORT RECONNAISSANCE", "BALLOON DEFENSE",
                           "BALLOON BUSTING!",    "FLY A CUSTOM MISSION", "RETURN TO MAIN"};
    const int rows[] = {37, 57, 77, 97, 117, 137, 162};
    for (int i = 0; i < 7; ++i) l.buttons.push_back(button(25, 154, rows[i], left[i]));
    for (int i = 0; i < 7; ++i) l.buttons.push_back(button(164, 293, rows[i], right[i]));
    l.buttons.back().action = [](App& a) { a.pop(); };
    l.back = [](App& a) { a.pop(); };
    return std::make_unique<Menu>(app, std::move(l));
}

} // namespace rb
