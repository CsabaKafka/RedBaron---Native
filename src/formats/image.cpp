#include "formats/image.h"

#include "formats/archive.h"
#include "formats/chunk.h"

namespace rb {

Palette parsePalette(ByteView file) {
    const auto chunks = parseChunks(file);
    auto d = slice(requireChunk(chunks, "VGA").data, 0, 768, "Palette");
    Palette p;
    for (std::size_t i = 0; i < 256; ++i) {
        auto conv = [&](std::size_t k) {
            const unsigned v = d[i * 3 + k];
            if (v > 63) throw FormatError("Palette: Farbwert über 63");
            return static_cast<std::uint8_t>(v * 255 / 63);
        };
        p[i] = {conv(0), conv(1), conv(2)};
    }
    return p;
}

static std::vector<Image> decode(const std::vector<Chunk>& chunks,
                                 const std::vector<std::pair<int, int>>& sizes) {
    constexpr std::size_t kMaxPixels = 8u * 1024 * 1024;
    std::size_t total = 0;
    for (auto [w, h] : sizes) {
        const auto n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
        if (n == 0 || n > kMaxPixels - total) throw FormatError("Bildgröße unplausibel");
        total += n;
    }

    const Bytes bin = unpack(requireChunk(chunks, "BIN").data);
    const Chunk* vga = findChunk(chunks, "VGA");
    const Chunk* amg = vga ? nullptr : findChunk(chunks, "AMG");
    if (!vga && !amg) throw FormatError("Chunk VGA oder AMG fehlt");
    const Bytes hi = unpack(vga ? vga->data : amg->data);
    if (bin.size() < (total + 1) / 2) throw FormatError("BIN: zu wenig Bilddaten");
    if (hi.size() < (vga ? (total + 1) / 2 : (total + 7) / 8))
        throw FormatError("VGA/AMG: zu wenig Bilddaten");

    auto nibble = [](const Bytes& b, std::size_t i) {
        return (i & 1) ? (b[i >> 1] & 0x0F) : (b[i >> 1] >> 4);
    };
    std::vector<Image> out;
    std::size_t i = 0;
    for (auto [w, h] : sizes) {
        Image im{w, h, Bytes(static_cast<std::size_t>(w) * static_cast<std::size_t>(h))};
        for (auto& px : im.pixels) {
            const int high = vga ? nibble(hi, i) : (hi[i >> 3] >> (7 - (i & 7))) & 1;
            px = static_cast<std::uint8_t>((high << 4) | nibble(bin, i));
            ++i;
        }
        out.push_back(std::move(im));
    }
    return out;
}

Image parseScr(ByteView file) {
    if (!hasSignature(file, "SCR")) throw FormatError("Keine Dynamix-SCR-Datei");
    return std::move(decode(parseChunks(file), {{320, 200}})[0]);
}

std::vector<Image> parseBmp(ByteView file) {
    if (!hasSignature(file, "BMP")) throw FormatError("Keine Dynamix-BMP-Datei");
    const auto chunks = parseChunks(file);
    Reader r(requireChunk(chunks, "INF").data, "INF");
    const std::size_t n = r.u16();
    if (n == 0) throw FormatError("BMP ohne Einzelbilder");
    std::vector<std::pair<int, int>> sizes(n);
    for (auto& s : sizes) s.first = r.u16();
    for (auto& s : sizes) s.second = r.u16();
    return decode(chunks, sizes);
}

std::vector<Image> parseImageFile(ByteView file) {
    if (hasSignature(file, "SCR")) return {parseScr(file)};
    return parseBmp(file);
}

std::vector<std::string> listImages(const GameData& g) {
    std::vector<std::string> r;
    for (const char* ext : {".SCR", ".BMP"})
        for (const auto& n : g.list(ext)) {
            const auto d = g.load(n);
            if (hasSignature(d, "SCR") || hasSignature(d, "BMP")) r.push_back(n);
        }
    return r;
}

std::uint8_t nearestColor(const Palette& p, Rgb c) {
    int best = 0, bestD = 1 << 30;
    for (int i = 0; i < 256; ++i) {
        const auto& q = p[static_cast<std::size_t>(i)];
        const int dr = q.r - c.r, dg = q.g - c.g, db = q.b - c.b;
        const int d = dr * dr * 3 + dg * dg * 6 + db * db;
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return static_cast<std::uint8_t>(best);
}

PaletteChoice defaultPalette(const GameData& g, const std::string& imageName) {
    const auto name = toUpper(imageName);
    const auto same = name.substr(0, name.rfind('.')) + ".PAL";
    if (g.has(same)) return {same, false};
    if (name == "CREDIT.SCR") return {"CREDITS.PAL", false};
    if (name == "HEADS.BMP") return {"PS.PAL", false};
    // ANNAHME: durch Vergleich aller 35 Paletten nach Augenschein gefunden.
    if (name == "CANVAS.SCR") return {"CANVPAL.PAL", true};
    if (name == "BRITBODY.BMP") return {"B-SALUTE.PAL", true};
    if (name == "GERMBODY.BMP") return {"G-SALUTE.PAL", true};
    if (name == "OFFICER.BMP") return {"PRECORD.PAL", true};
    // ANNAHME: Bedienelemente, sehen mit BARON.PAL und PS.PAL gleich aus.
    if (name == "ESNTL.BMP" || name == "PARTS.BMP") return {"PS.PAL", true};
    return {"BARON.PAL", false}; // Cockpit, Instrumente, Explosionen
}

} // namespace rb
