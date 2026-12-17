// Paletten, SCR- und BMP-Bilder (Dynamix-Format).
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
    Bytes pixels; // 1 Byte Farbindex je Pixel
};

Palette parsePalette(ByteView file);
Image parseScr(ByteView file);
std::vector<Image> parseBmp(ByteView file);
// Waehlt anhand der Kennung.
std::vector<Image> parseImageFile(ByteView file);

// Alle SCR- und BMP-Dateien mit gueltiger Kennung (INSTALL.SCR ist eine Batchdatei).
std::vector<std::string> listImages(const GameData& g);

// Naechstliegender Farbindex, fuer Einblendungen des Betrachters.
std::uint8_t nearestColor(const Palette& p, Rgb c);

struct PaletteChoice {
    std::string name;
    bool assumed = false; // true: Zuordnung nicht belegt (docs/OFFEN.md)
};
PaletteChoice defaultPalette(const GameData& g, const std::string& imageName);

} // namespace rb
