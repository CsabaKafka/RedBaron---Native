// Indexed framebuffer (8 bit) and text in the font of the original.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "formats/font.h"
#include "formats/image.h"

namespace rb {

struct Framebuffer {
    int width = 0, height = 0;
    Bytes px;

    Framebuffer() = default;
    Framebuffer(int w, int h) { resize(w, h); }
    void resize(int w, int h);
    void clear(std::uint8_t c);
    void put(int x, int y, std::uint8_t c) {
        if (x >= 0 && y >= 0 && x < width && y < height) px[index(x, y)] = c;
    }
    void fillRect(int x, int y, int w, int h, std::uint8_t c);
    void frameRect(int x, int y, int w, int h, std::uint8_t c);
    void blit(const Image& im, int x, int y, int scale = 1);
    std::size_t index(int x, int y) const {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
    }
};

// Text is UTF-8 and is mapped to code page 437. If the font lacks an umlaut, it is written out (ae, oe, ue, ss).
int textWidth(const Font& f, std::string_view utf8, int scale = 1);
void drawText(Framebuffer& fb, const Font& f, std::string_view utf8, int x, int y, std::uint8_t color, int scale = 1);
// Wraps at spaces so that every line is at most maxWidth wide. A single word that is too long stays in one piece.
// Spaces at the end of a line are dropped.
std::vector<std::string> wrapText(const Font& f, std::string_view utf8, int maxWidth);

} // namespace rb
