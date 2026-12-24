// Bildschirme der Oberflaeche. Bewusst ohne SDL, damit sie ohne Fenster pruefbar sind.
#pragma once
#include <array>
#include <memory>
#include <optional>
#include <utility>
#include <string>
#include <vector>

#include "app/config.h"
#include "app/joystick.h"
#include "audio/enginesound.h"
#include "formats/archive.h"
#include "formats/font.h"
#include "formats/image.h"
#include "render/framebuffer.h"
#include "render/raster.h"

namespace rb {

enum class Key { None, Left, Right, Up, Down, PageUp, PageDown, Home, Enter, Escape, Space, Backspace, Char, F2, F3 };

struct Input {
    enum Type { KeyDown, KeyUp, MouseMove, MouseDown, MouseUp, Wheel, MouseLeave } type = KeyDown;
    Key key = Key::None;
    char ch = 0;            // bei Key::Char, Grossbuchstabe oder Ziffer
    double x = 0, y = 0;    // Mausposition im Raster 320x200
    double dx = 0, dy = 0;  // Mausbewegung im selben Raster
    int button = 0;         // 1 = links, 3 = rechts
    double wheel = 0;       // positiv = nach vorn
};

// Ausgabe eines Bildschirms: 320x200 oder 1280x800 mit Palette.
struct Canvas {
    Framebuffer fb;
    Palette pal{};
    // Echtfarben 0x00RRGGBB, so gross wie fb; leer = Farben aus pal. Die Farbnummern in fb bleiben
    // auch mit Echtfarben die der Palettenausgabe (Tests vergleichen sie mit den Screenshots).
    std::vector<std::uint32_t> rgb;
    int scale() const { return fb.width / 320; }
};

class App;

class Screen {
public:
    virtual ~Screen() = default;
    virtual void input(const Input& in, App& app) = 0;
    virtual void update(double /*seconds*/) {}
    // Lage von Joystick und Pedalen, vor jedem update; nur der vorderste Bildschirm bekommt sie.
    virtual void steer(const StickState&) {}
    // true: laufend neu zeichnen. Sonst reicht es nach Eingaben und etwa 10-mal je Sekunde.
    virtual bool animating() const { return false; }
    // Motorklang, solange dieser Bildschirm vorn ist.
    virtual EngineTone engineTone() const { return {}; }
    // true: zeichnet den Mauszeiger des Originals selbst, der Systemzeiger wird ausgeblendet.
    virtual bool drawsCursor() const { return false; }
    // true nur beim Menue GRAPHICS OPTIONS (Taste G schliesst es wieder).
    virtual bool isGraphicsMenu() const { return false; }
    virtual void draw(Canvas& c) = 0;
};

class App {
public:
    explicit App(const GameData& g);

    const GameData& data;
    Font menuFont; // FONT2.FNT
    Font smallFont; // FONT3.FNT

    // Kamera von VIEW AIRPLANES. Belegt (Nutzer): Das Original behaelt sie beim Blaettern, die
    // Anfangsansicht gibt es erst nach einem Neustart des Spiels. Daher gehoert sie zur Sitzung.
    struct AirplaneCamera {
        double heading = 0; // Drehung durch Pfeilraute und ROTATE, Bogenmass
        double tilt = 0;    // Neigung durch die Pfeilraute, Bogenmass, positiv = Kamera hoeher
        double zoom = 1;    // Vergroesserung mit dem Mausrad (Wunsch des Nutzers)
    } airplaneCamera;
    // Blick in der Cockpitsicht (Taste C in VIEW AIRPLANES), leer = Ausgangsblick.
    std::optional<CockpitLook> cockpitLook;
    // Darstellung, eingestellt im Menue GRAPHICS OPTIONS (Taste G, Wunsch des Nutzers); gilt fuer
    // VIEW AIRPLANES und Famous Aces; im Fenster in grafik.ini gespeichert (Wunsch des Nutzers).
    // Hohe Aufloesung 1280x800 (das Original kennt nur 320x200).
    bool airplaneHighRes = false;
    // Himmelsfarben des Originals. Sonst ist der Himmel auf Wunsch des Nutzers dunkler.
    bool originalSky = false;
    // Echtfarben; sonst 256 Farben wie im Original.
    bool trueColor = true;
    // Verfeinerte Flugzeugmodelle (bisher die deutschen), sonst die Modelle des Originals.
    bool detailedModels = true;
    // Texturierte Modelle in der Landschaft (bisher ein Hangar), sonst die Objekte des Originals.
    bool detailedScenery = true;
    // Ordner der texturierten Modelle (modelle neben der EXE); leer: keine (Tests der uebrigen Bilder).
    std::filesystem::path modelDir;
    // Datei, in der GRAPHICS OPTIONS die Darstellung bei jeder Aenderung speichert (grafik.ini neben
    // der EXE, nur im Fenster gesetzt); leer: nicht speichern (Befehle und Tests).
    std::filesystem::path graphicsFile;
    GraphicsSettings graphics() const { return {airplaneHighRes, originalSky, trueColor, detailedModels, detailedScenery}; }
    void setGraphics(const GraphicsSettings& s) {
        airplaneHighRes = s.highRes, originalSky = s.originalSky, trueColor = s.trueColor, detailedModels = s.detailedModels,
        detailedScenery = s.detailedScenery;
    }
    void graphicsChanged() const { saveGraphics(graphicsFile, graphics()); }

    void push(std::unique_ptr<Screen> s) { pending_ = std::move(s); }
    void pop() { popRequested_ = true; }
    // Schliesst GRAPHICS OPTIONS; der Bildschirm darunter erfaehrt die aktuelle Mauslage.
    void closeGraphicsMenu() { popRequested_ = true; resume_ = true; }
    void quit() { stack_.clear(); pending_.reset(); popRequested_ = false; quit_ = true; }
    std::size_t depth() const { return stack_.size(); } // offene Bildschirme uebereinander
    bool running() const { return !quit_ && !stack_.empty(); }

    void input(const Input& in);
    void update(double seconds) { if (running()) stack_.back()->update(seconds); }
    void steer(const StickState& s) { if (running()) stack_.back()->steer(s); }
    bool animating() const { return running() && stack_.back()->animating(); }
    EngineTone engineTone() const { return running() ? stack_.back()->engineTone() : EngineTone{}; }
    bool drawsCursor() const { return running() && stack_.back()->drawsCursor(); }
    // Bildschirme setzen den Mauszeiger (Raster 320x200); das Fenster holt den Wunsch ab.
    void warpMouse(double x, double y) { warp_ = std::pair{x, y}; }
    std::optional<std::pair<double, double>> takeMouseWarp() { return std::exchange(warp_, std::nullopt); }
    void draw(Canvas& c) {
        c.rgb.clear();
        if (running()) stack_.back()->draw(c);
    }
    void applyChanges();

private:
    std::vector<std::unique_ptr<Screen>> stack_;
    std::unique_ptr<Screen> pending_;
    bool popRequested_ = false, quit_ = false, resume_ = false;
    std::optional<std::pair<double, double>> warp_;
    std::optional<std::pair<double, double>> mouse_; // letzte Mauslage, leer = ausserhalb des Fensters
};

// Text mit Schatten; Koordinaten im Raster 320x200.
void label(Canvas& c, const Font& f, const std::string& s, int x, int y, Rgb color);
// Textzeilen auf dunklem Balken am unteren Bildrand.
void footer(Canvas& c, const Font& f, const std::vector<std::string>& lines);

std::unique_ptr<Screen> makeMainMenu(App& app);
std::unique_ptr<Screen> makeSingleMissionMenu(App& app);
// GRAPHICS OPTIONS (Wunsch des Nutzers): Radio-Knoepfe fuer die Darstellung, oeffnet mit Taste G.
std::unique_ptr<Screen> makeGraphicsMenu(App& app);
std::unique_ptr<Screen> makeImageViewer(App& app, const std::string& first = {});
std::unique_ptr<Screen> makeModelViewer(App& app, const std::string& first = {});
// VIEW AIRPLANES wie im Original: zuerst der Dialog VIEW WHOSE AIRPLANES? (ps_015).
std::unique_ptr<Screen> makeAirplaneChooser(App& app);
enum class AirForce { Central, Allied }; // German Air Service, Royal Flying Corps
// Flugzeuge einer Seite; first = Name aus FIGHTER.DAT, z. B. "Spad 7", waehlt auch die Seite.
std::unique_ptr<Screen> makeAirplaneViewer(App& app, const std::string& first = {});
// Zum Abgleich mit Screenshots: Lackierzonen und Kamera vorgeben.
struct AirplaneOptions {
    AirForce force = AirForce::Central; // gilt nur ohne first
    std::string first;
    std::optional<std::array<std::uint8_t, 6>> zones;
    // Drehung, Abstand, seitlich, Augenhoehe (Modellradien), Neigung, Brennweite, Licht x, Licht y
    std::optional<std::array<double, 8>> camera;
    std::optional<int> horizon; // Horizontzeile statt der Szene der Seite
    std::optional<int> marking; // Abzeichen-Gruppe (Schalter 2), -1 = keine
    std::optional<std::array<double, 6>> world; // Landschaftskamera: Auge x, y, z, Blickrichtung, Brennweite, Drehabstand
    bool noLandscape = false;   // ohne Landschaft (zum Abgleich der Flugzeugkamera)
    bool level = false;         // waagrecht statt auf dem Sporn (zum Abgleich mit Dreiseitenansichten)
};
std::unique_ptr<Screen> makeAirplaneViewer(App& app, const AirplaneOptions& opt);
// Famous Aces: Liste der Asse (ps_017 bis ps_022) und die Flugzeuge eines Asses (ps_023 bis
// ps_027); ace = Nummer in ACE.DAT.
std::unique_ptr<Screen> makeAceList(App& app);
std::unique_ptr<Screen> makeAceViewer(App& app, std::size_t ace);

} // namespace rb
