// Famous Aces: list of aces after the DOSBox screenshots ps_017 to ps_022 (palette PS.PAL). Names, victories and
// biography from ACE.DAT, airplanes from APLANE.DAT, portraits from HEADS.BMP. All positions and colors are measured in
// the screenshots; test_ui.cpp compares pixel by pixel.
#include <algorithm>
#include <array>
#include <cmath>

#include "app/ui.h"
#include "formats/aces.h"
#include "formats/fighters.h"
#include "render/menustyle.h"

namespace rb {
namespace {

constexpr Box kPanel{4, 23, 315, 177};
constexpr Box kListBox{14, 36, 187, 108};
constexpr int kRows = 11, kRowTop = 38, kRowStep = 6;
constexpr int kIconX = 21, kNameX = 31;
// Confirmed (Hawker "9" in ps_022): the victories are left-aligned at x 171, not right-aligned.
constexpr int kKillsX = 171;
constexpr Box kScrollFrame{192, 36, 218, 108};
constexpr Box kUpField{197, 40, 213, 56};
constexpr Box kDownField{197, 88, 213, 104};
constexpr Box kTrack{198, 60, 212, 84};
constexpr Box kPortraitFrame{232, 39, 297, 106};
constexpr int kPortraitX = 234, kPortraitY = 41;
constexpr int kBioX = 17, kBioY = 114, kBioStep = 8, kBioLines = 7;
// ASSUMPTION: the biography is wrapped anew; measured with FONT1, drawn with FONT3, width 324. This is the only rule
// that matches all four biographies in the screenshots (with FONT3 as the measure ps_017 and ps_020 contradict each
// other), but only these four confirm it.
constexpr int kBioWrap = 324;
constexpr Box kCancel{86, 180, 156, 197};
constexpr Box kSelect{165, 180, 235, 197};

// Arrow of the scroll buttons (ps_017): rows as x ranges, tip at the top; mirrored for down.
constexpr std::array<std::pair<int, int>, 10> kUpArrow{
    {{205, 206}, {204, 207}, {203, 208}, {202, 209}, {201, 210}, {204, 207}, {204, 207}, {204, 207}, {204, 207}, {204, 207}}};

Box inset(const Box& b, int d) { return {b.x0 + d, b.y0 + d, b.x1 - d, b.y1 - d}; }
void fill(Framebuffer& fb, const Box& b, std::uint8_t c) { fb.fillRect(b.x0, b.y0, b.x1 - b.x0 + 1, b.y1 - b.y0 + 1, c); }

// Sunken field like the text field in the airplane viewer.
void drawWell(Framebuffer& fb, const Box& b) {
    drawRing(fb, b, 233, 224, 232);
    drawRing(fb, inset(b, 1), 236, 226, 234);
}
// Raised frame like the outer rings of a button.
void drawRaised(Framebuffer& fb, const Box& b) {
    drawRing(fb, b, 224, 236, 234);
    drawRing(fb, inset(b, 1), 226, 233, 232);
    fill(fb, inset(b, 2), 228);
}
// Scroll button: label field of a button with an embossed arrow (like the arrow diamond).
void drawArrowField(Framebuffer& fb, const Box& f, bool down, bool hot) {
    if (hot) { // ASSUMPTION: highlighted like the buttons (our addition)
        drawRing(fb, f, 243, 243, 243);
        drawRing(fb, inset(f, 1), 244, 250, 244);
        fill(fb, inset(f, 2), 247);
    } else {
        drawRing(fb, f, 254, 245, 245);
        drawRing(fb, inset(f, 1), 251, 247, 247);
        fill(fb, inset(f, 2), 249);
    }
    const int top = f.y0 + 4;
    auto inMask = [&](int x, int r) {
        if (r < 0 || r >= static_cast<int>(kUpArrow.size())) return false;
        const auto& [a, b] = kUpArrow[static_cast<std::size_t>(down ? kUpArrow.size() - 1 - static_cast<std::size_t>(r) : static_cast<std::size_t>(r))];
        return x >= a && x <= b;
    };
    for (int r = -1; r < static_cast<int>(kUpArrow.size()); ++r)
        for (int x = f.x0 + 2; x <= f.x1 - 2; ++x) {
            const bool cur = inMask(x, r), below = inMask(x, r + 1);
            if (cur) fb.put(x, top + r, below ? 246 : 252);
            else if (below) fb.put(x, top + r, 243);
        }
}

class AceList : public Screen {
public:
    explicit AceList(App& app)
        : font_(parseFont(app.data.load("FONT1.FNT"))), titleFont_(app.menuFont), textFont_(app.smallFont),
          pal_(parsePalette(app.data.load("PS.PAL"))), parts_(parseBmp(app.data.load("PARTS.BMP"))),
          heads_(parseBmp(app.data.load("HEADS.BMP"))),
          aces_(parseAces(app.data.load("ACE.DAT"), app.data.load("APLANE.DAT"))), order_(aceListOrder(aces_)) {
        if (parts_.size() < 20) throw FormatError("PARTS.BMP: too few images for Famous Aces");
        const auto essentials = parseBmp(app.data.load("ESNTL.BMP"));
        if (essentials.empty()) throw FormatError("ESNTL.BMP: contains no mouse pointer");
        cursor_ = essentials.front();
        select(0);
    }

    bool drawsCursor() const override { return true; }

    void input(const Input& in, App& app) override {
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            mouseX_ = static_cast<int>(std::floor(in.x));
            mouseY_ = static_cast<int>(std::floor(in.y));
            mouseSeen_ = true;
            hot_ = hitAt(mouseX_, mouseY_);
        }
        switch (in.type) {
        case Input::MouseLeave:
            mouseSeen_ = false;
            hot_ = -1;
            break;
        case Input::MouseDown:
            if (in.button == 1) {
                pressed_ = hot_;
                // ASSUMPTION: an entry is selected as soon as the button goes down.
                if (const int row = rowAt(mouseX_, mouseY_); row >= 0) select(top_ + row);
            }
            if (in.button == 3) pressedRight_ = true;
            break;
        case Input::MouseUp:
            if (in.button == 1) {
                const bool same = pressed_ >= 0 && pressed_ == hot_;
                pressed_ = -1;
                if (same) act(hot_, app);
            }
            if (in.button == 3 && pressedRight_) {
                pressedRight_ = false;
                app.pop(); // like CANCEL
            }
            break;
        case Input::KeyDown:
            switch (in.key) {
            // ASSUMPTION: arrow keys up/down work like the arrow fields, page up/down scroll by a page.
            case Key::Up: act(Up, app); break;
            case Key::Down: act(Down, app); break;
            case Key::PageUp: select(selected_ - kRows); break;
            case Key::PageDown: select(selected_ + kRows); break;
            case Key::Home: select(0); break;
            case Key::Enter:
            case Key::Space: act(hot_ == Cancel ? Cancel : Select, app); break;
            case Key::Escape: app.pop(); break; // like CANCEL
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
        fb.clear(229);
        drawTitleBar(fb, parts_, 13, titleFont_, "FAMOUS ACE'S PLANES");
        drawRaised(fb, kPanel);
        drawEngravedText(fb, textFont_, "SELECT THE ACE YOU ARE INTERESTED IN:", 15, 27, true);

        drawWell(fb, kListBox);
        fill(fb, inset(kListBox, 2), 208);
        for (int r = 0; r < kRows; ++r) {
            const int i = top_ + r;
            if (i >= static_cast<int>(order_.size())) break;
            const Ace& a = aces_[order_[static_cast<std::size_t>(i)]];
            const int y = kRowTop + kRowStep * r;
            std::uint8_t color = 236;
            if (i == selected_) { // bar with border 239, face 223, text 248 (ps_017)
                const Box bar{16, y, 185, y + 6};
                drawRing(fb, bar, 239, 239, 239);
                fill(fb, inset(bar, 1), 223);
                color = 248;
            }
            drawSprite(fb, parts_[a.side == 0 ? 19 : 18], kIconX, y + 1);
            drawText(fb, textFont_, a.name, kNameX, y + 1, color);
            drawText(fb, textFont_, std::to_string(a.kills), kKillsX, y + 1, color);
        }

        drawRaised(fb, kScrollFrame);
        drawArrowField(fb, kUpField, false, hot_ == Up);
        drawArrowField(fb, kDownField, true, hot_ == Down);
        // Strip between the arrows: sunken frame 232, 226 below it shifted by 1 (no slider, the same in all
        // screenshots).
        drawRing(fb, {kTrack.x0, kTrack.y0 + 1, kTrack.x1, kTrack.y1 + 1}, 226, 226, 226);
        drawRing(fb, kTrack, 232, 232, 232);

        drawWell(fb, kPortraitFrame);
        const auto face = order_[static_cast<std::size_t>(selected_)];
        // Confirmed: portrait n belongs to ace n in ACE.DAT. ASSUMPTION: if it is missing, the field stays empty.
        if (face < heads_.size()) drawSprite(fb, heads_[face], kPortraitX, kPortraitY);

        for (std::size_t i = 0; i < bio_.size() && i < kBioLines; ++i)
            drawEngravedText(fb, textFont_, bio_[i], kBioX, kBioY + kBioStep * static_cast<int>(i), false);

        drawButton(fb, font_, kCancel, "CANCEL", hot_ == Cancel);
        drawButton(fb, font_, kSelect, "SELECT", hot_ == Select);
        // Ornamental lines: 4 pairs (235 above 226), getting shorter downward, mirrored on the right (ps_017).
        for (int j = 0; j < 4; ++j) {
            const int y = 185 + 2 * j, len = 28 - 5 * j;
            drawHLine(fb, 77 - len, 76, y, 235);
            drawHLine(fb, 77 - len, 76, y + 1, 226);
            drawHLine(fb, 244, 243 + len, y, 235);
            drawHLine(fb, 244, 243 + len, y + 1, 226);
        }
        if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
    }

private:
    enum Hit { Up, Down, Cancel, Select };

    const Ace& current() const { return aces_[order_[static_cast<std::size_t>(selected_)]]; }

    static int hitAt(int x, int y) {
        if (kUpField.contains(x, y)) return Up;
        if (kDownField.contains(x, y)) return Down;
        if (kCancel.contains(x, y)) return Cancel;
        if (kSelect.contains(x, y)) return Select;
        return -1;
    }
    static int rowAt(int x, int y) {
        if (x < 16 || x > 185 || y < kRowTop || y >= kRowTop + kRows * kRowStep) return -1;
        return (y - kRowTop) / kRowStep;
    }

    // The list scrolls so that the selected entry stays visible. ASSUMPTION after ps_021/ps_022: there the selection is
    // always in the bottom row.
    void select(int i) {
        const int n = static_cast<int>(order_.size());
        selected_ = std::clamp(i, 0, n - 1);
        if (selected_ < top_) top_ = selected_;
        if (selected_ >= top_ + kRows) top_ = selected_ - kRows + 1;
        std::string text;
        for (const auto& l : current().bio)
            if (!l.empty()) text += (text.empty() ? "" : " ") + l;
        bio_ = wrapText(font_, text, kBioWrap);
    }

    void act(int hit, App& app) {
        switch (hit) {
        case Up: select(selected_ - 1); break;     // Confirmed by playing the original: arrows move the selection
        case Down: select(selected_ + 1); break;
        case Cancel: app.pop(); break;             // our choice: back to the previous selection
        case Select: app.push(makeAceViewer(app, order_[static_cast<std::size_t>(selected_)])); break;
        default: break;
        }
    }

    Font font_;             // FONT1.FNT
    const Font& titleFont_; // FONT2.FNT
    const Font& textFont_;  // FONT3.FNT
    Palette pal_;
    std::vector<Image> parts_, heads_;
    std::vector<Ace> aces_;
    std::vector<std::size_t> order_;
    Image cursor_;
    std::vector<std::string> bio_;
    int selected_ = 0, top_ = 0;
    int hot_ = -1, pressed_ = -1;
    bool pressedRight_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeAceList(App& app) { return std::make_unique<AceList>(app); }

} // namespace rb
