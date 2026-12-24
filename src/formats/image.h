// Palettes, SCR and BMP images (Dynamix format).
#pragma once
#include <array>
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

class GameData;

struct Rgb {
    std::uint8_t r = 0, g = 0, b = 0;
    bool operator==(const Rgb&) const = default;
};
using Palette = std::array<Rgb, 256>;

struct Image {
    int width = 0, height = 0;
    Bytes pixels; // 1 byte color index per pixel
};

Palette parsePalette(ByteView file);
Image parseScr(ByteView file);
std::vector<Image> parseBmp(ByteView file);
// Chooses by the tag.
std::vector<Image> parseImageFile(ByteView file);

// All SCR and BMP files with a valid tag (INSTALL.SCR is a batch file).
std::vector<std::string> listImages(const GameData& g);

// Nearest color index, for overlays of the viewer.
std::uint8_t nearestColor(const Palette& p, Rgb c);

struct PaletteChoice {
    std::string name;
    bool assumed = false; // true: assignment not confirmed (docs/OPEN.md)
};
PaletteChoice defaultPalette(const GameData& g, const std::string& imageName);

} // namespace rb
