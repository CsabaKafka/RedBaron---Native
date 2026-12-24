// Menu GRAPHICS OPTIONS (our addition, the original does not have it): switches the deviations of the display that used
// to be on the keys R, H, F and M. The G key opens and closes it on every screen (App::input). Styled like the dialog
// VIEW WHOSE AIRPLANES? (ps_015): black background, palette PS.PAL, dialog panel, embossed text, buttons of the game.
// Every row has a button group ON | OFF, modeled after the "Radio Button Group" of the Salesforce design system; the
// selected button is pressed in, ON then turns green. Position, sizes and colors are freely chosen (ASSUMPTION,
// docs/OPEN.md).
#include <array>
#include <cmath>
#include <stdexcept>

#include "app/ui.h"
#include "render/menustyle.h"

namespace rb {
namespace {

constexpr Box kPanel{5, 5, 314, 194};
constexpr int kTitleX = 16, kTitleY = 9;
constexpr int kLabelX0 = 13, kLabelX1 = 116;      // button with the name of the option
constexpr int kOnX0 = 121, kOnX1 = 141, kOffX1 = 163; // button group ON | OFF, shared divider at kOnX1
constexpr int kTextX = 170, kTextWidth = 138;
constexpr int kLineStep = 8;
constexpr int kMaxLines = 3;
constexpr int kSeparatorY = 43; // bar between the main switch and the individual switches

// Green for the button that is switched on (our choice). PS.PAL has no green; the menu sets the entries 1 to 4 in its
// copy of the palette, which it does not use otherwise (checked).
constexpr std::uint8_t kGreenLight = 1, kGreen = 2, kGreenDark = 3, kGreenText = 4;

struct Option {
    int top;             // top row of the button, 19 rows high as in ps_015
    const char* label;
    const char* text;    // two sentences at most
};
// First row: all enhancements, second: resolution, then freely chosen.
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
// Button group: 15 rows high, centered next to the name button.
Box segmentBox(int i, bool on) {
    const int top = kOptions[static_cast<std::size_t>(i)].top + 2;
    return on ? Box{kOnX0, top, kOnX1, top + 14} : Box{kOnX1, top, kOffX1, top + 14};
}

// One button of the group. Not selected: raised like the buttons of the game (light at the top left, shadow at the
// bottom right, face 249, brighter below the mouse pointer). Selected: pressed in (light and shadow swapped, text one
// row lower and with a shadow), ON green, OFF dark copper.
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
    drawRing(fb, b, 224, 236, 234); // frame of the group as with the buttons
    fb.fillRect(in.x0, in.y0, in.x1 - in.x0 + 1, in.y1 - in.y0 + 1, face);
    drawHLine(fb, in.x0, in.x1, in.y0, light);
    for (int y = in.y0; y <= in.y1; ++y) fb.put(in.x0, y, light);
    drawHLine(fb, in.x0 + 1, in.x1, in.y1, shade);
    for (int y = in.y0 + 1; y <= in.y1; ++y) fb.put(in.x1, y, shade);
    const int w = textWidth(font, text);
    const int tx = (b.x0 + b.x1 + 1 - w) / 2, ty = (b.y0 + b.y1 + 1 - font.height) / 2 + (selected ? 1 : 0);
    if (glow) drawText(fb, font, text, tx + 1, ty + 1, glow); // shadow of the pressed-in text
    drawText(fb, font, text, tx, ty, ink);
}

class GraphicsMenu : public Screen {
public:
    explicit GraphicsMenu(App& app)
        : app_(app), font_(parseFont(app.data.load("FONT1.FNT"))), textFont_(app.smallFont),
          pal_(parsePalette(app.data.load("PS.PAL"))) {
        const auto essentials = parseBmp(app.data.load("ESNTL.BMP"));
        if (essentials.empty()) throw FormatError("ESNTL.BMP: contains no mouse pointer");
        cursor_ = essentials.front();
        pal_[kGreenLight] = {120, 205, 105};
        pal_[kGreen] = {52, 150, 60};
        pal_[kGreenDark] = {22, 88, 30};
        pal_[kGreenText] = {235, 255, 225};
        for (const auto& o : kOptions) {
            lines_.push_back(wrapText(textFont_, o.text, kTextWidth));
            if (lines_.back().size() > kMaxLines) throw std::logic_error(std::string("Explanation too long: ") + o.label);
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
            hot_ = hit_.row; // highlighted as in the menu (our addition)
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
            if (in.button == 1) { // as in the menu: triggered by releasing on the same button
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
            // Left selects ON, right OFF, just as the buttons lie side by side.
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
            // Main switch: ON is selected when all are on, OFF when all are off, otherwise neither.
            const bool on = enabled(i), off = i == All ? noneOn() : !on;
            drawSegment(fb, textFont_, segmentBox(i, true), "ON", on, true, hit_ == Hit{i, Hit::On});
            drawSegment(fb, textFont_, segmentBox(i, false), "OFF", off, false, hit_ == Hit{i, Hit::Off});
            const auto& lines = lines_[static_cast<std::size_t>(i)];
            // Explanation next to the group, vertically centered on the button.
            const int h = static_cast<int>(lines.size()) * kLineStep - (kLineStep - textFont_.height);
            const int y0 = (b.y0 + b.y1 + 1) / 2 - h / 2;
            for (std::size_t k = 0; k < lines.size(); ++k)
                drawEngravedText(fb, textFont_, lines[k], kTextX, y0 + kLineStep * static_cast<int>(k), false);
        }
        // Embossed bar like the text: shadow above, light below.
        drawHLine(fb, kPanel.x0 + 6, kPanel.x1 - 6, kSeparatorY, 234);
        drawHLine(fb, kPanel.x0 + 6, kPanel.x1 - 6, kSeparatorY + 1, 224);
        drawButton(fb, font_, kContinue, "CONTINUE", hot_ == Continue);
        if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
    }

private:
    struct Hit {
        enum Part { None, Label, On, Off };
        int row = -1; // option or Continue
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
        app.graphicsChanged(); // survives a restart
    }

    // ON and OFF set; the name button toggles (main switch: if all are on, all off, otherwise all on).
    void choose(Hit h, App& app) {
        if (h.row == Continue) return app.closeGraphicsMenu();
        if (h.row < 0) return;
        if (h.part == Hit::On) set(h.row, true, app);
        else if (h.part == Hit::Off) set(h.row, false, app);
        else set(h.row, !enabled(h.row), app);
    }

    App& app_;
    Font font_;            // FONT1.FNT, button font
    const Font& textFont_; // FONT3.FNT, title, explanations and ON | OFF
    Palette pal_;
    Image cursor_;
    std::vector<std::vector<std::string>> lines_;
    int hot_ = -1;        // highlighted row (name button) or Continue
    Hit hit_, pressed_;   // button below the mouse pointer and the one on which the mouse button was pressed
    bool pressedRight_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeGraphicsMenu(App& app) { return std::make_unique<GraphicsMenu>(app); }

} // namespace rb
