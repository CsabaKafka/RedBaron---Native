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
#include "formats/fighters.h"
#include "formats/model.h"
#include "render/menustyle.h"
#include "render/raster.h"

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

// Lackierzonen 0..5 nach Screenshots (Zuordnung: Mehrheitsfarbe des Screenshots unter den
// Pixeln jeder Zone). Spad 7 aus ps_004: Zone 5 kaum sichtbar, 98 ANNAHME.
struct Livery {
    const char* model;
    std::array<std::uint8_t, 6> zones;
};
constexpr Livery kLiveries[] = {
    {"SPAD_7", {99, 96, 99, 99, 98, 98}},
    {"NIEU11", {87, 87, 87, 87, 85, 85}}, // ps_005; ohne Zonen 1, 5
    // ps_006: Zonen 0, 2 -> 47, 4 -> 38, 5 -> 75 (nur 19 Pixel); 1 und 3 gibt es nicht.
    {"FOKE3", {47, 47, 47, 47, 38, 75}},
};

// Szene je Seite. Belegt (Nutzer): Beim Blaettern bleibt der Hintergrund exakt stehen, nur das
// Flugzeug wechselt; Horizont und Anfangsdrehung gehoeren also zur Seite, nicht zum Flugzeug.
// heading: Drehung der Anfangsansicht in Bogenmass, durch Umrissvergleich ermittelt.
// horizon: Zeile des Horizonts.
struct Scene {
    double heading;
    int horizon;
};
constexpr Scene kCentralScene{-0.8455, 78}; // Fokker Eindecker, ps_006 bis ps_016
constexpr Scene kAlliedScene{0.7060, 74};   // Spad 7 (ps_004) und Nieuport 11 (ps_005)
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
                                       {{219, 178, 310, 195}, "CONTINUE"},
                                       {{258, 149, 310, 166}, "ROTATE"}}};
enum ButtonId { Previous, Next, Continue, Rotate };
constexpr int kButtonCount = static_cast<int>(kButtons.size());

// Textfeld im Original (ps_004, ps_005): Rahmen (64,149)-(306,172), Text ab (67,152) in Farbe 248,
// Zeilenabstand 6, Umbruch bei 230 bis 232 Pixeln (belegt durch beide Screenshots).
// Abweichung (Wunsch des Nutzers): Fuer den Knopf ROTATE ist das Feld schmaler und dafuer eine
// Zeile hoeher; Rahmen, Farben und Zeilenabstand bleiben.
constexpr Box kTextBox{64, 143, 250, 172};
constexpr int kTextX = 67, kTextY = 146, kLineStep = 6;
constexpr int kWrapWidth = kTextBox.x1 - 2 - kTextX + 1; // bis zum Innenrand

constexpr int kSceneBottom = 139;
// Pfeilraute (ps_006 bis ps_013, Fokker Eindecker): Jeder Klick auf links/rechts laesst die Kamera
// um etwa 7,3 Grad um das Flugzeug kreisen (gemessen: 3 Klicks rechts = 7,1/13,8/21,9 Grad), die
// Landschaft dreht mit. Hoch/runter zoomen: runter vergroessert den waagerechten Abstand um den
// Faktor 1,21 (ps_011), die Augenhoehe bleibt. ANNAHME: hoch verkleinert ihn um denselben Faktor,
// hoechstens 4 Schritte je Richtung; ausgeloest wird wie bei den Knoepfen beim Loslassen.
// Belegt (Nutzer): Die Kamera bleibt auch beim erneuten Oeffnen von VIEW AIRPLANES stehen, die
// Anfangsansicht gibt es nur nach dem Spielstart (App::airplaneCamera).
constexpr double kStepAngle = 0.1274; // 7,3 Grad
constexpr double kZoomFactor = 1.21;
constexpr int kZoomSteps = 4;

// ANNAHME: Flugzeuge ohne ausgewertete Screenshots tragen die Farben der Spad 7.
constexpr std::array<std::uint8_t, 6> kDefaultZones{99, 96, 99, 99, 98, 98};

// Geschwindigkeit der Kamerafahrt mit ROTATE (wie A im eigenen 3D-Betrachter), Bogenmass je Sekunde.
constexpr double kOrbitSpeed = 0.7;

Image loadCursor(const GameData& data) {
    const auto essentials = parseBmp(data.load("ESNTL.BMP"));
    if (essentials.empty()) throw FormatError("ESNTL.BMP: kein Mauszeiger enthalten");
    return essentials.front();
}

class AirplaneViewer : public Screen {
public:
    // fighters: FIGHTER.DAT/FTEXT.DAT; gezeigt werden die Flugzeuge der Seite force in der Reihenfolge
    // der Tabelle. Belegt (ps_016 = ps_006): German Air Service beginnt mit der Fokker Eindecker, dem
    // ersten Eintrag dieser Seite. Belegt (Nutzer): Royal Flying Corps beginnt mit der Morane Bullet.
    AirplaneViewer(App& app, std::vector<Fighter> fighters, AirForce force, const AirplaneOptions& opt)
        : font_(parseFont(app.data.load("FONT1.FNT"))), titleFont_(app.menuFont), textFont_(app.smallFont),
          pal_(parsePalette(app.data.load("FIGHTER.PAL"))), parts_(parseBmp(app.data.load("PARTS.BMP"))),
          fighters_(std::move(fighters)), data_(app.data), options_(opt), force_(force),
          heading_(app.airplaneCamera.heading), zoom_(app.airplaneCamera.zoom) {
        if (parts_.size() < 16) throw FormatError("PARTS.BMP: zu wenige Bilder für VIEW AIRPLANES");
        for (std::size_t i = 0; i < fighters_.size(); ++i) {
            const Known* k = lookup(fighters_[i].name);
            if (k && k->side == force_) list_.push_back(i);
        }
        if (list_.empty()) throw FormatError("FIGHTER.DAT: keine Flugzeuge dieser Seite");
        cursor_ = loadCursor(app.data);
        show(0);
    }

    // Fuer Tests und --render-screen: Flugzeug nach Name waehlen.
    bool showByName(const std::string& name) {
        for (std::size_t i = 0; i < list_.size(); ++i)
            if (toUpper(fighters_[list_[i]].name) == toUpper(name)) return show(static_cast<int>(i)), true;
        return false;
    }

    bool drawsCursor() const override { return true; }
    // Belegt (ps_006 = ps_007 nach 10 Sekunden): Im Original bewegt sich ohne Eingabe nichts.
    bool animating() const override { return rotating_; }

    void update(double s) override {
        if (rotating_) heading_ += s * kOrbitSpeed;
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
                if (arrow_ >= 0 && arrow_ == arrowAt(mouseX_, mouseY_)) step(arrow_);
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
        case Input::KeyDown:
            switch (in.key) {
            // ANNAHME: Pfeiltasten waehlen die Knoepfe reihum wie im Menue.
            case Key::Left:
            case Key::Up: select(hot_ < 0 ? 0 : (hot_ + kButtonCount - 1) % kButtonCount, app); break;
            case Key::Right:
            case Key::Down: select(hot_ < 0 ? 0 : (hot_ + 1) % kButtonCount, app); break;
            case Key::Enter:
            case Key::Space:
                if (hot_ >= 0) choose(hot_, app);
                break;
            case Key::Escape: app.pop(); break; // ANNAHME: wie CONTINUE, zurueck zur Auswahl
            case Key::PageUp: choose(Previous, app); break;
            case Key::PageDown: choose(Next, app); break;
            case Key::Char:
                if (in.ch == 'A') choose(Rotate, app); // wie im eigenen 3D-Betrachter
                break;
            default: break;
            }
            break;
        default: break;
        }
    }

    void draw(Canvas& c) override {
        c.pal = pal_;
        auto& fb = c.fb;
        fb.resize(320, 200);
        drawScene(fb);
        drawFrame(fb);
        if (mouseSeen_) drawSprite(fb, cursor_, mouseX_, mouseY_);
    }

private:
    const Fighter& fighter() const { return fighters_[list_[static_cast<std::size_t>(current_)]]; }

    void show(int i) {
        current_ = i;
        // Belegt (Nutzer): Beim Blaettern behaelt das Original die Kameraposition (Drehung und
        // Zoom) und den Hintergrund; die Anfangsansicht gibt es nur nach dem Spielstart.
        const Fighter& f = fighter();
        lines_ = wrapText(textFont_, f.text, kWrapWidth);
        known_ = lookup(f.name);
        error_.clear();
        model_ = {};
        if (!known_) {
            error_ = "KEIN MODELL ZU " + toUpper(f.name);
            return;
        }
        zones_ = kDefaultZones;
        for (const auto& l : kLiveries)
            if (std::string_view(l.model) == known_->model) zones_ = l.zones;
        if (options_.zones) zones_ = *options_.zones;
        try {
            model_ = loadModel(data_, known_->model);
        } catch (const FormatError& e) {
            error_ = e.what();
        }
    }

    int buttonAt(int x, int y) const {
        for (int i = 0; i < static_cast<int>(kButtons.size()); ++i)
            if (kButtons[static_cast<std::size_t>(i)].box.contains(x, y)) return i;
        return -1;
    }

    static int arrowAt(int x, int y) {
        for (int i = 0; i < 4; ++i)
            if (inDiamond(arrows()[static_cast<std::size_t>(i)], x, y)) return i;
        return -1;
    }

    void step(int arrow) {
        switch (arrow) {
        case ArrowLeft: heading_ += kStepAngle; break;
        case ArrowRight: heading_ -= kStepAngle; break;
        case ArrowUp: zoom_ = std::max(-kZoomSteps, zoom_ - 1); break;
        case ArrowDown: zoom_ = std::min(kZoomSteps, zoom_ + 1); break;
        default: break;
        }
    }

    void select(int i, App& app) {
        hot_ = i;
        const Box& b = kButtons[static_cast<std::size_t>(i)].box;
        mouseX_ = (b.x0 + b.x1) / 2;
        mouseY_ = (b.y0 + b.y1) / 2;
        mouseSeen_ = true;
        app.warpMouse(mouseX_ + 0.5, mouseY_ + 0.5);
    }

    void choose(int i, App& app) {
        const int n = static_cast<int>(list_.size());
        // ANNAHME: Die Liste laeuft im Kreis. CONTINUE fuehrt zurueck zum Auswahldialog
        // (Wunsch des Nutzers; im Original ins Hauptmenue).
        if (i == Previous) show((current_ + n - 1) % n);
        if (i == Next) show((current_ + 1) % n);
        if (i == Continue) app.pop();
        if (i == Rotate) rotating_ = !rotating_;
    }

    void drawScene(Framebuffer& fb) const {
        GroundView v = camera();
        // Himmel: Baender zu 4 Zeilen von Farbe 63 am Horizont aufwaerts bis 49, darueber 48 (ps_004).
        const int horizon = static_cast<int>(std::lround(horizonRow(v)));
        for (int y = 0; y <= kSceneBottom; ++y) {
            std::uint8_t col;
            if (y < horizon) col = static_cast<std::uint8_t>(std::max(48, 63 - (horizon - 1 - y) / 4));
            else if (y == horizon) col = 119; // Horizontlinie wie in ps_004
            else col = 125; // ANNAHME: Boden einfarbig; Felder, Huegel und Baeume folgen mit dem Gelaende
            drawHLine(fb, 0, 319, y, col);
        }
        if (!error_.empty()) {
            drawText(fb, textFont_, error_, 160 - textWidth(textFont_, error_) / 2, 90, 248);
            return;
        }
        Framebuffer scene(320, kSceneBottom + 1);
        scene.px.assign(fb.px.begin(), fb.px.begin() + static_cast<std::ptrdiff_t>(scene.px.size()));
        renderGroundScene(scene, model_.model, v);
        std::copy(scene.px.begin(), scene.px.end(), fb.px.begin());
    }

    // ANNAHME: Werte durch Vergleich der Umrisse von Flugzeug und Schatten mit ps_004 (Spad 7) und
    // ps_005 (Nieuport 11) ermittelt, Mittelwert beider. Beide passen mit fast denselben Werten in
    // Modellradien: Das Original stellt die Kamera offenbar im Verhaeltnis zur Groesse auf.
    // Pfeilraute links/rechts und ROTATE lassen die Kamera um das Flugzeug kreisen, hoch/runter
    // zoomen (siehe kStepAngle).
    GroundView camera() const {
        GroundView v;
        constexpr double pitch0 = 0.1639;
        const Scene& scene = sceneOf(force_);
        v.heading = scene.heading + heading_;
        v.distance = 1.5624;
        v.side = -0.0100;
        v.focal = 148.64;
        v.centerX = 160;
        v.centerY = scene.horizon + v.focal / v.pixelAspect * std::tan(pitch0);
        v.pitch = pitch0;
        v.height = 0.3246;
        v.sun = {0.1263, -0.1767, -1};
        if (const auto& k = options_.camera) { // zum Abgleich mit Screenshots (--kamera)
            const auto& c = *k;
            v.heading = c[0] + heading_;
            v.distance = c[1];
            v.side = c[2];
            v.focal = c[5];
            v.centerY = scene.horizon + v.focal / v.pixelAspect * std::tan(c[4]);
            v.pitch = c[4];
            v.height = c[3];
            v.sun = {c[6], c[7], -1};
        }
        v.distance *= std::pow(kZoomFactor, zoom_);
        // Die Kamera kreist um das Flugzeug: Das Licht dreht sich mit (Schatten bleibt am Flugzeug).
        const double ca = std::cos(heading_), sa = std::sin(heading_);
        v.sun = {v.sun.x * ca - v.sun.y * sa, v.sun.x * sa + v.sun.y * ca, v.sun.z};
        v.zoneColors = zones_;
        return v;
    }

    void drawFrame(Framebuffer& fb) const {
        // Titelleiste
        drawHLine(fb, 48, 271, 0, 240);
        drawHLine(fb, 48, 271, 16, 240);
        fillGradient(fb, {48, 1, 271, 15}, 57, 0);
        drawSprite(fb, parts_[11], 0, 0, true);
        drawSprite(fb, parts_[11], 264, 0);
        drawSprite(fb, parts_[12], 53, 17, true);
        drawSprite(fb, parts_[12], 204, 17);
        const auto& insignia = parts_[force_ == AirForce::Central ? 15 : 14];
        drawSprite(fb, insignia, 48, 0);
        drawSprite(fb, insignia, 256, 0);
        const auto& name = fighter().name;
        // ANNAHME: Titel um x = 161 zentriert (ps_004: "Spad 7" mit 39 Pixeln bei x = 142).
        drawEmbossedTitle(fb, titleFont_, name, 161 - (textWidth(titleFont_, name) - 1) / 2, 1);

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

        for (int i = 0; i < static_cast<int>(kButtons.size()); ++i) {
            const auto& b = kButtons[static_cast<std::size_t>(i)];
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
    Image cursor_;
    AirplaneOptions options_;
    AirForce force_;
    double& heading_; // Drehung durch den Nutzer, gehoert zur Sitzung (App::airplaneCamera)
    int& zoom_;       // Zoomschritte, positiv = weiter weg
    std::vector<std::size_t> list_; // Eintraege von fighters_ dieser Seite

    int current_ = 0;
    const Known* known_ = nullptr;
    LoadedModel model_;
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
constexpr const char* kLater = "KOMMT IN EINER SPÄTEREN STUFE";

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
        if (message_) { // Hinweis mit beliebiger Taste oder Klick schliessen
            if (in.type == Input::KeyDown || in.type == Input::MouseDown) {
                message_ = false;
                pressed_ = -1;
                pressedRight_ = false;
            }
            if (in.type != Input::MouseMove) return;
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
        drawDialogTitle(fb, titleFont_, "VIEW WHOSE AIRPLANES?", kChooserTitleX, kChooserTitleY);
        for (int i = 0; i < static_cast<int>(kChooserButtons.size()); ++i) {
            const auto& b = kChooserButtons[static_cast<std::size_t>(i)];
            const bool hot = i == hot_ && !message_;
            if (b.part < 0) {
                drawButton(fb, font_, b.box, b.text, hot);
                continue;
            }
            drawButton(fb, font_, b.box, b.text, hot, kWideInset);
            const auto& im = parts_[static_cast<std::size_t>(b.part)];
            drawSprite(fb, im, 85, b.box.y0 + 3);
            drawSprite(fb, im, b.right, b.box.y0 + 3);
        }
        if (message_) {
            // ANNAHME: eigene Gestaltung im Stil des Dialogs; Famous Aces folgt mit Screenshots.
            const int w = textWidth(font_, kLater) + 24;
            const Box box{160 - w / 2, 96, 160 - w / 2 + w - 1, 113};
            drawDialogPanel(fb, {box.x0 - 8, box.y0 - 8, box.x1 + 8, box.y1 + 8});
            drawButton(fb, font_, box, kLater, false);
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
    // Abweichung auf Wunsch des Nutzers: Der Dialog bleibt darunter liegen, CONTINUE kehrt hierher
    // zurueck. CANCEL fuehrt ins Hauptmenue, die vorige Ebene.
    void choose(int i, App& app) {
        if (i == Aces) {
            // Im Original eine Liste der Asse (Angabe des Nutzers); folgt mit Screenshots.
            message_ = true;
            return;
        }
        if (i == Cancel) return app.pop();
        AirplaneOptions o;
        o.force = i == German ? AirForce::Central : AirForce::Allied;
        app.push(makeAirplaneViewer(app, o));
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
    bool pressedRight_ = false, message_ = false, mouseSeen_ = false;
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

std::unique_ptr<Screen> makeAirplaneViewer(App& app, const std::string& first) {
    AirplaneOptions o;
    o.first = first;
    return makeAirplaneViewer(app, o);
}

} // namespace rb
