#pragma once
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

struct Glyph {
    int width = 0;
    Bytes rows; // (width+7)/8 Bytes je Zeile, MSB zuerst
};

struct Font {
    int maxWidth = 0, height = 0, baseline = 0, first = 0;
    std::vector<Glyph> glyphs;

    const Glyph* glyph(int code) const; // nullptr, wenn nicht enthalten
    bool pixel(const Glyph& g, int x, int y) const {
        return (g.rows[static_cast<std::size_t>(y * ((g.width + 7) / 8) + x / 8)] >> (7 - x % 8)) & 1;
    }
};

Font parseFont(ByteView file);

} // namespace rb
