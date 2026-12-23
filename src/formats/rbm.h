// RBM: eigenes Format fuer texturierte Flugzeugmodelle (docs/FORMATE.md). Die Dateien enthalten keine
// Originaldaten; sie entstehen aus den Blender-Modellen des Nutzers.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "formats/bytes.h"
#include "formats/image.h"

namespace rb {

// Meter, x rechts, y zur Nase, z oben.
struct RbmModel {
    using Point = std::array<float, 3>;
    struct Part {
        std::string name;
        Point pivot{}; // Drehpunkt (Propeller, Raeder, Ruder)
        Point axis{};  // Drehachse, Laenge 1; 0 = fest. Rechtsschraube
        float sweep = 0; // Zeiger: Ausschlag vom ersten bis zum letzten Skalenwert, Bogenmass; Rotor: 0
    };
    struct Material {
        Rgb color;
        bool textured = false; // Farbe aus der Textur statt color
    };
    struct Group { // Dreiecke eines Teils mit einem Werkstoff: index[first] bis index[first + count - 1]
        std::uint32_t part = 0, material = 0, first = 0, count = 0;
    };
    struct Wire { // Spanndraht
        std::uint32_t part = 0, material = 0;
        Point a{}, b{};
        std::uint8_t sky = 255; // wie RbmModel::sky
    };
    // Endstellung einer Steuerung ("Verwindung+"): Wege der Ecken und Drahtenden gegen die Ruhelage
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
    std::vector<Point> pos, nrm;           // je Ecke; Normalen mit Laenge 1
    std::vector<std::array<float, 2>> uv;  // 0..1, v nach oben
    Bytes sky;                             // je Ecke: Anteil des freien Himmels, 255 = unverschattet
    std::vector<std::uint32_t> index;      // je drei ein Dreieck, von aussen gesehen gegen den Uhrzeigersinn
    int texWidth = 0, texHeight = 0;
    Palette texPalette{};
    Bytes texels; // Farbnummern in texPalette, oberste Zeile zuerst
};

RbmModel parseRbm(ByteView d);

} // namespace rb
