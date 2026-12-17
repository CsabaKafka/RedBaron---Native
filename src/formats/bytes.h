// Grundlage aller Leser: Zugriff auf Bytes nur mit Bereichspruefung.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace rb {

using Bytes = std::vector<std::uint8_t>;
using ByteView = std::span<const std::uint8_t>;

// Defekte oder unerwartete Daten. Wird von der Oberflaeche als Meldung gezeigt.
class FormatError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Teilbereich mit Pruefung (span::subspan prueft nicht).
ByteView slice(ByteView d, std::size_t offset, std::size_t length, const char* what);

// Little Endian, feste Position.
std::uint8_t u8At(ByteView d, std::size_t offset, const char* what);
std::uint16_t u16At(ByteView d, std::size_t offset, const char* what);
std::int16_t s16At(ByteView d, std::size_t offset, const char* what);
std::uint32_t u32At(ByteView d, std::size_t offset, const char* what);

// Fortlaufendes Lesen.
class Reader {
public:
    explicit Reader(ByteView data, const char* what) : d_(data), what_(what) {}
    std::uint8_t u8() { auto v = u8At(d_, p_, what_); p_ += 1; return v; }
    std::uint16_t u16() { auto v = u16At(d_, p_, what_); p_ += 2; return v; }
    std::uint32_t u32() { auto v = u32At(d_, p_, what_); p_ += 4; return v; }
    ByteView bytes(std::size_t n) { auto v = slice(d_, p_, n, what_); p_ += n; return v; }
    // Feld fester Laenge mit nullterminiertem Namen.
    std::string fixedName(std::size_t n);
    void skip(std::size_t n) { (void)bytes(n); }
    std::size_t remaining() const { return d_.size() - p_; }

private:
    ByteView d_;
    const char* what_;
    std::size_t p_ = 0;
};

// CRC32 wie zlib.
std::uint32_t crc32(ByteView d);

std::string toUpper(std::string s);

} // namespace rb
