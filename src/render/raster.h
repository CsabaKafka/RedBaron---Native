// Software-Rasterizer: einfarbige Flaechen mit Z-Buffer. Ausgabe sind Palettenfarben.
#pragma once
#include <array>
#include <vector>

#include "formats/model.h"
#include "render/framebuffer.h"

namespace rb {

struct Vec3 {
    double x = 0, y = 0, z = 0;
};
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Punkte in Kamerakoordinaten: x rechts, y Blickrichtung, z oben.
class Raster {
public:
    // pixelAspect: Hoehe eines Pixels geteilt durch seine Breite (1,2 im Original).
    Raster(Framebuffer& fb, double focal, double pixelAspect = 1.2);

    // Neues Bauteil: Hoheitszeichen werden nur auf Flaechen desselben Bauteils angehoben.
    double decalBias = 0;
    void beginPart() { owners_.push_back({}); partStart_ = owners_.size(); }

    // bias in Modelleinheiten: so weit darf eine spaeter gezeichnete Flaeche hinter der
    // vorhandenen liegen und sie trotzdem ueberdecken. Bei fast parallelen Flaechen desselben
    // Bauteils gilt decalBias (Hoheitszeichen auf leicht gewoelbten Tragflaechen).
    void polygon(const std::vector<Vec3>& pts, std::uint8_t color, double bias);
    void line(Vec3 a, Vec3 b, std::uint8_t color, double bias, int thickness);
    // Ist das Polygon im Bild schmaler als ein Pixel, also von der Kante gesehen?
    bool isSliver(const std::vector<Vec3>& pts) const;
    void disc(Vec3 center, double radius, std::uint8_t color, double bias);

private:
    struct P2 {
        double x, y, w; // w = 1/Tiefe
    };
    P2 project(Vec3 v) const;
    void plot(int x, int y, double w, std::uint8_t c, double bias);

    Framebuffer& fb_;
    std::vector<float> depth_;
    std::vector<std::uint32_t> owner_; // Index in owners_ je Pixel, 0 = keiner
    std::vector<Vec3> owners_{Vec3{}};  // zum Betrachter zeigende Normale je Flaeche
    std::size_t partStart_ = 1;
    double fx_, fy_;
};

struct ModelView {
    double yaw = 0, pitch = 0; // Bogenmass
    double distance = 4;       // in Modellradien
    std::size_t detail = 0;
    // Gewaehlte Alternative je Schalter: Propellerphase, Tragwerk, Abzeichen
    std::array<int, 3> state{0, 0, 0};
    bool wireframe = false;
    double pixelAspect = 1.2;  // 1,0 fuer Ausgabe mit quadratischen Pixeln
    std::array<std::uint8_t, 6> zoneColors = kZonePlaceholder;
};

void renderModel(Framebuffer& fb, const Model& m, const ModelView& v);

} // namespace rb
