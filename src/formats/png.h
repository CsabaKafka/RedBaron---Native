// Schreibt PNG mit 8-Bit-Palette, damit die Farbindizes erhalten bleiben, oder in Echtfarben.
#pragma once
#include <filesystem>

#include "formats/image.h"

namespace rb {

Bytes encodePng(int width, int height, ByteView pixels, const Palette& pal);
void writePng(const std::filesystem::path& file, int width, int height, ByteView pixels, const Palette& pal);
// Echtfarben: pixels = 0x00RRGGBB je Pixel.
Bytes encodePngRgb(int width, int height, const std::vector<std::uint32_t>& pixels);
void writePngRgb(const std::filesystem::path& file, int width, int height, const std::vector<std::uint32_t>& pixels);

} // namespace rb
