// TBL single models and CLG liveries.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "formats/archive.h"
#include "formats/bytes.h"

namespace rb {

struct Point3 {
    std::int16_t x = 0, y = 0, z = 0; // x across, y along (nose +y), z up
};

struct Face {
    std::size_t offset = 0; // position in the TBL, key for CLG
    std::uint8_t flags = 0;
    std::uint8_t color1 = 0, color2 = 0; // meaning of color2 is open
    std::int16_t normal = -1;            // point index or -1 (visible from both sides)
    std::int8_t zone = -1;               // livery zone 0..5 from the CLG
    std::uint8_t group = 0;              // number of the face group within the part
    std::vector<std::uint8_t> indices;   // 2 = line, 3 and more = polygon
};

// ASSUMPTION: filled circle, probably the pilot's head.
struct Disc {
    std::uint16_t radius = 0;
    std::uint8_t point = 0;
    std::uint8_t color = 0;
};

// The face groups of a part are alternatives, exactly one of which applies (inferred from the data, see
// docs/FORMATS.md). switchId names the switch: 0 = propeller phases, 1 = airframe intact/broken, 2 = emblems of
// individual aces (checked with ps_028 to ps_096), -1 = always group 0.
struct Part {
    std::int16_t switchId = -1; // called "damage group" in the format description
    std::uint8_t groupCount = 0;
    std::vector<Point3> points;
    std::vector<Face> faces;
    std::vector<Disc> discs;
};

struct Detail {
    std::uint16_t threshold = 0;
    std::uint8_t flags = 0x40; // 0x40 for airplanes; 0x00 for ground areas (ASSUMPTION: flat on the ground)
    std::vector<Part> parts;
    std::size_t faceCount() const; // all faces, including those of the alternatives
};

struct Model {
    std::uint16_t radius = 0;
    std::uint8_t shift = 0;      // points times 2^shift give world units (hills 7, airplanes 0)
    std::vector<Detail> details; // last = finest level; empty for placeholders
};

// First u16 == 8 and the following 6 bytes 0.
bool isSingleModel(ByteView file);
Model parseModel(ByteView file);
// Model at a DOS pointer: all offsets count from base (segment * 16), the header starts at base + at. A single model is
// the case base 0, at 8.
Model parseModelAt(ByteView file, std::size_t base, std::size_t at);
// Collection (PTPLANE, TERR1-5, MISC): directory of (u16 offset, u16 segment) up to the first object.
std::vector<Model> parseModelCollection(ByteView file);

inline constexpr std::array<std::uint8_t, 6> kZonePlaceholder{0xC2, 0xFF, 0xCE, 0xD3, 0xF3, 0xE0};
using Livery = std::array<std::vector<std::size_t>, 6>; // face positions in the TBL

Livery parseLivery(ByteView file);
// Checks flags and placeholder color and enters the zones.
void applyLivery(Model& m, const Livery& l);

struct LoadedModel {
    std::string name; // without extension
    Source source = Source::Volume;
    bool hasLivery = false;
    Model model;
};
// The 34 single models, without extension.
std::vector<std::string> listModels(const GameData& g);
// TBL and CLG always come from the same source (important for FOKD7).
LoadedModel loadModel(const GameData& g, const std::string& name, Source s = Source::Auto);

} // namespace rb
