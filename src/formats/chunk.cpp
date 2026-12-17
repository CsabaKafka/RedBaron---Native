#include "formats/chunk.h"

#include <cstring>

namespace rb {

// Groesstes Original ist unter 1 MB; schuetzt vor unsinnigen Groessen in defekten Dateien.
constexpr std::size_t kMaxUnpacked = 16u * 1024 * 1024;

std::vector<Chunk> parseChunks(ByteView file) {
    std::vector<Chunk> out;
    std::size_t p = 0;
    while (p < file.size()) {
        auto head = slice(file, p, 8, "Chunk-Kopf");
        if (head[3] != ':') throw FormatError("Kein Chunk an Position " + std::to_string(p));
        std::string id(reinterpret_cast<const char*>(head.data()), 3);
        const auto size = u32At(head, 4, "Chunk-Kopf");
        p += 8;
        if (size & 0x80000000u) continue; // Behaelter: nur Kopf ueberspringen
        out.push_back({id, slice(file, p, size, "Chunk-Daten")});
        p += size;
    }
    return out;
}

const Chunk* findChunk(const std::vector<Chunk>& c, const std::string& id) {
    for (const auto& k : c)
        if (k.id == id) return &k;
    return nullptr;
}

const Chunk& requireChunk(const std::vector<Chunk>& c, const std::string& id) {
    if (auto* k = findChunk(c, id)) return *k;
    throw FormatError("Chunk " + id + " fehlt");
}

bool hasSignature(ByteView f, const char* id3) {
    return f.size() >= 4 && std::memcmp(f.data(), id3, 3) == 0 && f[3] == ':';
}

Bytes unpack(ByteView packed) {
    Reader r(packed, "Gepackte Daten");
    const auto method = r.u8();
    const std::size_t size = r.u32();
    if (size > kMaxUnpacked) throw FormatError("Entpackte Größe unplausibel");
    auto src = r.bytes(r.remaining());
    switch (method) {
    case 0: {
        auto s = slice(src, 0, size, "Unkomprimierte Daten");
        return Bytes(s.begin(), s.end());
    }
    case 1: return unpackRle(src, size);
    case 2: return unpackLzw(src, size);
    default: throw FormatError("Unbekanntes Packverfahren " + std::to_string(method));
    }
}

Bytes unpackRle(ByteView src, std::size_t size) {
    Reader r(src, "RLE");
    Bytes out;
    out.reserve(size);
    while (out.size() < size) {
        const auto c = r.u8();
        const std::size_t n = (c & 0x80) ? (c & 0x7F) : c;
        if (n > size - out.size()) throw FormatError("RLE: zu viele Daten");
        if (c & 0x80) {
            out.insert(out.end(), n, r.u8());
        } else {
            auto s = r.bytes(n);
            out.insert(out.end(), s.begin(), s.end());
        }
    }
    return out;
}

Bytes unpackLzw(ByteView src, std::size_t size) {
    constexpr unsigned kReset = 256, kMaxWidth = 12;
    constexpr std::size_t kMaxTable = 4096;

    std::vector<Bytes> table;
    unsigned width = 9;
    std::size_t block = 0; // Bits seit der letzten Blockgrenze (Block = width Bytes)
    bool full = false;
    Bytes cur;
    auto reset = [&] {
        table.assign(257, {});
        for (unsigned i = 0; i < 256; ++i) table[i] = {static_cast<std::uint8_t>(i)};
        width = 9;
        block = 0;
        full = false;
        cur.clear();
    };
    reset();

    std::size_t bitPos = 0;
    const std::size_t bitEnd = src.size() * 8;
    Bytes out;
    out.reserve(size);
    while (out.size() < size) {
        if (width > bitEnd - bitPos) throw FormatError("LZW: Daten enden zu früh");
        unsigned c = 0;
        for (unsigned i = 0; i < width; ++i, ++bitPos)
            c |= ((src[bitPos >> 3] >> (bitPos & 7)) & 1u) << i;
        block += width;
        if (block >= width * 8) block -= width * 8;

        if (c == kReset) {
            // Der Encoder fuellt den angefangenen Block auf: Rest ueberspringen.
            if (block > 0) {
                const std::size_t skip = width * 8 - block;
                if (skip > bitEnd - bitPos) throw FormatError("LZW: Daten enden zu früh");
                bitPos += skip;
            }
            reset();
            continue;
        }

        Bytes e;
        if (c >= table.size()) {
            if (c > table.size() || cur.empty()) throw FormatError("LZW: ungültiger Code");
            e = cur;
            e.push_back(cur[0]);
        } else {
            e = table[c];
        }
        if (e.size() > size - out.size()) throw FormatError("LZW: zu viele Daten");
        out.insert(out.end(), e.begin(), e.end());

        if (!cur.empty() && !full) {
            if (table.size() == kMaxTable) {
                full = true;
            } else {
                cur.push_back(e[0]);
                table.push_back(std::move(cur));
                if (table.size() == (std::size_t{1} << width) && width < kMaxWidth) {
                    ++width;
                    block = 0;
                }
            }
        }
        cur = std::move(e);
    }
    return out;
}

} // namespace rb
