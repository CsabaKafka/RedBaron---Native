// VIEW AIRPLANES nach den DOSBox-Screenshots referenz/ps_004 bis ps_016.
// Zuerst fragt der Dialog VIEW WHOSE AIRPLANES? (ps_015, Palette PS.PAL) nach der Seite.
// Liste und Texte kommen aus FIGHTER.DAT und FTEXT.DAT, Modelle aus den TBL/CLG-Dateien, Palette
// FIGHTER.PAL, Zierteile aus PARTS.BMP. Rahmen, Leiste, Knoepfe und Pfeilraute sind aus dem
// Screenshot vermessen und werden in test_ui.cpp pixelgenau verglichen. Die Szene (Kamera,
// Boden, Schatten) ist nur angenaehert (ANNAHME, docs/OFFEN.md).
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "app/ui.h"
#include "app/aceliveries.h"
#include "app/cockpit.h"
#include "app/motion.h"
#include "formats/aces.h"
#include "formats/fighters.h"
#include "formats/model.h"
#include "formats/world.h"
#include "render/menustyle.h"
#include "render/mesh.h"
#include "render/raster.h"
#include "render/textured.h"

namespace rb {
namespace {

// ANNAHME: Zuordnung Name -> Modell und Seite ueber die Namen; die Dateien verweisen nicht
// aufeinander. Verglichen wird ohne Leerzeichen, weil FIGHTER.DAT im Volume "D.H.2" schreibt
// und die lose Datei "D. H. 2".
struct Known {
    const char* name;
    const char* model;
    AirForce side;
};

// Lackierzonen 0..5 je Modell, gemessen an der normalen Ansicht jedes Flugzeugs (ps_075 bis ps_096):
// Kamera an Umriss und Schatten angepasst, dann je Zone die haeufigste Farbe unter ihren Pixeln.
// Das Original schattiert je Flaeche (mehrere Toene einer Farbreihe je Zone); hier traegt jede Zone
// ihren haeufigsten Ton. ANNAHME: Nicht sichtbare Zonen tragen die Farbe mit den meisten Pixeln.
// Zone 2 (Oberseite oberer Fluegel) und 5 liegen vor dem Hintergrund und sind ohne dessen Ausblendung
// gemessen (siehe app/aceliveries.h).
struct Livery {
    const char* model;
    std::array<std::uint8_t, 6> zones;
};
constexpr Livery kLiveries[] = {
    {"FOKE3", {47, 47, 47, 47, 38, 47}}, // ps_075 Fokker Eindecker, Zone 1, 3, 5 nicht sichtbar
    {"HALBD2", {47, 38, 99, 94, 38, 38}}, // ps_076 Halberstadt D. II, Zone 1, 5 nicht sichtbar
    {"ALBA_D2", {23, 14, 79, 79, 14, 79}}, // ps_077 Albatros D. II, Zone 5 nicht sichtbar
    {"ALBA_D3", {79, 73, 23, 23, 72, 23}}, // ps_078 Albatros D. III, Zone 5 nicht sichtbar
    {"ALBA_D5", {23, 14, 79, 79, 12, 79}}, // ps_079 Albatros D. Va, Zone 5 nicht sichtbar
    {"PFALZ", {79, 73, 87, 79, 73, 79}}, // ps_080 Pfalz D. III, Zone 5 nicht sichtbar
    {"FOKDR1", {23, 79, 79, 79, 15, 79}}, // ps_081 Fokker Dr. I, Zone 1, 5 nicht sichtbar
    {"FOKD7", {111, 81, 111, 107, 102, 111}}, // ps_082 Fokker D. VII, Zone 5 nicht sichtbar
    {"SIEMENS", {43, 37, 95, 95, 38, 43}}, // ps_083 Siemens Schuckert, Zone 5 nicht sichtbar, Zone 4 = Rumpfseite
    {"FOKD8", {95, 89, 95, 95, 89, 95}}, // ps_084 Fokker D. VIII, Zone 3, 5 nicht sichtbar, Zone 4 = Rumpfseite
    {"NIEU11", {87, 87, 87, 87, 75, 87}}, // ps_085 Nieuport 11, Zone 1, 5 nicht sichtbar
    {"MORANE", {87, 87, 87, 87, 75, 87}}, // ps_086 Morane Bullet, Zone 3, 5 nicht sichtbar, Zone 0, 1 nur wenige Pixel am Leitwerk
    {"AIRCO", {75, 95, 99, 95, 90, 89}}, // ps_087 Airco D. H. 2, Zone 1 nicht sichtbar, Zone 4 und 5 = Gondel
    {"SOPPUP", {99, 90, 99, 95, 90, 95}}, // ps_088 Sopwith Pup, Zone 5 nicht sichtbar
    {"NIEUPORT", {87, 87, 87, 79, 75, 87}}, // ps_089 Nieuport 17, Zone 1, 5 nicht sichtbar
    {"SPAD_7", {99, 96, 99, 99, 93, 99}}, // ps_090 Spad 7, Zone 5 nicht sichtbar
    {"SOPTRI", {99, 94, 99, 95, 88, 99}}, // ps_091 Sopwith Triplane, Zone 5 nicht sichtbar, Zone 3 = mittlerer Fluegel
    {"SE5", {99, 90, 99, 95, 90, 90}}, // ps_092 S. E. 5a, Zone 5 = Motorhaube
    {"CAMEL", {99, 90, 99, 95, 99, 99}}, // ps_093 Sopwith Camel, Zone 5 nicht sichtbar
    {"SPAD_13", {99, 96, 99, 99, 93, 99}}, // ps_094 Spad 13, Zone 5 nicht sichtbar
    {"NIEU28", {99, 99, 99, 99, 88, 99}}, // ps_095 Nieuport 28, Zone 1, 5 nicht sichtbar
    {"SNIPE", {99, 90, 99, 95, 90, 95}}, // ps_096 Sopwith Snipe, Zone 5 nicht sichtbar
};

// Szene je Seite. Belegt (Nutzer): Beim Blaettern bleibt der Hintergrund exakt stehen, nur das
// Flugzeug wechselt; Horizont und Anfangsdrehung gehoeren also zur Seite, nicht zum Flugzeug.
// heading: Drehung der Anfangsansicht in Bogenmass, durch Umrissvergleich ermittelt.
// horizon: Zeile des Horizonts.
struct Scene {
    double heading;
    int horizon;
};
// Belegt (ps_075 bis ps_096): Beide Seiten zeigen das Flugzeug mit der Nase nach links vor Hangar und
// Fahne, deutsch mit Horizont 78 (ps_075 gleicht ps_006), alliiert mit 74. ps_004 und ps_005 zeigen
// eine gedrehte Kamera (die Drehung bleibt in der Sitzung erhalten). ANNAHME: Die alliierte Seite
// hat dieselbe Anfangsdrehung wie die deutsche (Umrissvergleich, Abweichung im Rahmen der Messung).
constexpr Scene kCentralScene{-0.8455, 78}; // Fokker Eindecker, ps_006 und ps_075
constexpr Scene kAlliedScene{-0.8455, 74};  // ps_085 bis ps_096
const Scene& sceneOf(AirForce f) { return f == AirForce::Central ? kCentralScene : kAlliedScene; }

constexpr Known kKnown[] = {
    {"MoraneBullet", "MORANE", AirForce::Allied},       {"AircoD.H.2", "AIRCO", AirForce::Allied},
    {"Nieuport17", "NIEUPORT", AirForce::Allied},       {"SopwithPup", "SOPPUP", AirForce::Allied},
    {"SopwithTriplane", "SOPTRI", AirForce::Allied},    {"Spad7", "SPAD_7", AirForce::Allied},
    {"S.E.5a", "SE5", AirForce::Allied},                {"SopwithCamel", "CAMEL", AirForce::Allied},
    {"Spad13", "SPAD_13", AirForce::Allied},            {"SopwithSnipe", "SNIPE", AirForce::Allied},
    {"Nieuport11", "NIEU11", AirForce::Allied},         {"Nieuport28", "NIEU28", AirForce::Allied},
    {"FokkerEindecker", "FOKE3", AirForce::Central},    {"AlbatrosD.II", "ALBA_D2", AirForce::Central},
    {"AlbatrosD.III", "ALBA_D3", AirForce::Central},    {"AlbatrosD.Va", "ALBA_D5", AirForce::Central},
    {"PfalzD.III", "PFALZ", AirForce::Central},         {"FokkerDr.I", "FOKDR1", AirForce::Central},
    {"FokkerD.VII", "FOKD7", AirForce::Central},        {"FokkerD.VIII", "FOKD8", AirForce::Central},
    {"HalberstadtD.II", "HALBD2", AirForce::Central},   {"SiemensSchuckert", "SIEMENS", AirForce::Central},
};

const Known* lookup(const std::string& name) {
    std::string key;
    for (char ch : name)
        if (ch != ' ') key += ch;
    for (const auto& k : kKnown)
        if (key == k.name) return &k;
    return nullptr;
}

// Pfeilraute: vier Rauten mit Radius 7. Pfeilmasken relativ zur Mitte, aus ps_004 abgelesen
// (Pixel mit Farbe 246 oder 252). Die Punkte am Rand der Raute stammen von den Nachbarrauten
// und werden beim Zeichnen ausgelassen.
struct Arrow {
    int cx, cy;
    std::vector<std::pair<int, int>> mask;
};
const std::array<Arrow, 4>& arrows() {
    static const std::array<Arrow, 4> a{{
        {35, 151, {{0, -2}, {-1, -1}, {0, -1}, {1, -1}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 0}, {-3, 1}, {-2, 1},
                   {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1}, {-1, 2}, {0, 2}, {1, 2}, {-1, 3}, {0, 3}, {1, 3}}},
        {27, 159, {{0, -2}, {-1, -1}, {0, -1}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 0}, {-3, 1}, {-2, 1}, {-1, 1},
                   {0, 1}, {1, 1}, {2, 1}, {-2, 2}, {-1, 2}, {0, 2}, {1, 2}, {2, 2}, {-1, 3}, {0, 3}, {0, 4}}},
        {43, 159, {{0, -2}, {0, -1}, {1, -1}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 0}, {-2, 1}, {-1, 1}, {0, 1},
                   {1, 1}, {2, 1}, {3, 1}, {-2, 2}, {-1, 2}, {0, 2}, {1, 2}, {2, 2}, {0, 3}, {1, 3}, {0, 4}}},
        {35, 167, {{-1, -2}, {0, -2}, {1, -2}, {-1, -1}, {0, -1}, {1, -1}, {-3, 0}, {-2, 0}, {-1, 0}, {0, 0}, {1, 0},
                   {2, 0}, {3, 0}, {-2, 1}, {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {-1, 2}, {0, 2}, {1, 2}, {0, 3}}},
    }};
    return a;
}
enum ArrowId { ArrowUp, ArrowLeft, ArrowRight, ArrowDown };

bool inDiamond(const Arrow& a, int x, int y) { return std::abs(x - a.cx) + std::abs(y - a.cy) <= 7; }

void drawArrow(Framebuffer& fb, const Arrow& a) {
    auto inMask = [&](int dx, int dy) {
        return std::find(a.mask.begin(), a.mask.end(), std::pair{dx, dy}) != a.mask.end();
    };
    for (int dy = -7; dy <= 7; ++dy)
        for (int dx = -7; dx <= 7; ++dx) {
            const int d = std::abs(dx) + std::abs(dy);
            if (d > 7) continue;
            std::uint8_t c;
            if (d == 7) {
                c = dy <= 0 ? 253 : 245;
            } else {
                const bool cur = inMask(dx, dy), below = inMask(dx, dy + 1);
                c = cur ? (below ? 246 : 252) : (below ? 243 : 249);
            }
            fb.put(a.cx + dx, a.cy + dy, c);
        }
}

struct Btn {
    Box box;
    const char* text;
};
// Die drei unteren Knoepfe wie in ps_004. ROTATE ist eine Ergaenzung (Wunsch des Nutzers) rechts
// neben dem dafuer verkleinerten Textfeld; die Pfeiltasten laufen in dieser Reihenfolge im Kreis.
constexpr std::array<Btn, 4> kButtons{{{{9, 178, 100, 195}, "PREVIOUS"},
                                       {{114, 178, 205, 195}, "NEXT"},
                                       {{219, 178, 310, 195}, "BACK"},
                                       {{258, 149, 310, 166}, "ROTATE"}}};
// Hat das Flugzeug ein Cockpit (texturiertes Modell mit Augpunkt), teilen sich ROTATE und COCKPIT den
// Platz neben dem Textfeld (Wunsch des Nutzers; Aufteilung ANNAHME).
constexpr std::array<Btn, 5> kCockpitButtons{{kButtons[0], kButtons[1], kButtons[2],
                                              {{258, 143, 310, 158}, "ROTATE"},
                                              {{258, 160, 310, 175}, "COCKPIT"}}};
enum ButtonId { Previous, Next, Continue, Rotate, Cockpit };

// Textfeld im Original (ps_004, ps_005): Rahmen (64,149)-(306,172), Text ab (67,152) in Farbe 248,
// Zeilenabstand 6, Umbruch bei 230 bis 232 Pixeln (belegt durch beide Screenshots).
// Abweichung (Wunsch des Nutzers): Fuer den Knopf ROTATE ist das Feld schmaler und dafuer eine
// Zeile hoeher; Rahmen, Farben und Zeilenabstand bleiben.
constexpr Box kTextBox{64, 143, 250, 172};
constexpr int kTextX = 67, kTextY = 146, kLineStep = 6;
constexpr int kWrapWidth = kTextBox.x1 - 2 - kTextX + 1; // bis zum Innenrand

constexpr int kSceneBottom = 139;
constexpr double kLandscapeFocal = 132.3; // Brennweite der Landschaft, siehe AirplaneViewer
// Pfeilraute im Original (ps_006 bis ps_013, Fokker Eindecker): Jeder Klick auf links/rechts laesst
// die Kamera um etwa 7,3 Grad um das Flugzeug kreisen (gemessen: 3 Klicks rechts = 7,1/13,8/21,9
// Grad), die Landschaft dreht mit; hoch/runter zoomen (ps_011: runter vergroessert den Abstand um
// den Faktor 1,21).
// Abweichung auf Wunsch des Nutzers, wie in der ersten Fassung: Die Kamera gleitet, solange ein
// Pfeil gedrueckt ist und der Mauszeiger darauf bleibt. Links/rechts kreist sie um das Flugzeug,
// hoch/runter faehrt sie auf einer Kreisbahn nach oben oder unten und blickt dabei weiter auf das
// Flugzeug; der Horizont wandert mit. Kein Zoom. ANNAHME (Werte der ersten Fassung): kreisen 1,5
// Bogenmass je Sekunde, heben/senken 0,5 Bogenmass je Sekunde von 0,1 unter bis 0,6 ueber der
// Anfangsneigung.
// Belegt (Nutzer): Die Kamera bleibt auch beim erneuten Oeffnen von VIEW AIRPLANES stehen, die
// Anfangsansicht gibt es nur nach dem Spielstart (App::airplaneCamera).
constexpr double kTurnSpeed = 1.5;
// Zoom mit dem Mausrad (Wunsch des Nutzers, nicht im Original): vergroessert das Bild um das Flugzeug.
// Stufe und Grenzen ANNAHME; die Stufe gleicht der Cockpitsicht.
constexpr double kZoomMin = 0.6, kZoomMax = 6, kZoomStep = 1.15;
constexpr double kTiltMin = -0.1, kTiltMax = 0.6, kTiltSpeed = 0.5;

// Wunsch des Nutzers: Flugzeuge ohne ausgewertete Screenshots tragen das britische Gruen, gemessen
// an den Ass-Flugzeugen Camel, Pup und Snipe (ps_060, ps_062, ps_064, ps_067, ps_071; S.E.5a bis auf
// die unsichtbare Zone 2 gleich). ANNAHME: Die Ass-Lackierung gleicht der normalen; gilt vorerst
// fuer alle Seiten.
constexpr std::array<std::uint8_t, 6> kDefaultZones{99, 90, 99, 95, 90, 90};

// Geschwindigkeit der Kamerafahrt mit ROTATE (Knopf oder Taste R), Bogenmass je Sekunde.
constexpr double kOrbitSpeed = 0.7;

// Abweichung auf Wunsch des Nutzers: Der Himmel ist dunkler, wie ein realer Himmel. Die Farben 48
// bis 63 (in FIGHTER.PAL ein blasser Verlauf von Graublau zu Grau) bekommen einen Verlauf von
// dunstigem Hellblau am Horizont (63) zu tiefem Blau oben (48). Die Farbnummern bleiben die des
// Originals, nur ihre RGB-Werte aendern sich; Flugzeuge, Landschaft und Rahmen benutzen 48 bis 63
// nicht (geprueft an allen Flugzeugmodellen und den gerenderten Bildschirmen). Taste H schaltet auf
// den Himmel des Originals um.
void darkenSky(Palette& p) {
    constexpr Rgb horizon{162, 182, 204}, top{70, 114, 176};
    for (int i = 48; i <= 63; ++i) {
        const double t = std::pow((63 - i) / 15.0, 0.8); // 0 am Horizont, 1 oben
        auto mix = [t](std::uint8_t a, std::uint8_t b) {
            return static_cast<std::uint8_t>(std::lround(a + (b - a) * t));
        };
        p[static_cast<std::size_t>(i)] = Rgb{mix(horizon.r, top.r), mix(horizon.g, top.g), mix(horizon.b, top.b)};
    }
}

Image loadCursor(const GameData& data) {
    const auto essentials = parseBmp(data.load("ESNTL.BMP"));
    if (essentials.empty()) throw FormatError("ESNTL.BMP: kein Mauszeiger enthalten");
    return essentials.front();
}

// Ein Bild des Betrachters: Eintrag in FIGHTER.DAT und der Text darunter.
struct ViewerEntry {
    std::size_t fighter = 0;
    std::string text;
    std::optional<std::array<std::uint8_t, 6>> zones; // eigene Lackierung (Famous Aces)
    int marking = -1; // Abzeichen-Gruppe des Modells (Schalter 2), -1 = keine
};

class AirplaneViewer : public Screen {
public:
    // fighters: FIGHTER.DAT/FTEXT.DAT; gezeigt werden die Flugzeuge der Seite force, sortiert nach
    // Einfuehrung (fighterListOrder). Belegt (ps_075 bis ps_096): German Air Service beginnt mit der
    // Fokker Eindecker, Royal Flying Corps mit der Nieuport 11.
    AirplaneViewer(App& app, std::vector<Fighter> fighters, AirForce force, const AirplaneOptions& opt,
                   std::vector<ViewerEntry> entries = {}, std::string title = {}, std::optional<Scene> scene = {})
        : font_(parseFont(app.data.load("FONT1.FNT"))), titleFont_(app.menuFont), textFont_(app.smallFont),
          pal_(parsePalette(app.data.load("FIGHTER.PAL"))), parts_(parseBmp(app.data.load("PARTS.BMP"))),
          fighters_(std::move(fighters)), data_(app.data), modelDir_(app.modelDir), options_(opt), force_(force), scene_(scene.value_or(sceneOf(force))),
          heading_(app.airplaneCamera.heading), tilt_(app.airplaneCamera.tilt), zoom_(app.airplaneCamera.zoom), high_(app.airplaneHighRes), originalSky_(app.originalSky), trueColor_(app.trueColor), detailed_(app.detailedModels), scenery_(app.detailedScenery), list_(std::move(entries)),
          fixedTitle_(std::move(title)) {
        if (parts_.size() < 16) throw FormatError("PARTS.BMP: zu wenige Bilder für VIEW AIRPLANES");
        // Ohne vorgegebene Eintraege: alle Flugzeuge der Seite mit ihrem Text aus FTEXT.DAT.
        if (list_.empty()) {
            std::vector<std::size_t> side;
            for (std::size_t i = 0; i < fighters_.size(); ++i) {
                const Known* k = lookup(fighters_[i].name);
                if (k && k->side == force_) side.push_back(i);
            }
            for (std::size_t i : fighterListOrder(fighters_, std::move(side)))
                list_.push_back({i, fighters_[i].text, std::nullopt, -1});
        }
        for (const auto& e : list_)
            if (e.fighter >= fighters_.size()) throw FormatError("Flugzeug fehlt in FIGHTER.DAT");
        if (list_.empty()) throw FormatError("FIGHTER.DAT: keine Flugzeuge dieser Seite");
        cursor_ = loadCursor(app.data);
        // Landschaft: Objekte aus PTPLANE.TBL, aufgestellt nach PTPLANE.WLD (Hangars, Fahne, Turm,
        // Baeume, Flugplatz, Huegel). Schalter 0 der Objekte waehlt die Seite.
        landObjects_ = parseModelCollection(app.data.load("PTPLANE.TBL"));
        landWorld_ = parseWorld(app.data.load("PTPLANE.WLD"));
        landscape_.objects = &landObjects_;
        landscape_.world = &landWorld_;
        landscape_.side = force_ == AirForce::Central ? 0 : 1;
        // Texturierte Modelle des Nutzers: modelle/PTPLANE-<Objekt>-<Seite>.rbm, wo es welche gibt.
        landTextured_.resize(landObjects_.size());
        for (std::size_t i = 0; i < landObjects_.size() && !modelDir_.empty(); ++i) {
            const auto file = modelDir_ / ("PTPLANE-" + std::to_string(i) + "-" + std::to_string(landscape_.side) + ".rbm");
            if (std::filesystem::exists(file)) landTextured_[i] = sceneryMesh(parseRbm(readFile(file)));
        }
        // Kamera der Landschaft, angepasst an die Hintergrundplatten (haeufigster Pixelwert je Stelle)
        // von ps_028 bis ps_096: Fahnenmast und -tuch, sechs Baumkronen, Huegelspitze und 21 Punkte
        // auf den Kanten der Bodenflaechen liegen im Mittel unter 1 Pixel (Fahnenspitze: 3 Zeilen,
        // siehe OFFEN.md). Beide Seiten zeigen denselben Ausschnitt, nur um die Horizontzeile
        // verschoben (78 bzw. 74). Drehpunkt: gemeinsam angepasst an ps_008 bis ps_010 (8,3/15,8/24,9
        // Grad) und ps_004/ps_005 (-88,7/-86,7 Grad); er liegt 679 Einheiten vor dem Auge auf der
        // Blickachse (seitlich 0,6), also dort, wo das Flugzeug steht. Die Flugzeugkamera allein
        // ergibt fuer ps_004 dieselbe Drehung (88,9 Grad).
        landscape_.eyeX = 633.5;
        landscape_.eyeY = 319.8;
        landscape_.eyeZ = 136.2;
        landscape_.yaw = -2.3827;
        landscape_.focal = kLandscapeFocal;
        landscape_.pivot = 678.7;
        show(0);
    }

    // Fuer Tests und --render-screen: Flugzeug nach Name waehlen.
    bool showByName(const std::string& name) {
        for (std::size_t i = 0; i < list_.size(); ++i)
            if (toUpper(fighters_[list_[i].fighter].name) == toUpper(name)) return show(static_cast<int>(i)), true;
        return false;
    }

    bool drawsCursor() const override { return true; }
    // Belegt (ps_006 = ps_007 nach 10 Sekunden): Im Original bewegt sich ohne Eingabe nichts.
    // Ausnahmen: Kamera heben oder senken, solange der Pfeil gedrueckt ist; laufender Motor (Taste E) und Steuerung.
    bool animating() const override { return rotating_ || heldArrow() >= 0 || (hasEngine() && motion_.moving()); }
    EngineTone engineTone() const override { return hasEngine() ? motion_.tone(true) : EngineTone{}; }

    void steer(const StickState& s) override {
        if (hasEngine()) motion_.steer(s);
    }

    void update(double s) override {
        if (rotating_) heading_ += s * kOrbitSpeed;
        if (textured_ && motion_.moving()) {
            motion_.update(s);
            textured_->setMotion(motion_.state());
        }
        switch (heldArrow()) {
        case ArrowLeft: heading_ += s * kTurnSpeed; break;
        case ArrowRight: heading_ -= s * kTurnSpeed; break;
        case ArrowUp: tilt_ = std::min(kTiltMax, tilt_ + s * kTiltSpeed); break;
        case ArrowDown: tilt_ = std::max(kTiltMin, tilt_ - s * kTiltSpeed); break;
        default: break;
        }
    }

    void input(const Input& in, App& app) override {
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            mouseX_ = static_cast<int>(std::floor(in.x));
            mouseY_ = static_cast<int>(std::floor(in.y));
            mouseSeen_ = true;
            hot_ = buttonAt(mouseX_, mouseY_); // Hervorhebung wie im Menue (Wunsch des Nutzers)
        }
        switch (in.type) {
        case Input::MouseLeave:
            mouseSeen_ = false;
            hot_ = -1;
            arrow_ = -1;
            break;
        case Input::MouseDown:
            if (in.button == 1) {
                pressed_ = hot_;
                arrow_ = arrowAt(mouseX_, mouseY_);
            }
            if (in.button == 3) pressedRight_ = true;
            break;
        case Input::MouseUp:
            if (in.button == 1) {
                arrow_ = -1;
                const bool same = pressed_ >= 0 && pressed_ == hot_;
                pressed_ = -1;
                if (same) choose(hot_, app);
            }
            if (in.button == 3 && pressedRight_) { // ANNAHME: wie im Menue eine Ebene zurueck
                pressedRight_ = false;
                app.pop();
            }
            break;
        case Input::Wheel:
            zoom_ = std::clamp(zoom_ * std::pow(kZoomStep, std::clamp(in.wheel, -3.0, 3.0)), kZoomMin, kZoomMax);
            if (std::abs(zoom_ - 1) < 1e-6) zoom_ = 1; // vor und zurueck ergibt genau das alte Bild
            break;
        case Input::KeyDown:
            switch (in.key) {
            // ANNAHME: Pfeiltasten waehlen die Knoepfe reihum wie im Menue.
            case Key::Left:
            case Key::Up: select(hot_ < 0 ? 0 : (hot_ + buttonCount() - 1) % buttonCount(), app); break;
            case Key::Right:
            case Key::Down: select(hot_ < 0 ? 0 : (hot_ + 1) % buttonCount(), app); break;
            case Key::Space:
                if (hasEngine()) { // MG wie im Cockpit (Wunsch des Nutzers); Knoepfe loest dann nur Enter aus
                    motion_.control(' ', true);
                    break;
                }
                [[fallthrough]];
            case Key::Enter:
                if (hot_ >= 0) choose(hot_, app);
                break;
            case Key::Escape: app.pop(); break; // ANNAHME: wie BACK, zurueck zur Auswahl
            case Key::Home: zoom_ = 1; break;
            case Key::PageUp: choose(Previous, app); break;
            case Key::PageDown: choose(Next, app); break;
            case Key::Char:
                // Darstellung (Aufloesung, Himmel, Farben, Modelle): Menue GRAPHICS OPTIONS, Taste G.
                if (in.ch == 'R') choose(Rotate, app); // A steuert den Knueppel
                if (in.ch == 'C' && hasCockpit()) choose(Cockpit, app);
                if (in.ch == 'E' && hasEngine()) motion_.toggleEngine(); // Wunsch des Nutzers
                if (hasEngine()) motion_.control(in.ch, true); // Steuerung wie im Cockpit (Wunsch des Nutzers)
                break;
            default: break;
            }
            break;
        case Input::KeyUp:
            if (in.key == Key::Char) motion_.control(in.ch, false);
            if (in.key == Key::Space) motion_.control(' ', false);
            break;
        default: break;
        }
    }

    void draw(Canvas& c) override {
        c.pal = pal_;
        if (!originalSky_) darkenSky(c.pal);
        auto& fb = c.fb;
        const bool color = trueColor_ && error_.empty();
        const int k = high_ && error_.empty() ? 4 : 1;
        fb.resize(320 * k, 200 * k);
        RgbImage scene;
        TrueColor tc;
        if (color) {
            scene.resize(320 * k, (kSceneBottom + 1) * k);
            tc.pal = &c.pal;
            tc.out = &scene;
            tc.haze = c.pal[63]; // Himmel am Horizont
        }
        drawScene(fb, color ? &tc : nullptr);
        if (k == 1 && !color) {
            drawFrame(fb);
            if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
            return;
        }
        // Rahmen, Knoepfe, Text und Mauszeiger sind die Grafik des Originals (in hoher Aufloesung
        // 4-fach vergroessert). Was der Rahmen durchscheinen laesst, ergibt sich aus zwei Durchgaengen
        // auf verschiedenem Grund.
        Framebuffer a(320, 200), b(320, 200);
        a.clear(0);
        b.clear(1);
        for (Framebuffer* ui : {&a, &b}) {
            drawFrame(*ui);
            if (mouseSeen_) drawSprite(*ui, cursor_, mouseX_, mouseY_);
        }
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                const auto i = a.index(x, y);
                if (a.px[i] == b.px[i]) fb.fillRect(x * k, y * k, k, k, a.px[i]);
            }
        if (!color) return;
        // Echtfarben: Szene aus dem RGB-Bild, alles Uebrige aus der Palette.
        c.rgb.resize(fb.px.size());
        auto pack = [](Rgb q) { return (std::uint32_t{q.r} << 16) | (std::uint32_t{q.g} << 8) | q.b; };
        for (int y = 0; y < fb.height; ++y)
            for (int x = 0; x < fb.width; ++x) {
                const auto i = fb.index(x, y);
                const auto u = a.index(x / k, y / k);
                const bool ui = a.px[u] == b.px[u];
                c.rgb[i] = !ui && y < scene.height ? pack(scene.px[i]) : pack(c.pal[fb.px[i]]);
            }
    }

private:
    const ViewerEntry& entry() const { return list_[static_cast<std::size_t>(current_)]; }
    const Fighter& fighter() const { return fighters_[entry().fighter]; }
    // Belegt (ps_023 bis ps_027): Bei einem Ass steht "VON RICHTHOFEN'S PLANES" im Titel.
    std::string title() const { return fixedTitle_.empty() ? fighter().name : fixedTitle_; }

    void show(int i) {
        current_ = i;
        // Belegt (Nutzer): Beim Blaettern behaelt das Original die Kameraposition (Drehung und
        // Hoehe) und den Hintergrund; die Anfangsansicht gibt es nur nach dem Spielstart.
        const Fighter& f = fighter();
        lines_ = wrapText(textFont_, entry().text, kWrapWidth);
        known_ = lookup(f.name);
        error_.clear();
        model_ = {};
        mesh_.reset();
        textured_.reset();
        motion_.reset();
        if (!known_) {
            error_ = "KEIN MODELL ZU " + toUpper(f.name);
            return;
        }
        zones_ = kDefaultZones;
        for (const auto& l : kLiveries)
            if (std::string_view(l.model) == known_->model) zones_ = l.zones;
        if (entry().zones) zones_ = *entry().zones;
        if (options_.zones) zones_ = *options_.zones;
        try {
            model_ = loadModel(data_, known_->model);
            // Texturiertes Modell des Nutzers (modelle/<Name>.rbm), wenn es eines gibt. Es traegt feste
            // Farben; mit eigener Lackierung (Famous Aces, --zonen) bleibt deshalb das verfeinerte Modell.
            const auto file = modelDir_ / (std::string(known_->model) + ".rbm");
            if (!modelDir_.empty() && !entry().zones && !options_.zones && std::filesystem::exists(file))
                textured_ = fitToOriginal(parseRbm(readFile(file)), model_.model);
            else mesh_ = remodel(known_->model, model_.model);
        } catch (const FormatError& e) {
            error_ = e.what();
        }
    }

    bool hasEngine() const { return error_.empty() && detailed_ && textured_ && textured_->hasRotor(); }
    bool hasCockpit() const { return error_.empty() && detailed_ && textured_ && textured_->eye; }
    int buttonCount() const { return static_cast<int>(hasCockpit() ? kCockpitButtons.size() : kButtons.size()); }
    const Btn& button(int i) const {
        const auto n = static_cast<std::size_t>(i);
        return hasCockpit() ? kCockpitButtons[n] : kButtons[n];
    }

    int buttonAt(int x, int y) const {
        for (int i = 0; i < buttonCount(); ++i)
            if (button(i).box.contains(x, y)) return i;
        return -1;
    }

    static int arrowAt(int x, int y) {
        for (int i = 0; i < 4; ++i)
            if (inDiamond(arrows()[static_cast<std::size_t>(i)], x, y)) return i;
        return -1;
    }

    // Gedrueckter Pfeil, solange der Mauszeiger darauf bleibt; sonst -1.
    int heldArrow() const {
        if (!mouseSeen_ || arrow_ < 0 || arrowAt(mouseX_, mouseY_) != arrow_) return -1;
        return arrow_;
    }

    void select(int i, App& app) {
        hot_ = i;
        const Box& b = button(i).box;
        mouseX_ = (b.x0 + b.x1) / 2;
        mouseY_ = (b.y0 + b.y1) / 2;
        mouseSeen_ = true;
        app.warpMouse(mouseX_ + 0.5, mouseY_ + 0.5);
    }

    void choose(int i, App& app) {
        const int n = static_cast<int>(list_.size());
        // ANNAHME: Die Liste laeuft im Kreis. BACK (im Original CONTINUE) fuehrt zurueck zum Auswahldialog
        // (Wunsch des Nutzers; im Original ins Hauptmenue).
        if (i == Previous) show((current_ + n - 1) % n);
        if (i == Next) show((current_ + 1) % n);
        if (i == Continue) app.pop();
        if (i == Rotate) rotating_ = !rotating_;
        if (i == Cockpit) openCockpit(app);
    }

    void openCockpit(App& app) {
        rotating_ = false;
        Palette dark = pal_;
        darkenSky(dark);
        GroundView v = camera();
        const Landscape land = landscape_;
        v.landscape = nullptr; // CockpitView setzt seine eigene Kopie ein
        v.color = nullptr;
        app.push(makeCockpitView(app, {*textured_, motion_, model_.model, colorMatch_, pal_, dark, v, land, !options_.noLandscape}));
        // Bei der Rueckkehr gilt erst die naechste Mausbewegung, nicht die alte Lage.
        hot_ = pressed_ = arrow_ = -1;
        mouseSeen_ = false;
    }

    // fb: 320x200 oder ein Vielfaches davon (hohe Aufloesung).
    void drawScene(Framebuffer& fb, const TrueColor* tc) const {
        GroundView v = camera();
        zoomIn(v);
        const int k = fb.width / 320;
        paintBands(fb, static_cast<int>(std::lround(horizonRow(v))), kSceneBottom + 1);
        if (!error_.empty()) {
            drawText(fb, textFont_, error_, 160 - textWidth(textFont_, error_) / 2, 90, 248);
            return;
        }
        Framebuffer scene(320 * k, (kSceneBottom + 1) * k);
        scene.px.assign(fb.px.begin(), fb.px.begin() + static_cast<std::ptrdiff_t>(scene.px.size()));
        if (tc) {
            paintSkyAndGround(*tc, v, scene.height);
            v.color = tc;
        }
        renderGroundSceneParallel(scene, model_.model, v);
        std::copy(scene.px.begin(), scene.px.end(), fb.px.begin());
    }

    // ANNAHME: Werte durch Vergleich der Umrisse von Flugzeug und Schatten mit ps_004 (Spad 7) und
    // ps_005 (Nieuport 11) ermittelt, Mittelwert beider. Beide passen mit fast denselben Werten in
    // Modellradien: Das Original stellt die Kamera offenbar im Verhaeltnis zur Groesse auf.
    // Pfeilraute links/rechts und ROTATE lassen die Kamera um das Flugzeug kreisen, hoch/runter
    // heben oder senken sie (siehe kTurnSpeed). Die Projektionsmitte bleibt fest, die Augenhoehe
    // waechst mit der Neigung, so bleibt das Flugzeug im Blick.
    GroundView camera() const {
        GroundView v;
        constexpr double pitch0 = 0.1639;
        const Scene& scene = scene_;
        const int horizon = options_.horizon.value_or(scene.horizon);
        v.heading = scene.heading + heading_;
        v.distance = 1.5624;
        v.side = -0.0100;
        v.focal = 148.64;
        v.centerX = 160;
        v.centerY = horizon + v.focal / v.pixelAspect * std::tan(pitch0);
        v.pitch = pitch0;
        v.height = 0.3246;
        v.sun = {0.1263, -0.1767, -1};
        if (const auto& k = options_.camera) { // zum Abgleich mit Screenshots (--kamera)
            const auto& c = *k;
            v.heading = c[0] + heading_;
            v.distance = c[1];
            v.side = c[2];
            v.focal = c[5];
            v.centerY = horizon + v.focal / v.pixelAspect * std::tan(c[4]);
            v.pitch = c[4];
            v.height = c[3];
            v.sun = {c[6], c[7], -1};
        }
        const double pitchBase = v.pitch;
        v.pitch = pitchBase + tilt_;
        v.height += v.distance * (std::tan(v.pitch) - std::tan(pitchBase));
        // Die Kamera kreist um das Flugzeug: Das Licht dreht sich mit (Schatten bleibt am Flugzeug).
        const double ca = std::cos(heading_), sa = std::sin(heading_);
        v.sun = {v.sun.x * ca - v.sun.y * sa, v.sun.x * sa + v.sun.y * ca, v.sun.z};
        v.zoneColors = zones_;
        v.state[2] = options_.marking.value_or(entry().marking);
        landscape_.focal = kLandscapeFocal; // zoomIn aendert beide
        landscape_.originalCulling = true;
        landscape_.textured = scenery_ ? &landTextured_ : nullptr;
        landscape_.index = &colorMatch_;
        landscape_.turn = heading_;
        landscape_.tilt = tilt_;
        if (options_.world) {
            const auto& w = *options_.world;
            landscape_.eyeX = w[0];
            landscape_.eyeY = w[1];
            landscape_.eyeZ = w[2];
            landscape_.yaw = w[3];
            landscape_.focal = w[4];
            landscape_.pivot = w[5];
        }
        v.landscape = options_.noLandscape ? nullptr : &landscape_;
        if (options_.level) v.restOnTail = false;
        v.mesh = detailed_ && mesh_ ? &*mesh_ : nullptr;
        if (detailed_ && textured_) {
            v.textured = &*textured_;
            v.index = &colorMatch_;
        }
        return v;
    }

    // Vergroessert das ganze Bild um die Mitte des Flugzeugs. Die Lage der Kamera bleibt, also auch,
    // was sich verdeckt; so passen Flugzeug, Schatten und Landschaft weiter zusammen.
    void zoomIn(GroundView& v) const {
        if (zoom_ == 1) return;
        constexpr double middle = 0.2; // Hoehe der Flugzeugmitte in Modellradien
        const double c = std::cos(v.pitch), s = std::sin(v.pitch), z = middle - v.height;
        const double row = v.centerY - v.focal / v.pixelAspect * (v.distance * s + z * c) / (v.distance * c - z * s);
        v.centerY = row + (v.centerY - row) * zoom_;
        v.focal *= zoom_;
        landscape_.focal *= zoom_;
        landscape_.originalCulling = false; // sonst fehlten beim Verkleinern Hangars am Rand
    }

    void drawFrame(Framebuffer& fb) const {
        drawTitleBar(fb, parts_, force_ == AirForce::Central ? 15 : 14, titleFont_, title());

        // Untere Leiste
        drawRing(fb, {0, 140, 319, 199}, 224, 236, 234);
        drawRing(fb, {1, 141, 318, 198}, 226, 233, 232);
        fb.fillRect(2, 142, 316, 56, 228);
        drawRing(fb, kTextBox, 233, 224, 232);
        drawRing(fb, {kTextBox.x0 + 1, kTextBox.y0 + 1, kTextBox.x1 - 1, kTextBox.y1 - 1}, 236, 226, 234);
        const Box inner{kTextBox.x0 + 2, kTextBox.y0 + 2, kTextBox.x1 - 2, kTextBox.y1 - 2};
        fb.fillRect(inner.x0, inner.y0, inner.x1 - inner.x0 + 1, inner.y1 - inner.y0 + 1, 208);
        // Text im Feld abgeschnitten (ANNAHME: laengere Texte werden nicht geblaettert)
        Framebuffer text(inner.x1 - inner.x0 + 1, inner.y1 - inner.y0 + 1);
        text.clear(208);
        for (std::size_t i = 0; i < lines_.size(); ++i)
            drawText(text, textFont_, lines_[i], kTextX - inner.x0, kTextY - inner.y0 + kLineStep * static_cast<int>(i), 248);
        for (int y = 0; y < text.height; ++y)
            for (int x = 0; x < text.width; ++x) fb.put(inner.x0 + x, inner.y0 + y, text.px[text.index(x, y)]);

        for (int i = 0; i < buttonCount(); ++i) {
            const auto& b = button(i);
            // ANNAHME: eingeschaltetes ROTATE sieht aus wie ein gewaehlter Knopf.
            drawButton(fb, font_, b.box, b.text, i == hot_ || (i == Rotate && rotating_));
        }
        for (const auto& a : arrows()) drawArrow(fb, a);
    }

    Font font_;             // FONT1.FNT, Knopfschrift
    const Font& titleFont_; // FONT2.FNT
    const Font& textFont_;  // FONT3.FNT
    Palette pal_;
    std::vector<Image> parts_;
    std::vector<Fighter> fighters_;
    const GameData& data_;
    const std::filesystem::path modelDir_;
    Image cursor_;
    AirplaneOptions options_;
    AirForce force_;
    Scene scene_;
    double& heading_; // Drehung durch den Nutzer, gehoert zur Sitzung (App::airplaneCamera)
    double& tilt_;    // Neigung durch den Nutzer, Bogenmass, positiv = Kamera hoeher
    double& zoom_;    // Vergroesserung mit dem Mausrad
    const bool& high_;      // hohe Aufloesung, gehoert zur Sitzung (App::airplaneHighRes)
    const bool& originalSky_; // Himmelsfarben des Originals statt darkenSky (App::originalSky)
    const bool& trueColor_;   // Echtfarben (App::trueColor)
    const bool& detailed_;    // verfeinerte Modelle (App::detailedModels)
    const bool& scenery_;     // verfeinerte Landschaft (App::detailedScenery)
    std::vector<Model> landObjects_;
    std::vector<WorldObject> landWorld_;
    std::vector<TexturedMesh> landTextured_; // je Objekt der TBL, ohne Ecken: Original
    mutable Landscape landscape_;
    std::vector<ViewerEntry> list_;
    std::string fixedTitle_;

    int current_ = 0;
    const Known* known_ = nullptr;
    LoadedModel model_;
    std::optional<Mesh> mesh_; // verfeinertes Modell, falls es eines gibt
    std::optional<TexturedMesh> textured_; // texturiertes Modell, geht dem verfeinerten vor
    AircraftMotion motion_;                // sein Motor und seine Steuerung
    const ColorMatch colorMatch_{pal_};    // dazu die naechsten Farben der Palette
    std::string error_;
    std::vector<std::string> lines_;
    std::array<std::uint8_t, 6> zones_ = kDefaultZones;
    bool rotating_ = false;

    int hot_ = -1, pressed_ = -1, arrow_ = -1; // arrow_: Pfeil, auf dem gedrueckt wurde
    bool pressedRight_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

std::vector<Fighter> loadFighters(const GameData& data) {
    auto f = parseFighters(data.load("FIGHTER.DAT"), data.load("FTEXT.DAT"));
    if (f.empty()) throw FormatError("FIGHTER.DAT: keine Flugzeuge");
    return f;
}

// Dialog VIEW WHOSE AIRPLANES? nach ps_015: schwarzer Grund, Palette PS.PAL, alles pixelgenau
// vermessen (test_ui.cpp vergleicht). Lage des Titels ANNAHME: im Screenshot nicht mittig, sondern
// 11 Pixel vom linken Rand der Tafel.
constexpr Box kChooserPanel{75, 57, 229, 154};
constexpr int kChooserTitleX = 86, kChooserTitleY = 61;
constexpr int kWideInset = 16; // Abstand des Schriftfelds der breiten Knoepfe (ps_015)
struct ChooserButton {
    Box box;
    const char* text;
    int part = -1;           // Hoheitszeichen in PARTS.BMP, links bei x 85 und rechts bei right
    int right = 0;           // die Zeichen liegen rechts nicht ganz gleich (ps_015: 206 und 207)
};
constexpr std::array<ChooserButton, 4> kChooserButtons{{
    {{82, 69, 222, 87}, "German Air Service", 17, 206},
    {{82, 90, 222, 108}, "Royal Flying Corps", 16, 207},
    {{82, 111, 222, 129}, "Famous Aces", 24, 207},
    {{119, 132, 179, 149}, "CANCEL"},
}};
enum ChooserId { German, Royal, Aces, Cancel };

class AirplaneChooser : public Screen {
public:
    explicit AirplaneChooser(App& app)
        : font_(parseFont(app.data.load("FONT1.FNT"))), titleFont_(app.smallFont),
          pal_(parsePalette(app.data.load("PS.PAL"))), parts_(parseBmp(app.data.load("PARTS.BMP"))),
          cursor_(loadCursor(app.data)) {
        for (const auto& b : kChooserButtons)
            if (b.part >= static_cast<int>(parts_.size()))
                throw FormatError("PARTS.BMP: Bild " + std::to_string(b.part) + " fehlt");
    }

    bool drawsCursor() const override { return true; }

    void input(const Input& in, App& app) override {
        if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp) {
            mouseX_ = static_cast<int>(std::floor(in.x));
            mouseY_ = static_cast<int>(std::floor(in.y));
            mouseSeen_ = true;
        }
        if (in.type == Input::MouseLeave) {
            mouseSeen_ = false;
            hot_ = -1;
            return;
        }
        switch (in.type) {
        case Input::MouseMove:
        case Input::MouseDown:
        case Input::MouseUp:
            hot_ = buttonAt(mouseX_, mouseY_); // Hervorhebung wie im Menue (Wunsch des Nutzers)
            if (in.type == Input::MouseDown && in.button == 1) pressed_ = hot_;
            if (in.type == Input::MouseDown && in.button == 3) pressedRight_ = true;
            if (in.type == Input::MouseUp && in.button == 1) {
                const bool same = pressed_ >= 0 && pressed_ == hot_;
                pressed_ = -1;
                if (same) choose(hot_, app);
            }
            if (in.type == Input::MouseUp && in.button == 3 && pressedRight_) {
                pressedRight_ = false;
                app.pop(); // ANNAHME: wie im Menue eine Ebene zurueck, also wie CANCEL
            }
            break;
        case Input::KeyDown: {
            const int n = static_cast<int>(kChooserButtons.size());
            switch (in.key) {
            // ANNAHME: Pfeiltasten waehlen die Knoepfe reihum wie im Menue, der Mauszeiger folgt.
            case Key::Left:
            case Key::Up: select(hot_ < 0 ? 0 : (hot_ + n - 1) % n, app); break;
            case Key::Right:
            case Key::Down: select(hot_ < 0 ? 0 : (hot_ + 1) % n, app); break;
            case Key::Enter:
            case Key::Space:
                if (hot_ >= 0) choose(hot_, app);
                break;
            case Key::Escape: app.pop(); break; // ANNAHME: wie CANCEL
            default: break;
            }
            break;
        }
        default: break;
        }
    }

    void draw(Canvas& c) override {
        c.pal = pal_;
        auto& fb = c.fb;
        fb.resize(320, 200);
        fb.clear(0);
        drawDialogPanel(fb, kChooserPanel);
        drawEngravedText(fb, titleFont_, "VIEW WHOSE AIRPLANES?", kChooserTitleX, kChooserTitleY, true);
        for (int i = 0; i < static_cast<int>(kChooserButtons.size()); ++i) {
            const auto& b = kChooserButtons[static_cast<std::size_t>(i)];
            const bool hot = i == hot_;
            if (b.part < 0) {
                drawButton(fb, font_, b.box, b.text, hot);
                continue;
            }
            drawButton(fb, font_, b.box, b.text, hot, kWideInset);
            const auto& im = parts_[static_cast<std::size_t>(b.part)];
            drawSprite(fb, im, 85, b.box.y0 + 3);
            drawSprite(fb, im, b.right, b.box.y0 + 3);
        }
        if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
    }

private:
    static int buttonAt(int x, int y) {
        for (int i = 0; i < static_cast<int>(kChooserButtons.size()); ++i)
            if (kChooserButtons[static_cast<std::size_t>(i)].box.contains(x, y)) return i;
        return -1;
    }

    void select(int i, App& app) {
        hot_ = i;
        const Box& b = kChooserButtons[static_cast<std::size_t>(i)].box;
        mouseX_ = (b.x0 + b.x1) / 2;
        mouseY_ = (b.y0 + b.y1) / 2;
        mouseSeen_ = true;
        app.warpMouse(mouseX_ + 0.5, mouseY_ + 0.5);
    }

    // Im Original fuehrt CONTINUE aus dem Betrachter ins Hauptmenue (Angabe des Nutzers).
    // Abweichung auf Wunsch des Nutzers: Der Dialog bleibt darunter liegen, BACK kehrt hierher
    // zurueck. CANCEL fuehrt ins Hauptmenue, die vorige Ebene.
    void choose(int i, App& app) {
        if (i == Cancel) return app.pop();
        if (i == Aces) {
            app.push(makeAceList(app));
        } else {
            AirplaneOptions o;
            o.force = i == German ? AirForce::Central : AirForce::Allied;
            app.push(makeAirplaneViewer(app, o));
        }
        // Bei der Rueckkehr gilt erst die naechste Mausbewegung, nicht die alte Lage.
        hot_ = pressed_ = -1;
        mouseSeen_ = false;
    }

    Font font_;             // FONT1.FNT, Knopfschrift
    const Font& titleFont_; // FONT3.FNT
    Palette pal_;
    std::vector<Image> parts_;
    Image cursor_;
    int hot_ = -1, pressed_ = -1;
    bool pressedRight_ = false, mouseSeen_ = false;
    int mouseX_ = 0, mouseY_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeAirplaneChooser(App& app) { return std::make_unique<AirplaneChooser>(app); }

std::unique_ptr<Screen> makeAirplaneViewer(App& app, const AirplaneOptions& opt) {
    auto fighters = loadFighters(app.data);
    AirForce force = opt.force;
    if (!opt.first.empty()) { // die Seite folgt aus dem Flugzeug
        const Known* k = nullptr;
        for (const auto& f : fighters)
            if (toUpper(f.name) == toUpper(opt.first)) k = lookup(f.name);
        if (!k) throw FormatError("Flugzeug nicht gefunden: " + opt.first);
        force = k->side;
    }
    auto s = std::make_unique<AirplaneViewer>(app, std::move(fighters), force, opt);
    if (!opt.first.empty() && !s->showByName(opt.first)) throw FormatError("Flugzeug nicht gefunden: " + opt.first);
    return s;
}

std::unique_ptr<Screen> makeAceViewer(App& app, std::size_t ace) {
    auto fighters = loadFighters(app.data);
    const auto aces = parseAces(app.data.load("ACE.DAT"), app.data.load("APLANE.DAT"));
    if (ace >= aces.size()) throw FormatError("ACE.DAT: Ass " + std::to_string(ace) + " fehlt");
    const Ace& a = aces[ace];
    std::vector<ViewerEntry> entries;
    for (const auto& p : a.planes) {
        const int f = fighterIndex(p.type);
        if (f < 0 || f >= static_cast<int>(fighters.size()))
            throw FormatError("APLANE.DAT: unbekanntes Flugzeug " + std::to_string(p.type));
        std::string text;
        for (const auto& l : p.lines)
            if (!l.empty()) text += (text.empty() ? "" : " ") + l;
        ViewerEntry e{static_cast<std::size_t>(f), std::move(text), std::nullopt, -1};
        for (const auto& l : kAceLiveries)
            if (a.name == l.ace && p.type == l.type) {
                e.zones = l.zones;
                e.marking = l.marking;
            }
        entries.push_back(std::move(e));
    }
    // Belegt (ps_023 bis ps_074): Alle Ass-Ansichten zeigen das Flugzeug wie German Air Service mit
    // der Nase nach links, auch bei den alliierten Assen; die Horizontzeile haengt vom Ass ab.
    // ANNAHME: Kamera sonst wie bei German Air Service (bei Udet belegt: ps_031 gleicht ps_006 bis
    // auf den Streifen). Die Einrahmung je Flugzeugtyp weicht im Original leicht ab, ebenso das
    // Gelaende (Hangar, Fahne, Baeume); beides folgt mit der Landschaft.
    Scene scene = kCentralScene;
    for (const auto& s : kAceScenes)
        if (a.name == s.ace) scene.horizon = s.horizon;
    // Belegt (ps_023 bis ps_027): Titel "VON RICHTHOFEN'S PLANES" aus dem Kurznamen, Hoheitszeichen
    // und Landschaft der Seite des Asses.
    return std::make_unique<AirplaneViewer>(app, std::move(fighters), a.side == 0 ? AirForce::Central : AirForce::Allied,
                                            AirplaneOptions{}, std::move(entries), toUpper(a.shortName) + "'S PLANES", scene);
}

std::unique_ptr<Screen> makeAirplaneViewer(App& app, const std::string& first) {
    AirplaneOptions o;
    o.first = first;
    return makeAirplaneViewer(app, o);
}

} // namespace rb
