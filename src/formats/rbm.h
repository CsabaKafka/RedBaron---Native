// RBM: our own format for textured airplane models (docs/FORMATS.md). The files contain no original data; they are
// created from our own Blender models (model-sources/).
#pragma once
#include <array>
#include <string>
#include <vector>

#include "formats/bytes.h"
#include "formats/image.h"

namespace rb {

// Meters, x right, y toward the nose, z up.
struct RbmModel {
    using Point = std::array<float, 3>;
    struct Part {
        std::string name;
        Point pivot{}; // pivot (propeller, wheels, control surfaces)
        Point axis{};  // rotation axis, length 1; 0 = fixed. Right-handed screw
        float sweep = 0; // needle: travel from the first to the last scale value, radians; rotor: 0
    };
    struct Material {
        Rgb color;
        bool textured = false; // color from the texture instead of color
    };
    struct Group { // triangles of a part with one material: index[first] to index[first + count - 1]
        std::uint32_t part = 0, material = 0, first = 0, count = 0;
    };
    struct Wire { // rigging wire
        std::uint32_t part = 0, material = 0;
        Point a{}, b{};
        std::uint8_t sky = 255; // like RbmModel::sky
    };
    // end pose of a control ("Warp+"): shifts of the vertices and wire ends relative to the rest position
    struct Pose {
        struct Corner {
            std::uint32_t corner = 0;
            Point move{};
        };
        struct WireEnds {
            std::uint32_t wire = 0;
            Point a{}, b{};
        };
        std::string name;
        std::vector<Corner> corners;
        std::vector<WireEnds> wires;
    };
    std::vector<Part> parts;
    std::vector<Pose> poses;
    std::vector<Material> materials;
    std::vector<Group> groups;
    std::vector<Wire> wires;
    std::vector<Point> pos, nrm;           // per vertex; normals with length 1
    std::vector<std::array<float, 2>> uv;  // 0..1, v upward
    Bytes sky;                             // per vertex: share of open sky, 255 = no occlusion
    std::vector<std::uint32_t> index;      // every three form a triangle, counterclockwise seen from outside
    int texWidth = 0, texHeight = 0;
    Palette texPalette{};
    Bytes texels; // color numbers in texPalette, top row first
};

RbmModel parseRbm(ByteView d);

} // namespace rb
