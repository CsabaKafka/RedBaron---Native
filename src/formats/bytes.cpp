#include "formats/bytes.h"

#include <array>

namespace rb {

ByteView slice(ByteView d, std::size_t offset, std::size_t length, const char* what) {
    if (offset > d.size() || length > d.size() - offset)
        throw FormatError(std::string(what) + ": access beyond the end of the file (offset " +
                          std::to_string(offset) + ", length " + std::to_string(length) +
                          ", available " + std::to_string(d.size()) + ")");
    return d.subspan(offset, length);
}

std::uint8_t u8At(ByteView d, std::size_t o, const char* what) { return slice(d, o, 1, what)[0]; }

std::uint16_t u16At(ByteView d, std::size_t o, const char* what) {
    auto s = slice(d, o, 2, what);
    return static_cast<std::uint16_t>(s[0] | (s[1] << 8));
}

std::int16_t s16At(ByteView d, std::size_t o, const char* what) {
    return static_cast<std::int16_t>(u16At(d, o, what));
}

std::uint32_t u32At(ByteView d, std::size_t o, const char* what) {
    auto s = slice(d, o, 4, what);
    return std::uint32_t{s[0]} | (std::uint32_t{s[1]} << 8) | (std::uint32_t{s[2]} << 16) |
           (std::uint32_t{s[3]} << 24);
}

std::string Reader::fixedName(std::size_t n) {
    auto s = bytes(n);
    std::string r;
    for (auto c : s) {
        if (c == 0) return r;
        if (c < 0x20 || c > 0x7E) break;
        r.push_back(static_cast<char>(c));
    }
    throw FormatError(std::string(what_) + ": invalid file name");
}

std::uint32_t crc32(ByteView d) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t crc = 0xFFFFFFFFu;
    for (auto b : d) crc = table[(crc ^ b) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

std::string toUpper(std::string s) {
    for (auto& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return s;
}

} // namespace rb
