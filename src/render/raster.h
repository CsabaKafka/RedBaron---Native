// Software-Rasterizer: einfarbige Flaechen mit Z-Buffer. Ausgabe sind Palettenfarben, auf Wunsch
// zusaetzlich Echtfarben (TrueColor).
#pragma once
#include <array>
#include <optional>
#include <vector>

#include "formats/image.h"
#include "formats/model.h"
#include "formats/world.h"
#include "render/framebuffer.h"

namespace rb {

struct Vec3 {
    double x = 0, y = 0, z = 0;
};
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator*(Vec3 a, double f) { return {a.x * f, a.y * f, a.z * f}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 normalized(Vec3 a); // Laenge 1, Nullvektor bleibt
struct Mesh;
struct TexturedMesh;
class Texture;
class ColorMatch;

// Echtfarben (Abweichung auf Wunsch des Nutzers, siehe docs/OFFEN.md): Neben den Farbnummern
// entsteht ein Bild in RGB. Flaechen werden nach dem Lichteinfall heller oder dunkler, die Landschaft
// verschwimmt mit der Entfernung im Dunst, der Schatten dunkelt den Grund ab, statt ihn schwarz zu
// faerben. Alle Werte sind frei gewaehlt (ANNAHME), nach Augenschein eingestellt.
struct RgbImage {
    int width = 0, height = 0;
    std::vector<Rgb> px;
    void resize(int w, int h) {
        width = w;
        height = h;
        px.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), Rgb{});
    }
};

struct TrueColor {
    const Palette* pal = nullptr;
    RgbImage* out = nullptr;     // gleiche Groesse wie das Framebuffer der Szene
    double ambient = 0.82;       // Helligkeit einer Flaeche ohne Sonnenlicht
    double diffuse = 0.38;       // dazu bei senkrechtem Sonnenlicht
    double lineLight = 0.95;     // Linien und Kreise (ohne Normale)
    double shadow = 0.5;         // Helligkeit des Grunds im Schatten
    Rgb haze{};                  // Dunstfarbe (Himmel am Horizont)
    // Dunstanteil hazeMax * (1 - exp(-Tiefe / hazeDistance)), Tiefe in Einheiten der Landschaft.
    // Begrenzt, damit die sehr fernen Huegel (Massstab 2^7) sichtbar bleiben.
    double hazeDistance = 60000, hazeMax = 0.4;
    // Boden: nah Farbe 125, fern 119 (das Original zeigt 119 in den 3 Zeilen am Horizont, das sind
    // etwa 6000 Einheiten und mehr), Uebergang zwischen diesen Entfernungen.
    double farGroundFrom = 3500, farGroundTo = 6000;
};

Rgb scaled(Rgb c, double f);
Rgb mixed(Rgb a, Rgb b, double t); // t = 0: a, 1: b

// Punkte in Kamerakoordinaten: x rechts, y Blickrichtung, z oben.
class Raster {
public:
    // pixelAspect: Hoehe eines Pixels geteilt durch seine Breite (1,2 im Original).
    // Projektionsmitte (cx, cy) in Pixeln; ohne Angabe die Bildmitte.
    // Gezeichnet werden nur die Zeilen rowFrom bis rowTo - 1.
    Raster(Framebuffer& fb, double focal, double pixelAspect = 1.2, double cx = -1, double cy = -1, int rowFrom = 0,
           int rowTo = 1 << 30);
    // Liegt das Dreieck sicher ganz ausserhalb der gezeichneten Zeilen oder hinter dem Auge?
    bool misses(Vec3 a, Vec3 b, Vec3 c) const;

    // Neues Bauteil: Hoheitszeichen werden nur auf Flaechen desselben Bauteils angehoben.
    double decalBias = 0;
    void beginPart() { owners_.push_back({}); partStart_ = owners_.size(); }

    // bias in Modelleinheiten: so weit darf eine spaeter gezeichnete Flaeche hinter der
    // vorhandenen liegen und sie trotzdem ueberdecken. Bei fast parallelen Flaechen desselben
    // Bauteils gilt decalBias (Hoheitszeichen auf leicht gewoelbten Tragflaechen).
    // normals: Normale je Ecke in Kamerakoordinaten (Echtfarben: weiche Schattierung), sonst eben.
    void polygon(const std::vector<Vec3>& pts, std::uint8_t color, double bias, const std::vector<Vec3>* normals = nullptr);
    void line(Vec3 a, Vec3 b, std::uint8_t color, double bias, int thickness);
    // Ist das Polygon im Bild schmaler als ein Pixel, also von der Kante gesehen?
    bool isSliver(const std::vector<Vec3>& pts) const;
    void disc(Vec3 center, double radius, std::uint8_t color, double bias);

    // Echtfarben einschalten. light: Richtung zur Sonne in Kamerakoordinaten (Laenge 1);
    // haze: Dunst nach Tiefe (0 = keiner).
    void setTrueColor(const TrueColor* tc, Vec3 light, double haze);
    // Dreieck mit Textur oder Farbe und weicher Helligkeit je Ecke, fuer die texturierten Modelle.
    // Geschlossene Koerper, deshalb ohne Tiefenversatz. index: Farbnummer zu jedem RGB-Wert.
    struct Corner {
        Vec3 p;
        double u = 0, v = 0;
        double b = 1; // Helligkeit
    };
    // alpha < 1: durchscheinend, ueberdeckt spaeter Gezeichnetes nicht (daher zuletzt zeichnen); mit
    // Palettenfarben als Punktraster.
    void triangle(const std::array<Corner, 3>& t, const Texture* tex, Rgb color, const ColorMatch& index, double alpha = 1);
    void line(Vec3 a, Vec3 b, Rgb color, const ColorMatch& index, int thickness);
    // Schatten: In Echtfarben wird der Grund je Pixel einmal abgedunkelt.
    bool shadowMode = false;

private:
    struct P2 {
        double x, y, w; // w = 1/Tiefe
        double b = 1;   // Helligkeit (Echtfarben)
    };
    P2 project(Vec3 v, double b = 1) const;
    void lineBody(Vec3 a, Vec3 b, std::uint8_t color, double bias, int thickness);
    void plot(int x, int y, double w, std::uint8_t c, double bias, double b);

    Framebuffer& fb_;
    std::vector<float> depth_;
    std::vector<std::uint32_t> owner_; // Index in owners_ je Pixel, 0 = keiner
    std::vector<Vec3> owners_{Vec3{}};  // zum Betrachter zeigende Normale je Flaeche
    std::size_t partStart_ = 1;
    double fx_, fy_, cx_, cy_;
    int row0_, row1_;   // gezeichnete Zeilen; die Puffer fassen nur sie
    std::size_t first_; // Bildpunkt, bei dem die Puffer beginnen
    const TrueColor* tc_ = nullptr;
    Vec3 light_;
    double haze_ = 0;
    Rgb faceBase_;
    std::vector<std::uint8_t> shaded_; // im Schatten schon abgedunkelt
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

// Flugzeug am Boden mit Schatten, wie in VIEW AIRPLANES. Weltkoordinaten wie im Modell (z oben),
// der Boden liegt auf Hoehe der tiefsten Modellpunkte. Himmel und Boden zeichnet der Aufrufer
// (horizonRow). Alle Kamerawerte sind ANNAHMEN, nach dem Screenshot referenz/ps_004 eingestellt.
// Landschaft hinter dem Flugzeug (PTPLANE.TBL/.WLD). Welt: x, y waagerecht, z oben, Boden bei z = 0,
// Einheiten wie in der WLD. Die Landschaft hat eine eigene Kamera; das Flugzeug steht nicht in ihr.
struct Landscape {
    const std::vector<Model>* objects = nullptr;    // Verzeichnis der TBL
    const std::vector<WorldObject>* world = nullptr; // Aufstellung aus der WLD
    int side = 0;        // Schalter 0 der Objekte: 0 = deutsch, 1 = alliiert (Hangars, Fahne)
    double eyeX = 0, eyeY = 0, eyeZ = 0; // Augpunkt
    double yaw = 0;      // Blickrichtung, Bogenmass, 0 = +x, gegen den Uhrzeigersinn
    double focal = 0;    // Brennweite in Pixeln (Raster 320x200), 0 = wie beim Flugzeug
    double pivot = 0;    // Abstand vom Auge zum Drehpunkt in Blickrichtung (ROTATE)
    double turn = 0;     // Drehung durch den Nutzer, Bogenmass (wie GroundView::heading)
    double tilt = 0;     // Neigung durch den Nutzer, Bogenmass, positiv = nach unten
    // Texturierte Modelle (render/textured.h) an Stelle der Objekte mit derselben Nummer (Abweichung auf Wunsch
    // des Nutzers); ohne Ecken: Original. index gehoert dazu und passt zur Palette der Szene.
    const std::vector<TexturedMesh>* textured = nullptr;
    const ColorMatch* index = nullptr;
    // Wegfall-Regel des Originals (siehe drawLandscape). In der Cockpitsicht steht das Auge mitten in der
    // Landschaft, dort verschwaenden damit nahe Objekte beim Umsehen.
    bool originalCulling = true;
};

struct GroundView {
    const Landscape* landscape = nullptr;
    double heading = 0;           // Drehung des Flugzeugs um die Hochachse, Bogenmass
    // ANNAHME: Das Flugzeug steht auf Raedern und Sporn (ps_004): Die Nase wird angehoben, bis der
    // erste Punkt hinter dem tiefsten Punkt den Boden beruehrt.
    bool restOnTail = true;
    double distance = 3;          // Kamera vor der Modellmitte (waagerecht), in Modellradien
    double side = 0;              // Kamera seitlich verschoben, in Modellradien
    double height = 0.5;          // Augenhoehe ueber dem Boden, in Modellradien
    double pitch = 0.1;           // Blick nach unten, Bogenmass
    std::optional<Vec3> eye;      // Cockpitsicht: Augpunkt im Modell statt distance, side und height
    double focal = 320;           // Brennweite in Pixeln des Rasters 320x200
    double centerX = 160, centerY = 100; // Projektionsmitte im Raster 320x200
    Vec3 sun{-0.4, -0.5, -1};     // Lichtrichtung (nach unten), Welt fest, Flugzeug dreht sich
    std::uint8_t shadowColor = 64;
    std::size_t detail = 99;      // groesser als vorhanden = feinste Stufe
    std::array<int, 3> state{0, 0, 0};
    std::array<std::uint8_t, 6> zoneColors = kZonePlaceholder;
    double pixelAspect = 1.2;
    const TrueColor* color = nullptr; // Echtfarben, sonst nur Farbnummern
    // Verfeinertes Modell (render/mesh.h): ersetzt beim Zeichnen und beim Schatten die Detailstufe;
    // Bodenhoehe und Neigung kommen weiter aus dem Originalmodell.
    const Mesh* mesh = nullptr;
    // Texturiertes Modell (render/textured.h): geht mesh vor und steht auf den eigenen Raedern und dem
    // eigenen Sporn. index gehoert dazu und passt zur Palette der Szene.
    const TexturedMesh* textured = nullptr;
    const ColorMatch* index = nullptr;
    int rowFrom = 0, rowTo = 1 << 30; // nur diese Zeilen der Ausgabe zeichnen (siehe renderGroundSceneParallel)
};

// Cockpitsicht (Wunsch des Nutzers): Blick vom Platz des Piloten, im Flugzeug gemessen. yaw positiv = nach
// links, pitch positiv = nach oben (Bogenmass), focal in Pixeln des Rasters 320x200.
struct CockpitLook {
    double yaw = 0, pitch = 0, focal = 160;
};
// Szene dazu. outside: Aussenansicht, in der dasselbe Flugzeug steht (Drehung, Licht, Landschaft); land nimmt
// die Kamera der Landschaft auf und muss so lange bestehen wie das Ergebnis. Der Kopf bleibt aufrecht: Beim
// Blick zur Seite liegt der Horizont waagerecht, das auf dem Sporn stehende Flugzeug schraeg.
// ANNAHME: 1 Modelleinheit = 1 Einheit der Landschaft (Kameraabstand und -hoehe von Flugzeug und
// Landschaft passen in der Aussenansicht auf 7 % zusammen); das Flugzeug steht am Drehpunkt der Landschaft.
GroundView cockpitView(const TexturedMesh& t, const Model& m, const CockpitLook& look, const GroundView& outside, Landscape& land);

// Himmel in Baendern zu 4 Zeilen und einfarbiger Boden, Farbnummern des Originals (rows Zeilen im Raster 320x200).
void paintBands(Framebuffer& fb, int horizon, int rows);
// Zeile des Horizonts im Raster 320x200 (unendlich ferne Punkte des Bodens).
double horizonRow(const GroundView& v);
void renderGroundScene(Framebuffer& fb, const Model& m, const GroundView& v);
// Dasselbe Bild, in waagerechten Streifen auf mehrere Threads verteilt (Cockpitsicht: das ganze Bild ist nah).
void renderGroundSceneParallel(Framebuffer& fb, const Model& m, const GroundView& v);
// Echtfarben: Himmel als stufenloser Verlauf durch die Farben 63 (Horizont) bis 48, Boden nach
// Entfernung von 125 zu 119 und in den Dunst. Zeilen 0 bis rows-1 von tc.out.
void paintSkyAndGround(const TrueColor& tc, const GroundView& v, int rows);

} // namespace rb
