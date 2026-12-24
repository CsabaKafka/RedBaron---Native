#include "formats/font.h"

#include "formats/chunk.h"

namespace rb {

const Glyph* Font::glyph(int code) const {
    const int i = code - first;
    if (i < 0 || i >= static_cast<int>(glyphs.size())) return nullptr;
    return &glyphs[static_cast<std::size_t>(i)];
}

Font parseFont(ByteView file) {
    const auto chunks = parseChunks(file);
    Reader r(requireChunk(chunks, "FNT").data, "FNT");
    if (r.u8() != 0xFF) throw FormatError("FNT: unknown font type (tag byte is not FF)");
    Font f;
    f.maxWidth = r.u8();
    f.height = r.u8();
    f.baseline = r.u8();
    f.first = r.u8();
    const std::size_t n = r.u8();
    const std::size_t size = r.u16();
    const Bytes d = unpack(r.bytes(r.remaining()));
    if (d.size() != size) throw FormatError("FNT: data size does not match");

    (void)slice(d, 0, n * 3, "FNT tables");
    const auto bitmaps = slice(d, n * 3, d.size() - n * 3, "FNT bitmaps");
    for (std::size_t i = 0; i < n; ++i) {
        Glyph g;
        const auto off = u16At(d, i * 2, "FNT offsets");
        g.width = u8At(d, n * 2 + i, "FNT widths");
        auto b = slice(bitmaps, off, static_cast<std::size_t>((g.width + 7) / 8 * f.height), "FNT characters");
        g.rows.assign(b.begin(), b.end());
        f.glyphs.push_back(std::move(g));
    }
    return f;
}

} // namespace rb
