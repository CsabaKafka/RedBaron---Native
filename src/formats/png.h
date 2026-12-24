// Writes PNG with an 8-bit palette so the color indices are preserved, or in true color.
#pragma once
#include <filesystem>

#include "formats/image.h"

namespace rb {

Bytes encodePng(int width, int height, ByteView pixels, const Palette& pal);
void writePng(const std::filesystem::path& file, int width, int height, ByteView pixels, const Palette& pal);
// True color: pixels = 0x00RRGGBB per pixel.
Bytes encodePngRgb(int width, int height, const std::vector<std::uint32_t>& pixels);
void writePngRgb(const std::filesystem::path& file, int width, int height, const std::vector<std::uint32_t>& pixels);

} // namespace rb
