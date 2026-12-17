#include "formats/png.h"

#include <algorithm>
#include <fstream>

#include "formats/archive.h"

namespace rb {

static void be32(Bytes& b, std::uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) b.push_back(static_cast<std::uint8_t>(v >> s));
}

static void chunk(Bytes& out, const char* type, const Bytes& data) {
    be32(out, static_cast<std::uint32_t>(data.size()));
    Bytes body(type, type + 4);
    body.insert(body.end(), data.begin(), data.end());
    out.insert(out.end(), body.begin(), body.end());
    be32(out, crc32(body));
}

Bytes encodePng(int width, int height, ByteView pixels, const Palette& pal) {
    const auto w = static_cast<std::size_t>(width), h = static_cast<std::size_t>(height);
    if (width <= 0 || height <= 0 || pixels.size() != w * h) throw FormatError("PNG: Bildgröße passt nicht");
    Bytes raw;
    raw.reserve((w + 1) * h);
    for (std::size_t y = 0; y < h; ++y) {
        raw.push_back(0); // kein Zeilenfilter
        const auto row = pixels.subspan(y * w, w);
        raw.insert(raw.end(), row.begin(), row.end());
    }
    // zlib-Datenstrom aus unkomprimierten Bloecken: spart eine Bibliothek.
    Bytes z{0x78, 0x01};
    std::uint32_t a = 1, b = 0;
    for (auto c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    for (std::size_t p = 0; p < raw.size();) {
        const auto n = std::min<std::size_t>(raw.size() - p, 65535);
        z.push_back(p + n == raw.size() ? 1 : 0);
        z.push_back(static_cast<std::uint8_t>(n));
        z.push_back(static_cast<std::uint8_t>(n >> 8));
        z.push_back(static_cast<std::uint8_t>(~n));
        z.push_back(static_cast<std::uint8_t>(~n >> 8));
        const auto part = ByteView(raw).subspan(p, n);
        z.insert(z.end(), part.begin(), part.end());
        p += n;
    }
    be32(z, (b << 16) | a);

    Bytes out{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    Bytes ihdr;
    be32(ihdr, static_cast<std::uint32_t>(width));
    be32(ihdr, static_cast<std::uint32_t>(height));
    ihdr.insert(ihdr.end(), {8, 3, 0, 0, 0});
    chunk(out, "IHDR", ihdr);
    Bytes plte;
    for (const auto& c : pal) plte.insert(plte.end(), {c.r, c.g, c.b});
    chunk(out, "PLTE", plte);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    return out;
}

void writePng(const std::filesystem::path& file, int w, int h, ByteView px, const Palette& pal) {
    const auto d = encodePng(w, h, px, pal);
    std::ofstream f(file, std::ios::binary);
    f.write(reinterpret_cast<const char*>(d.data()), static_cast<std::streamsize>(d.size()));
    f.close();
    if (!f) throw FormatError("PNG nicht schreibbar: " + pathText(file));
}

} // namespace rb
