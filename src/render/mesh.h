// Verfeinerte Flugzeugmodelle (Abweichung auf Wunsch des Nutzers, siehe docs/OFFEN.md): Aus der
// feinsten Detailstufe eines Originalmodells entsteht ein Netz mit mehr Flaechen. Der Rumpf wird rund
// (Fokker Eindecker nach der Dreiseitenansicht des Nutzers: vorn rund und unten flach, hinten ein
// Kasten nach dem Original; fuer den Dr. I vorbereitet: runde Motorhaube, dahinter der Kasten),
// Tragflaechen und Leitwerke bekommen ein Profil und damit Volumen, die Propellerhaube wird eine runde
// Spitze. Masse, Umrisse, Farben und Lackierzonen kommen aus dem Original; Kreuze und Abzeichen werden
// auf die neue Oberflaeche gelegt. Raeder werden rund, Streben Rohre mit Tropfenprofil, statt der
// Bogenstriche steht ein Propeller, Spanndraehte kommen hinzu. Die Formen (Querschnitt, Profil, Dicke)
// sind frei gewaehlt (ANNAHME), ausser bei Eindecker, Halberstadt, Albatros D. II und D. III, wo sie aus der Zeichnung kommen. Verfeinert
// werden vorerst Albatros D. II, D. III, der Eindecker und die Halberstadt D. II.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "formats/model.h"
#include "render/raster.h"

namespace rb {

struct MeshFace {
    std::vector<std::uint32_t> v; // Ecken (Index in Mesh::pos); 2 = Linie
    std::uint8_t color = 0;
    std::int8_t zone = -1;        // Lackierzone wie im Original
    std::int16_t switchId = -1;   // Schalter und Alternative wie im Original
    std::uint8_t group = 0;
    Vec3 facing;                  // nach aussen; Nullvektor = von beiden Seiten sichtbar
    bool smooth = false;          // Eckennormalen fuer weiche Schattierung
    double bias = 1.5;            // Tiefenversatz wie in Raster::polygon
    bool wire = false;            // Spanndraht: Linie immer 1 Pixel breit
    bool thin = false;            // Linie unter einer Strebe, ebenfalls 1 Pixel
};

struct MeshDisc {
    std::uint32_t center = 0;
    double radius = 0;
    std::uint8_t color = 0;
    std::int16_t switchId = -1;
    std::uint8_t group = 0;
};

struct Mesh {
    std::vector<Vec3> pos, nrm; // Modelleinheiten wie im Original (x quer, y zur Nase, z oben)
    std::vector<MeshFace> faces;
    std::vector<MeshDisc> discs;
    std::string report; // was erkannt wurde (Rumpf, Flaechen, Raeder ...), fuer --dump-model
};

// Netz fuer die feinste Detailstufe; ohne Ergebnis, wenn das Modell nicht passt (dann bleibt das
// Original). Eingeschaltet fuer die Modelle in kDetailedModels (mesh.cpp); force: auch andere.
std::optional<Mesh> remodel(const std::string& name, const Model& m, bool force = false);

} // namespace rb
