#include "render/menustyle.h"

#include <algorithm>
#include <array>

namespace rb {
namespace {

// Der Verlauf wiederholt sich alle 444 Schritte. ANNAHME: Die Folge ist aus den Screenshots
// abgeleitet und durch diese Regel ohne Abweichung beschrieben (docs/OFFEN.md).
constexpr int kPeriod = 444;

constexpr int rise(int p, const std::array<int, 4>& rank) {
    p -= 9;
    if (p < 0) return 0;
    const int n = p / 20, q = p % 20;
    return std::min(11, n + (q / 4 >= rank[static_cast<std::size_t>(q % 4)] ? 1 : 0));
}

constexpr std::array<std::uint8_t, kPeriod> makeSteps() {
    std::array<std::uint8_t, kPeriod> s{};
    for (int i = 0; i < kPeriod; ++i)
        s[static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>(std::min(rise(i, {0, 3, 4, 1}), rise(452 - i, {0, 1, 4, 2})));
    return s;
}
constexpr auto kSteps = makeSteps();

// Textmaske: 1 = Schriftpixel.
Framebuffer textMask(const Font& font, std::string_view text) {
    Framebuffer m(std::max(1, textWidth(font, text)), std::max(1, font.height));
    drawText(m, font, text, 0, 0, 1);
    return m;
}
bool ink(const Framebuffer& m, int x, int y) {
    return x >= 0 && y >= 0 && x < m.width && y < m.height && m.px[m.index(x, y)] != 0;
}

} // namespace

std::uint8_t menuGradient(int x, int y, int ax, int ay) {
    int i = (2 * (x - ax) - 3 * (y - ay) + 8) % kPeriod;
    if (i < 0) i += kPeriod;
    return static_cast<std::uint8_t>(226 + kSteps[static_cast<std::size_t>(i)]);
}

void fillGradient(Framebuffer& fb, const Box& b, int ax, int ay) {
    for (int y = b.y0; y <= b.y1; ++y)
        for (int x = b.x0; x <= b.x1; ++x) fb.put(x, y, menuGradient(x, y, ax, ay));
}

void drawHLine(Framebuffer& fb, int x0, int x1, int y, std::uint8_t c) {
    for (int x = x0; x <= x1; ++x) fb.put(x, y, c);
}

void drawRing(Framebuffer& fb, const Box& b, std::uint8_t top, std::uint8_t bottom, std::uint8_t sides) {
    for (int y = b.y0; y <= b.y1; ++y) {
        fb.put(b.x0, y, sides);
        fb.put(b.x1, y, sides);
    }
    drawHLine(fb, b.x0, b.x1, b.y0, top);
    drawHLine(fb, b.x0, b.x1, b.y1, bottom);
}

static Box inset(const Box& b, int d) { return {b.x0 + d, b.y0 + d, b.x1 - d, b.y1 - d}; }

void drawPanel(Framebuffer& fb, const Box& b) {
    drawRing(fb, b, 224, 232, 232);
    drawRing(fb, inset(b, 1), 228, 228, 228);
    drawRing(fb, inset(b, 2), 234, 224, 224);
    fb.put(b.x0 + 2, b.y0 + 2, 224);
    fb.put(b.x1 - 2, b.y0 + 2, 224);
    fillGradient(fb, inset(b, 3), b.x0, b.y0);
}

void drawGroove(Framebuffer& fb, int x0, int x1, int y) {
    drawHLine(fb, x0, x1, y, 224);
    drawHLine(fb, x0, x1, y + 1, 228);
    drawHLine(fb, x0, x1, y + 2, 232);
}

void drawTitlePlate(Framebuffer& fb, const Font& font, std::string_view text, int x, int top) {
    const Framebuffer m = textMask(font, text);
    const int x0 = x - 2, x1 = x + m.width - 1, ax = x0 - 5;
    drawHLine(fb, x0, x1, top, 224);
    drawHLine(fb, x0, x1, top + 1, 228);
    drawHLine(fb, x0, x1, top + 2, 234);
    // Die unteren Zeilen werden zu den Seiten hin zwei Pixel breiter.
    for (int y = top + 3; y <= top + 16; ++y) {
        const int d = std::min(2, y - (top + 3));
        fillGradient(fb, {x0 - d, y, x1 + d, y}, ax, top);
    }
    drawEmbossedTitle(fb, font, text, x, top + 2);
}

void drawEmbossedTitle(Framebuffer& fb, const Font& font, std::string_view text, int x, int y) {
    const Framebuffer m = textMask(font, text);
    for (int yy = -1; yy <= m.height; ++yy)
        for (int xx = 0; xx < m.width; ++xx) {
            if (ink(m, xx, yy)) fb.put(x + xx, y + yy, 208);
            else if (ink(m, xx, yy + 1)) fb.put(x + xx, y + yy, 227);
            else if (ink(m, xx, yy - 1)) fb.put(x + xx, y + yy, 235);
        }
}

void drawButton(Framebuffer& fb, const Font& font, const Box& b, std::string_view text, bool hot, int sideInset) {
    drawRing(fb, b, 224, 236, 234);
    drawRing(fb, inset(b, 1), 226, 233, 232);
    drawRing(fb, inset(b, 2), 228, 228, 228);
    // Schriftfeld; bei sideInset > 0 bleibt links und rechts davon Flaeche 228 (ps_015).
    const Box field{b.x0 + 3 + sideInset, b.y0 + 3, b.x1 - 3 - sideInset, b.y1 - 3};
    if (sideInset > 0) {
        fb.fillRect(b.x0 + 3, b.y0 + 3, sideInset, b.y1 - b.y0 - 5, 228);
        fb.fillRect(field.x1 + 1, b.y0 + 3, sideInset, b.y1 - b.y0 - 5, 228);
    }
    std::uint8_t face = 249;
    if (hot) {
        drawRing(fb, field, 243, 243, 243);
        const Box r = inset(field, 1);
        drawRing(fb, r, 244, 250, 244);
        fb.put(r.x0, r.y1, 244);
        fb.put(r.x1, r.y1, 244);
        face = 247;
    } else {
        drawRing(fb, field, 254, 245, 245);
        drawRing(fb, inset(field, 1), 251, 247, 247);
    }
    const Box inner = inset(field, 2);
    fb.fillRect(inner.x0, inner.y0, inner.x1 - inner.x0 + 1, inner.y1 - inner.y0 + 1, face);

    // Praegeschrift: Licht 243 ueber der Schrift, Kante 252 unten, Flaeche 246. Mit Mauszeiger
    // darueber steht sie eine Zeile hoeher. Unterlaengen ragen in die Rahmenlinie (Farbe 250).
    // Waagerechte Lage: x0 + (Knopfbreite - Textbreite + 2) / 2, abgerundet. Belegt durch alle
    // Knoepfe der Screenshots, auch bei ungerader Knopfbreite ("Royal Flying Corps", ps_015).
    const Framebuffer m = textMask(font, text);
    const int lift = hot ? 1 : 0;
    const int tx = b.x0 + (b.x1 - b.x0 + 1 - m.width + 2) / 2, ty = b.y0 + 3 - lift;
    const Box clip{inner.x0, inner.y0 - lift, inner.x1, inner.y1};
    for (int yy = -1; yy < m.height; ++yy)
        for (int xx = 0; xx < m.width; ++xx) {
            const int X = tx + xx, Y = ty + yy;
            const bool cur = ink(m, xx, yy), below = ink(m, xx, yy + 1);
            if (clip.contains(X, Y)) {
                if (cur) fb.put(X, Y, below ? 246 : 252);
                else if (below) fb.put(X, Y, 243);
            } else if (cur && Y == clip.y1 + 1 && X >= clip.x0 && X <= clip.x1) {
                fb.put(X, Y, 250);
            }
        }
}

void drawDialogPanel(Framebuffer& fb, const Box& b) {
    drawRing(fb, b, 224, 232, 232);
    drawRing(fb, inset(b, 1), 228, 228, 228);
    drawRing(fb, inset(b, 2), 234, 224, 224);
    fb.put(b.x0 + 2, b.y0 + 2, 224);
    fb.put(b.x1 - 2, b.y0 + 2, 224);
    const Box in = inset(b, 3);
    fb.fillRect(in.x0, in.y0, in.x1 - in.x0 + 1, in.y1 - in.y0 + 1, 228);
}

void drawEngravedText(Framebuffer& fb, const Font& font, std::string_view text, int x, int y, bool bold) {
    Framebuffer m(1, std::max(1, font.height));
    if (bold) {
        int w = 1;
        for (char ch : text) w += textWidth(font, std::string_view(&ch, 1)) + 1;
        m.resize(w, std::max(1, font.height));
        m.clear(0);
        int cx = 0;
        for (char ch : text) {
            const std::string_view one(&ch, 1);
            drawText(m, font, one, cx, 0, 1);
            drawText(m, font, one, cx + 1, 0, 1);
            cx += textWidth(font, one) + 1;
        }
    } else {
        m = textMask(font, text);
    }
    for (int yy = 0; yy <= m.height; ++yy)
        for (int xx = 0; xx < m.width; ++xx) {
            const bool cur = ink(m, xx, yy), above = ink(m, xx, yy - 1);
            if (cur) fb.put(x + xx, y + yy, above ? 231 : 234);
            else if (above) fb.put(x + xx, y + yy, 225);
        }
}

void drawTitleBar(Framebuffer& fb, const std::vector<Image>& parts, int emblem, const Font& font,
                  std::string_view title) {
    drawHLine(fb, 48, 271, 0, 240);
    drawHLine(fb, 48, 271, 16, 240);
    fillGradient(fb, {48, 1, 271, 15}, 57, 0);
    drawSprite(fb, parts.at(11), 0, 0, true);
    drawSprite(fb, parts.at(11), 264, 0);
    drawSprite(fb, parts.at(12), 53, 17, true);
    drawSprite(fb, parts.at(12), 204, 17);
    drawSprite(fb, parts.at(static_cast<std::size_t>(emblem)), 48, 0);
    drawSprite(fb, parts.at(static_cast<std::size_t>(emblem)), 256, 0);
    // Belegt: "Spad 7" (39 Pixel) bei x = 142, "FAMOUS ACE'S PLANES" (122 Pixel) bei x = 100.
    drawEmbossedTitle(fb, font, title, 161 - textWidth(font, title) / 2, 1);
}

void drawSprite(Framebuffer& fb, const Image& im, int x, int y, bool mirror) {
    for (int yy = 0; yy < im.height; ++yy)
        for (int xx = 0; xx < im.width; ++xx) {
            const auto c = im.pixels[static_cast<std::size_t>(yy * im.width + (mirror ? im.width - 1 - xx : xx))];
            if (c != 0) fb.put(x + xx, y + yy, c);
        }
}

} // namespace rb
