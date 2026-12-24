// Menue GRAPHICS OPTIONS (Wunsch des Nutzers, im Original nicht vorhanden): schaltet die
// Abweichungen der Darstellung, die vorher auf den Tasten R, H, F und M lagen. Taste G oeffnet und
// schliesst es auf jedem Bildschirm (App::input). Gestaltet wie der Dialog VIEW WHOSE AIRPLANES?
// (ps_015): schwarzer Grund, Palette PS.PAL, Dialogtafel, eingepraegte Schrift, Knoepfe des Spiels.
// Je Zeile eine Knopfgruppe ON | OFF nach dem Vorbild der "Radio Button Group" von Salesforce
// (Wunsch des Nutzers); der gewaehlte Knopf ist eingedrueckt, ON dann gruen. Lage, Masse und Farben
// sind frei gewaehlt (ANNAHME, docs/OFFEN.md).
#include <array>
#include <cmath>
#include <stdexcept>

#include "app/ui.h"
#include "render/menustyle.h"

namespace rb {
namespace {

constexpr Box kPanel{5, 5, 314, 194};
constexpr int kTitleX = 16, kTitleY = 9;
constexpr int kLabelX0 = 13, kLabelX1 = 116;      // Knopf mit dem Namen der Option
constexpr int kOnX0 = 121, kOnX1 = 141, kOffX1 = 163; // Knopfgruppe ON | OFF, gemeinsame Trennlinie bei kOnX1
constexpr int kTextX = 170, kTextWidth = 138;
constexpr int kLineStep = 8;
constexpr int kMaxLines = 3;
constexpr int kSeparatorY = 43; // Leiste zwischen dem Hauptschalter und den einzelnen Schaltern

// Gruen fuer den eingeschalteten Knopf (Wunsch des Nutzers). PS.PAL hat kein Gruen; das Menue setzt
// in seiner Kopie der Palette die Eintraege 1 bis 4, die es sonst nicht verwendet (geprueft).
constexpr std::uint8_t kGreenLight = 1, kGreen = 2, kGreenDark = 3, kGreenText = 4;

struct Option {
    int top;             // oberste Zeile des Knopfs, 19 Zeilen hoch wie in ps_015
    const char* label;
    const char* text;    // hoechstens zwei Saetze (Wunsch des Nutzers)
};
// Erste Zeile: alle Verbesserungen, zweite: Aufloesung (Wunsch des Nutzers), danach frei gewaehlt.
constexpr std::array<Option, 6> kOptions{{
    {21, "All Enhancements", "Switches all enhancements below at once. All off looks exactly like the original."},
    {47, "High Resolution", "Draws airplanes in 1280x800 instead of 320x200."},
    {71, "True Color", "16.7 million colors with sunlight and haze, not 256."},
    {95, "Realistic Sky", "A deeper blue sky instead of the pale original one."},
    {119, "Detailed Models", "Reworked airplanes. So far four German types."},
    {143, "Detailed Scenery", "Reworked buildings. So far the long wooden hangar."},
}};
constexpr Box kContinue{128, 170, 191, 187};
constexpr int kRows = static_cast<int>(kOptions.size());
enum { All, HighRes, TrueColor, Sky, Models, Scenery, Continue = kRows };

Box labelBox(int i) {
    const int top = kOptions[static_cast<std::size_t>(i)].top;
    return {kLabelX0, top, kLabelX1, top + 18};
}
// Knopfgruppe: 15 Zeilen hoch, mittig neben dem Namensknopf.
Box segmentBox(int i, bool on) {
    const int top = kOptions[static_cast<std::size_t>(i)].top + 2;
    return on ? Box{kOnX0, top, kOnX1, top + 14} : Box{kOnX1, top, kOffX1, top + 14};
}

// Ein Knopf der Gruppe. Nicht gewaehlt: erhaben wie die Knoepfe des Spiels (Licht oben links, Schatten
// unten rechts, Flaeche 249, unter dem Mauszeiger heller). Gewaehlt: eingedrueckt (Licht und Schatten
// vertauscht, Schrift eine Zeile tiefer und mit Schatten), ON gruen, OFF dunkles Kupfer.
void drawSegment(Framebuffer& fb, const Font& font, const Box& b, std::string_view text, bool selected, bool on,
                 bool hot) {
    const Box in{b.x0 + 1, b.y0 + 1, b.x1 - 1, b.y1 - 1};
    std::uint8_t light = 226, shade = 236, face = hot ? 252 : 249, ink = 240, glow = 0;
    if (selected) {
        light = on ? kGreenDark : 239;
        shade = on ? kGreenLight : 233;
        face = on ? kGreen : 237;
        ink = on ? kGreenText : 226;
        glow = on ? kGreenDark : 240;
    }
    drawRing(fb, b, 224, 236, 234); // Rahmen der Gruppe wie bei den Knoepfen
    fb.fillRect(in.x0, in.y0, in.x1 - in.x0 + 1, in.y1 - in.y0 + 1, face);
    drawHLine(fb, in.x0, in.x1, in.y0, light);
    for (int y = in.y0; y <= in.y1; ++y) fb.put(in.x0, y, light);
    drawHLine(fb, in.x0 + 1, in.x1, in.y1, shade);
    for (int y = in.y0 + 1; y <= in.y1; ++y) fb.put(in.x1, y, shade);
    const int w = textWidth(font, text);
    const int tx = (b.x0 + b.x1 + 1 - w) / 2, ty = (b.y0 + b.y1 + 1 - font.height) / 2 + (selected ? 1 : 0);
    if (glow) drawText(fb, font, text, tx + 1, ty + 1, glow); // Schatten der eingedrueckten Schrift
    drawText(fb, font, text, tx, ty, ink);
}

class GraphicsMenu : public Screen {
public:
    explicit GraphicsMenu(App& app)
        : app_(app), font_(parseFont(app.data.load("FONT1.FNT"))), textFont_(app.smallFont),
          pal_(parsePalette(app.data.load("PS.PAL"))) {
        const auto essentials = parseBmp(app.data.load("ESNTL.BMP"));
        if (essentials.empty()) throw FormatError("ESNTL.BMP: kein Mauszeiger enthalten");
        cursor_ = essentials.front();
        pal_[kGreenLight] = {120, 205, 105};
        pal_[kGreen] = {52, 150, 60};
        pal_[kGreenDark] = {22, 88, 30};
        pal_[kGreenText] = {235, 255, 225};
        for (const auto& o : kOptions) {
            lines_.push_back(wrapText(textFont_, o.text, kTextWidth));
            if (lines_.back().size() > kMaxLines) throw std::logic_error(std::string("Erklaerung zu lang: ") + o.label);
        }
    }

    bool drawsCursor() const override { return true; }
    bool isGraphicsMenu() const override { return true; }

    void input(const Input& in, App& app) override {
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            mouseX_ = static_cast<int>(std::floor(in.x));
            mouseY_ = static_cast<int>(std::floor(in.y));
            mouseSeen_ = true;
            hit_ = hitAt(mouseX_, mouseY_);
            hot_ = hit_.row; // Hervorhebung wie im Menue (Wunsch des Nutzers)
        }
        switch (in.type) {
        case Input::MouseLeave:
            mouseSeen_ = false;
            hot_ = -1;
            hit_ = {};
            break;
        case Input::MouseDown:
            if (in.button == 1) pressed_ = hit_;
            if (in.button == 3) pressedRight_ = true;
            break;
        case Input::MouseUp:
            if (in.button == 1) { // wie im Menue: ausloesen beim Loslassen auf demselben Knopf
                const bool same = pressed_.row >= 0 && pressed_ == hit_;
                pressed_ = {};
                if (same) choose(hit_, app);
            }
            if (in.button == 3 && pressedRight_) {
                pressedRight_ = false;
                app.closeGraphicsMenu();
            }
            break;
        case Input::KeyDown:
            switch (in.key) {
            case Key::Up: select(hot_ < 0 ? 0 : (hot_ + kRows) % (kRows + 1), app); break;
            case Key::Down: select(hot_ < 0 ? 0 : (hot_ + 1) % (kRows + 1), app); break;
            // Links waehlt ON, rechts OFF, wie die Knoepfe nebeneinander liegen.
            case Key::Left:
                if (hot_ >= 0 && hot_ < kRows) set(hot_, true, app);
                break;
            case Key::Right:
                if (hot_ >= 0 && hot_ < kRows) set(hot_, false, app);
                break;
            case Key::Enter:
            case Key::Space:
                if (hot_ >= 0) choose({hot_, Hit::Label}, app);
                break;
            case Key::Escape: app.closeGraphicsMenu(); break;
            default: break;
            }
            break;
        default: break;
        }
    }

    void draw(Canvas& c) override {
        c.pal = pal_;
        auto& fb = c.fb;
        fb.resize(320, 200);
        fb.clear(0);
        drawDialogPanel(fb, kPanel);
        drawEngravedText(fb, textFont_, "GRAPHICS OPTIONS", kTitleX, kTitleY, true);
        for (int i = 0; i < kRows; ++i) {
            const auto& o = kOptions[static_cast<std::size_t>(i)];
            const Box b = labelBox(i);
            drawButton(fb, font_, b, o.label, i == hot_);
            // Hauptschalter: ON gewaehlt, wenn alle an sind, OFF, wenn alle aus sind, sonst keiner.
            const bool on = enabled(i), off = i == All ? noneOn() : !on;
            drawSegment(fb, textFont_, segmentBox(i, true), "ON", on, true, hit_ == Hit{i, Hit::On});
            drawSegment(fb, textFont_, segmentBox(i, false), "OFF", off, false, hit_ == Hit{i, Hit::Off});
            const auto& lines = lines_[static_cast<std::size_t>(i)];
            // Erklaerung neben der Gruppe, senkrecht zum Knopf mittig.
            const int h = static_cast<int>(lines.size()) * kLineStep - (kLineStep - textFont_.height);
            const int y0 = (b.y0 + b.y1 + 1) / 2 - h / 2;
            for (std::size_t k = 0; k < lines.size(); ++k)
                drawEngravedText(fb, textFont_, lines[k], kTextX, y0 + kLineStep * static_cast<int>(k), false);
        }
        // Eingepraegte Leiste wie die Schrift: Schatten oben, Licht darunter.
        drawHLine(fb, kPanel.x0 + 6, kPanel.x1 - 6, kSeparatorY, 234);
        drawHLine(fb, kPanel.x0 + 6, kPanel.x1 - 6, kSeparatorY + 1, 224);
        drawButton(fb, font_, kContinue, "CONTINUE", hot_ == Continue);
        if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
    }

private:
    struct Hit {
        enum Part { None, Label, On, Off };
        int row = -1; // Option oder Continue
        Part part = None;
        bool operator==(const Hit&) const = default;
    };

    bool allOn() const {
        return app_.airplaneHighRes && app_.trueColor && !app_.originalSky && app_.detailedModels && app_.detailedScenery;
    }
    bool noneOn() const {
        return !app_.airplaneHighRes && !app_.trueColor && app_.originalSky && !app_.detailedModels && !app_.detailedScenery;
    }
    bool enabled(int i) const {
        switch (i) {
        case All: return allOn();
        case HighRes: return app_.airplaneHighRes;
        case TrueColor: return app_.trueColor;
        case Sky: return !app_.originalSky;
        case Models: return app_.detailedModels;
        case Scenery: return app_.detailedScenery;
        default: return false;
        }
    }

    static Hit hitAt(int x, int y) {
        for (int i = 0; i < kRows; ++i) {
            if (labelBox(i).contains(x, y)) return {i, Hit::Label};
            if (segmentBox(i, true).contains(x, y)) return {i, Hit::On};
            if (segmentBox(i, false).contains(x, y)) return {i, Hit::Off};
        }
        if (kContinue.contains(x, y)) return {Continue, Hit::Label};
        return {};
    }

    void select(int i, App& app) {
        hot_ = i;
        const Box b = i == Continue ? kContinue : labelBox(i);
        mouseX_ = (b.x0 + b.x1) / 2;
        mouseY_ = (b.y0 + b.y1) / 2;
        mouseSeen_ = true;
        hit_ = {i, Hit::Label};
        app.warpMouse(mouseX_ + 0.5, mouseY_ + 0.5);
    }

    void set(int i, bool on, App& app) {
        switch (i) {
        case All:
            app.airplaneHighRes = on;
            app.trueColor = on;
            app.originalSky = !on;
            app.detailedModels = on;
            app.detailedScenery = on;
            break;
        case HighRes: app.airplaneHighRes = on; break;
        case TrueColor: app.trueColor = on; break;
        case Sky: app.originalSky = !on; break;
        case Models: app.detailedModels = on; break;
        case Scenery: app.detailedScenery = on; break;
        default: break;
        }
        app.graphicsChanged(); // bleibt ueber einen Neustart erhalten (Wunsch des Nutzers)
    }

    // ON und OFF setzen; der Namensknopf schaltet um (Hauptschalter: sind alle an, alle aus, sonst alle an).
    void choose(Hit h, App& app) {
        if (h.row == Continue) return app.closeGraphicsMenu();
        if (h.row < 0) return;
        if (h.part == Hit::On) set(h.row, true, app);
        else if (h.part == Hit::Off) set(h.row, false, app);
        else set(h.row, !enabled(h.row), app);
    }

    App& app_;
    Font font_;            // FONT1.FNT, Knopfschrift
    const Font& textFont_; // FONT3.FNT, Titel, Erklaerungen und ON | OFF
    Palette pal_;
    Image cursor_;
    std::vector<std::vector<std::string>> lines_;
    int hot_ = -1;        // hervorgehobene Zeile (Namensknopf) oder Continue
    Hit hit_, pressed_;   // Knopf unter dem Mauszeiger und der, auf dem gedrueckt wurde
    bool pressedRight_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeGraphicsMenu(App& app) { return std::make_unique<GraphicsMenu>(app); }

} // namespace rb
