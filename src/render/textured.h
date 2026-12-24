// Texturiertes Flugzeugmodell (RBM) fertig zum Zeichnen: auf die Groesse des Originalmodells gebracht,
// Textur mit Verkleinerungsstufen, Zuordnung zu den 256 Farben des Spiels.
#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "formats/model.h"
#include "formats/rbm.h"
#include "render/raster.h"

namespace rb {

// Textur mit halbierten Stufen; Stufe 0 ist die volle Groesse.
class Texture {
public:
    Texture() = default;
    Texture(int width, int height, std::vector<Rgb> px);
    // u, v von 0 bis 1, v nach oben; zwischen den vier naechsten Bildpunkten gemittelt.
    Rgb sample(double u, double v, int level) const;
    // Stufe, bei der ein Dreieck dieser Flaeche (UV) auf so vielen Pixeln etwa einen Bildpunkt je
    // Pixel zeigt.
    int levelFor(double uvArea, double pixelArea) const;
    int levels() const { return static_cast<int>(mips_.size()); }

private:
    struct Level {
        int w = 0, h = 0;
        std::vector<Rgb> px;
    };
    std::vector<Level> mips_;
};

// Stellung der beweglichen Teile; alles 0 = Ruhelage, wie das Modell in der Datei steht.
struct MotionState {
    double rotor = 0;     // Drehwinkel von Motor und Propeller, Bogenmass, vom Piloten aus im Uhrzeigersinn
    double blur = 0;      // 0: Blaetter einzeln, 1: nur noch die durchscheinende Kreisflaeche
    double warp = 0;      // -1..1, 1 = Rolle rechts (Verwindung)
    double elevator = 0;  // -1..1, 1 = gezogen
    double rudder = 0;    // -1..1, 1 = rechts; Pedale und Seile gehen mit
    double compass = 0;   // Kompassrose, Bogenmass, von oben gesehen im Uhrzeigersinn
    double pressure = 0;  // Manometer, Anteil der Skala (kann leicht zittern)
    double altitude = 0;  // Hoehenmesser, Anteil der Skala
    double flash = 0;     // Muendungsfeuer des MG, 1 = eben abgefeuert, 0 = keins
    std::uint32_t shot = 0; // Nummer des Schusses; gibt dem Feuer jedes Mal eine andere Form
    bool operator==(const MotionState&) const = default;
};

struct TexturedMesh {
    struct Group {
        std::size_t first = 0, count = 0; // in index
        Rgb color;
        bool textured = false;
        bool rotor = false; // gehoert zu Motor oder Propeller
    };
    struct Wire {
        Vec3 a, b;
        Rgb color;
    };
    std::vector<Vec3> pos, nrm; // Modelleinheiten wie im Original (x quer, y zur Nase, z oben)
    std::vector<std::array<float, 2>> uv;
    std::vector<float> light; // je Ecke: Faktor der Helligkeit durch Verschattung, 1 = im Freien
    std::vector<std::uint32_t> index;
    std::vector<Group> groups;
    std::vector<Wire> wires;
    Texture texture;
    // Kreisflaeche des schnell drehenden Rotors: Ringe, deren Deckkraft der Anteil der Blaetter (oder
    // Zylinder) am Umfang ist, also der Anteil der Zeit, in der sie dort stehen.
    struct SweptFace {
        std::array<Vec3, 3> p;
        Vec3 normal;    // nach vorn; von hinten gilt die Gegenrichtung
        Rgb color;
        double alpha = 0;
    };
    std::vector<SweptFace> swept; // hintere Flaechen zuerst
    double rotorBlur = 0;         // siehe MotionState::blur

    std::vector<Vec3> muzzles;    // Muendungen: vorderstes Ende der Teile "MG" oder "MG_...", je MG ein Teil
    std::vector<SweptFace> flash; // Muendungsfeuer in dieser Stellung, leuchtet selbst; leer = keins

    bool hasRotor() const { return !swept.empty(); }
    // Bringt pos, nrm und wires in die Stellung s. Immer aus der Ruhelage gerechnet.
    void setMotion(const MotionState& s);
    // Lage in Ruhe; daraus kommen Bodenhoehe und Neigung, damit das Flugzeug beim Steuern ruhig steht.
    const std::vector<Vec3>& restPos() const { return rest_.empty() ? pos : rest_; }

    double unitsPerMeter = 1;
    std::optional<Vec3> eye; // Augpunkt des Piloten (Teil "Pilotenauge"), wenn das Modell ein Cockpit hat

private:
    friend TexturedMesh fitToOriginal(const RbmModel& m, const Model& original);
    struct Turning {
        Vec3 pivot, axis;
        double sweep = 0;
        std::string name;
        std::vector<std::uint32_t> corners;
        std::vector<std::array<std::uint32_t, 3>> front; // Dreiecke, die in Richtung der Achse zeigen
    };
    struct Pose {
        struct Corner {
            std::uint32_t corner;
            Vec3 move;
        };
        struct WireEnds {
            std::uint32_t wire;
            Vec3 a, b;
        };
        std::vector<Corner> corners;
        std::vector<WireEnds> wires;
    };
    void buildSwept();
    void buildFlash(double strength, std::uint32_t shot);
    void applyPose(const Pose& p, double amount);

    std::vector<Vec3> rest_, restNrm_;
    std::vector<Wire> restWires_;
    std::vector<Turning> turning_;
    std::array<Pose, 6> poses_; // Verwindung +/-, Hoehenruder +/-, Seitenruder +/-
};

// Groesse und Lage nach dem Originalmodell: gleiche Laenge, Nase an derselben Stelle, Raeder auf
// derselben Hoehe. Das Modell wird nicht verzerrt; die Spannweite kann daher vom Spiel abweichen
// (Entscheidung des Nutzers, siehe docs/OFFEN.md).
TexturedMesh fitToOriginal(const RbmModel& m, const Model& original);

// Modell fuer ein Objekt der Landschaft: Ursprung und Achsen wie das Originalobjekt, 64 Einheiten je Meter wie
// beim Fokker Eindecker (461 Einheiten auf 7,2 m). ANNAHME: 1 Modelleinheit = 1 Einheit der Landschaft.
inline constexpr double kSceneryUnitsPerMeter = 64;
TexturedMesh sceneryMesh(const RbmModel& m);

// Naechste Farbe der Palette je RGB-Wert (5 Bit je Kanal), ohne die Himmelsfarben 48 bis 63.
class ColorMatch {
public:
    explicit ColorMatch(const Palette& pal);
    std::uint8_t operator()(Rgb c) const { return table_[(c.r >> 3) << 10 | (c.g >> 3) << 5 | (c.b >> 3)]; }
    // Mit festem 4x4-Punktraster: mischt Toene, die der Palette fehlen (Beige der Bespannung).
    std::uint8_t dithered(Rgb c, int x, int y) const {
        constexpr int bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        const int d = (2 * bayer[(y & 3) * 4 + (x & 3)] - 15) * kDither / 16;
        auto ch = [d](std::uint8_t v) { return static_cast<std::uint8_t>(std::clamp(v + d, 0, 255)); };
        return (*this)({ch(c.r), ch(c.g), ch(c.b)});
    }

    // Punktraster fuer durchscheinende Flaechen: deckt den Anteil alpha der Bildpunkte.
    static bool covers(double alpha, int x, int y) {
        constexpr int bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        return alpha * 16 > bayer[(y & 3) * 4 + (x & 3)] + 0.5;
    }

private:
    static constexpr int kDither = 20; // groesster Ausschlag je Kanal (ANNAHME, nach Augenschein)
    Bytes table_;
};

} // namespace rb
