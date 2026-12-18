// Indizierter Framebuffer (8 Bit) und Text in Originalschrift.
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

// Text ist UTF-8 und wird auf Codepage 437 abgebildet. Fehlt ein Umlaut in der Schrift, wird er
// umschrieben (ae, oe, ue, ss).
int textWidth(const Font& f, std::string_view utf8, int scale = 1);
void drawText(Framebuffer& fb, const Font& f, std::string_view utf8, int x, int y, std::uint8_t color, int scale = 1);
// Bricht an Leerzeichen um, so dass jede Zeile hoechstens maxWidth breit ist. Ein einzelnes zu
// langes Wort bleibt ungeteilt. Leerzeichen am Zeilenende entfallen.
std::vector<std::string> wrapText(const Font& f, std::string_view utf8, int maxWidth);

} // namespace rb
