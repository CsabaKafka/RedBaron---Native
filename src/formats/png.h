// Schreibt PNG mit 8-Bit-Palette, damit die Farbindizes erhalten bleiben.
#pragma once
#include <filesystem>

#include "formats/image.h"

namespace rb {

Bytes encodePng(int width, int height, ByteView pixels, const Palette& pal);
void writePng(const std::filesystem::path& file, int width, int height, ByteView pixels, const Palette& pal);

} // namespace rb
