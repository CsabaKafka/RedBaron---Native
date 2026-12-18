// TBL-Einzelmodelle und CLG-Lackierung.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "formats/archive.h"
#include "formats/bytes.h"

namespace rb {

struct Point3 {
    std::int16_t x = 0, y = 0, z = 0; // x quer, y laengs (Nase +y), z oben
};

struct Face {
    std::size_t offset = 0; // Position in der TBL, Schluessel fuer CLG
    std::uint8_t flags = 0;
    std::uint8_t color1 = 0, color2 = 0; // Bedeutung von color2 offen
    std::int16_t normal = -1;            // Punktindex oder -1 (beidseitig sichtbar)
    std::int8_t zone = -1;               // Lackierzone 0..5 aus der CLG
    std::uint8_t group = 0;              // Nummer der Flaechengruppe im Bauteil
    std::vector<std::uint8_t> indices;   // 2 = Linie, ab 3 = Polygon
};

// ANNAHME: gefuellter Kreis, wahrscheinlich Pilotenkopf.
struct Disc {
    std::uint16_t radius = 0;
    std::uint8_t point = 0;
    std::uint8_t color = 0;
};

// Die Flaechengruppen eines Bauteils sind Alternativen, von denen genau eine gilt (aus den
// Daten erschlossen, siehe docs/FORMATE.md). switchId nennt den Schalter:
// 0 = Propellerphasen, 1 = Tragwerk heil/gebrochen, 2 = Kennzeichen einzelner Asse (an ps_028 bis ps_096 geprueft), -1 = immer Gruppe 0.
struct Part {
    std::int16_t switchId = -1; // in der Formatbeschreibung "Schadensgruppe"
    std::uint8_t groupCount = 0;
    std::vector<Point3> points;
    std::vector<Face> faces;
    std::vector<Disc> discs;
};

struct Detail {
    std::uint16_t threshold = 0;
    std::uint8_t flags = 0x40; // 0x40 bei Flugzeugen; 0x00 bei Bodenflaechen (ANNAHME: flach am Boden)
    std::vector<Part> parts;
    std::size_t faceCount() const; // alle Flaechen, auch die der Alternativen
};

struct Model {
    std::uint16_t radius = 0;
    std::uint8_t shift = 0;      // Punkte mal 2^shift ergeben Welteinheiten (Huegel 7, Flugzeuge 0)
    std::vector<Detail> details; // letzte = feinste Stufe; leer bei Platzhaltern
};

// Erstes u16 == 8 und folgende 6 Byte 0.
bool isSingleModel(ByteView file);
Model parseModel(ByteView file);
// Modell an einem DOS-Zeiger: alle Offsets zaehlen ab base (Segment * 16), der Kopf beginnt bei
// base + at. Ein Einzelmodell ist der Fall base 0, at 8.
Model parseModelAt(ByteView file, std::size_t base, std::size_t at);
// Sammlung (PTPLANE, TERR1-5, MISC): Verzeichnis aus (u16 Offset, u16 Segment) bis zum ersten Objekt.
std::vector<Model> parseModelCollection(ByteView file);

inline constexpr std::array<std::uint8_t, 6> kZonePlaceholder{0xC2, 0xFF, 0xCE, 0xD3, 0xF3, 0xE0};
using Livery = std::array<std::vector<std::size_t>, 6>; // Flaechenpositionen in der TBL

Livery parseLivery(ByteView file);
// Prueft Flags und Platzhalterfarbe und traegt die Zonen ein.
void applyLivery(Model& m, const Livery& l);

struct LoadedModel {
    std::string name; // ohne Endung
    Source source = Source::Volume;
    bool hasLivery = false;
    Model model;
};
// Die 34 Einzelmodelle der Stufe 1, ohne Endung.
std::vector<std::string> listModels(const GameData& g);
// TBL und CLG stammen immer aus derselben Quelle (wichtig bei FOKD7).
LoadedModel loadModel(const GameData& g, const std::string& name, Source s = Source::Auto);

} // namespace rb
