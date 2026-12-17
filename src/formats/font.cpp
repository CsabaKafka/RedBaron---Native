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
    if (r.u8() != 0xFF) throw FormatError("FNT: unbekannte Schriftart (Kennbyte nicht FF)");
    Font f;
    f.maxWidth = r.u8();
    f.height = r.u8();
    f.baseline = r.u8();
    f.first = r.u8();
    const std::size_t n = r.u8();
    const std::size_t size = r.u16();
    const Bytes d = unpack(r.bytes(r.remaining()));
    if (d.size() != size) throw FormatError("FNT: Datengröße passt nicht");

    (void)slice(d, 0, n * 3, "FNT-Tabellen");
    const auto bitmaps = slice(d, n * 3, d.size() - n * 3, "FNT-Bitmaps");
    for (std::size_t i = 0; i < n; ++i) {
        Glyph g;
        const auto off = u16At(d, i * 2, "FNT-Offsets");
        g.width = u8At(d, n * 2 + i, "FNT-Breiten");
        auto b = slice(bitmaps, off, static_cast<std::size_t>((g.width + 7) / 8 * f.height), "FNT-Zeichen");
        g.rows.assign(b.begin(), b.end());
        f.glyphs.push_back(std::move(g));
    }
    return f;
}

} // namespace rb
