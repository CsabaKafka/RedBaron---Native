// Drawing elements of the original menus: panel with gradient, buttons, embossed text, bars. All measured in the DOSBox
// screenshots in referenz/, not read from game data (ASSUMPTION, docs/OPEN.md). Colors are indices into the palette
// MAINMENU.PAL.
#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

#include "render/framebuffer.h"

namespace rb {

// Rectangle with inclusive edges, as measured in the screenshots.
struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool contains(int x, int y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};

// Color of the diagonal gradient (226..237) at (x, y); (ax, ay) is the reference point of the area.
std::uint8_t menuGradient(int x, int y, int ax, int ay);
void fillGradient(Framebuffer& fb, const Box& b, int ax, int ay);
void drawHLine(Framebuffer& fb, int x0, int x1, int y, std::uint8_t c);
// Frame line of a rectangle; the corners belong to the upper and lower line.
void drawRing(Framebuffer& fb, const Box& b, std::uint8_t top, std::uint8_t bottom, std::uint8_t sides);

// Panel: three frame lines and a gradient, the reference point is the top left corner.
void drawPanel(Framebuffer& fb, const Box& b);
// Horizontal bar of three lines (224, 228, 232) from row y on.
void drawGroove(Framebuffer& fb, int x0, int x1, int y);
// Title plate with embossed text in color 208; top left of the text at (x, top + 2).
void drawTitlePlate(Framebuffer& fb, const Font& font, std::string_view text, int x, int top);
// Embossed text of the titles: text 208, light 227 above it, shadow 235 below; top left of the text at (x, y).
void drawEmbossedTitle(Framebuffer& fb, const Font& font, std::string_view text, int x, int y);
// Button; hot = mouse pointer on it. sideInset > 0: wide button as in the dialog VIEW WHOSE AIRPLANES? (ps_015), the
// label field lies further inside by sideInset, next to it an area of color 228 for national insignia.
void drawButton(Framebuffer& fb, const Font& font, const Box& b, std::string_view text, bool hot,
                int sideInset = 0);
// Dialog panel as in ps_015: frame like drawPanel, plain area 228.
void drawDialogPanel(Framebuffer& fb, const Box& b);
// Engraved text as in ps_015 and ps_017: upper edges 234, text 231, shadow 225 below. bold: every glyph twice, shifted
// by 1 pixel, advance + 1 (dialog title, heading of the list of aces); otherwise normal (biography). ASCII only. Top
// left of the text at (x, y).
void drawEngravedText(Framebuffer& fb, const Font& font, std::string_view text, int x, int y, bool bold);
// Title bar of VIEW AIRPLANES and the list of aces: bar 48..271 with gradient, wings PARTS 11 and 12, on the left and
// right the image emblem from PARTS (national insignia or copper disc), title in embossed text centered around x = 161.
// parts must contain at least 13 images and emblem.
void drawTitleBar(Framebuffer& fb, const std::vector<Image>& parts, int emblem, const Font& font,
                  std::string_view title);
// Image with color index 0 as transparent, optionally mirrored horizontally.
void drawSprite(Framebuffer& fb, const Image& im, int x, int y, bool mirror = false);

} // namespace rb
