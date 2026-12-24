#include "app/commands.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <span>

#include "app/config.h"
#include "app/motion.h"
#include "app/ui.h"
#include "formats/png.h"
#include "render/mesh.h"
#include "render/raster.h"

namespace rb {

namespace fs = std::filesystem;

const char* const kUsage =
    "Red Baron Native, Stufe 1\n"
    "  --export-images <Ordner>              alle Bilder als PNG\n"
    "  --dump-model <Name>                   Modell als Text (Punkte, Flaechen)\n"
    "  --render-model <Name> <Datei.png>     Modell zeichnen, dazu optional:\n"
    "      --detail <n>  --yaw <Grad>  --pitch <Grad>  --abstand <Radien>\n"
    "      --volume | --lose  --draht  --propeller <n>  --schaden <n>  --abzeichen <n>\n"
    "  --render-screen <menue|einzel|grafik|bilder|modelle|flugzeugwahl|flugzeuge|cockpit|asse|ass> <Datei.png> [Name]\n"
    "      asse: [Name] = Listenplatz der Auswahl; ass: [Name] = Nummer in ACE.DAT\n"
    "      --maus <x> <y>  Mauszeiger im Raster 320x200   --klick  dort klicken (mehrfach erlaubt)\n"
    "      nur flugzeuge: --zonen <6 Farben>  --kamera <Drehung Abstand seitlich Hoehe Neigung\n"
    "                     Brennweite Licht-x Licht-y>  --horizont <Zeile>  --abzeichen <Gruppe, -1 = keine>\n                     (zum Abgleich mit Screenshots)\n      flugzeuge und ass: --hoch  hohe Aufloesung 1280x800   --original-himmel  Himmelsfarben des Originals\n                     --256-farben  Farbnummern wie im Original statt Echtfarben\n                     --original-modelle  Flugzeugmodelle des Originals statt der verfeinerten\n                     --original-landschaft  Landschaft des Originals statt der verfeinerten\n      nur flugzeuge: --welt <Auge-x Auge-y Auge-z Blickrichtung Brennweite Drehabstand>\n                     --drehung <Grad>  wie mit ROTATE gedreht   --ohne-landschaft\n                     --waagrecht  waagrecht statt auf dem Sporn (Abgleich mit Dreiseitenansichten)\n"
    "                     --zoom <0,6..6>  wie mit dem Mausrad\n"
    "      --taste <Zeichen> <Sekunden>  Taste druecken, halten und so lange laufen lassen (mehrfach erlaubt)\n"
    "      --stick <rechts> <gezogen> <Seitenruder>  Joystickachsen -1..1, vor Totzone und Kennlinie\n"
    "      --blip <Sekunden>  --mg <Sekunden>  danach Zuendung unterbrechen, dann das MG so lange abfeuern\n"
    "      cockpit: Blick aus dem Cockpit, [Name] = Flugzeug (Vorgabe Fokker Eindecker); dazu die Optionen von\n"
    "               flugzeuge und --blick <Grad nach links> <Grad nach oben> <Vergroesserung>\n"
    "  --render-motor <innen|aussen> <Datei.wav> [--knoepfe]   Motorklang: Standgas, nach 3 Sekunden Vollgas, nach 7 aus, 10 Sekunden lang;\n"
    "      --knoepfe: dazu MG bei 1 bis 2, 6 bis 7 und 9 Sekunden, Zuendung unterbrochen bei 4,5 bis 5 und 5,3 bis 5,6\n";

bool isInside(const fs::path& p, const fs::path& dir) {
    auto a = fs::weakly_canonical(fs::absolute(p));
    const auto d = fs::weakly_canonical(dir);
    for (;; a = a.parent_path()) {
        std::error_code ec;
        if (a == d || fs::equivalent(a, d, ec)) return true;
        if (a == a.parent_path()) return false;
    }
}

namespace {

double number(const std::string& s) {
    double v = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || end != s.data() + s.size()) throw FormatError("Keine gültige Zahl: " + s);
    return v;
}

fs::path outputPath(const std::string& s, const GameData& g) {
    auto p = pathFromUtf8(s);
    if (isInside(p, g.folder())) throw FormatError("Ausgabe in den Spieleordner ist nicht erlaubt");
    return p;
}

int exportImages(const fs::path& dir, const GameData& g, const std::function<void(const std::string&)>& print) {
    fs::create_directories(dir);
    int files = 0, pngs = 0, errors = 0;
    for (const auto& n : listImages(g))
        for (auto s : {Source::Volume, Source::Loose}) {
            if (!g.has(n, s)) continue;
            try {
                const auto pal = parsePalette(g.load(defaultPalette(g, n).name));
                const auto frames = parseImageFile(g.load(n, s));
                for (std::size_t i = 0; i < frames.size(); ++i) {
                    char suffix[32] = "";
                    if (n.ends_with(".BMP")) std::snprintf(suffix, sizeof suffix, "_%02d", static_cast<int>(i));
                    const auto file = n + (s == Source::Loose ? "_lose" : "") + suffix + ".png";
                    writePng(dir / file, frames[i].width, frames[i].height, frames[i].pixels, pal);
                    ++pngs;
                }
                ++files;
            } catch (const FormatError& e) {
                ++errors;
                print("FEHLER " + n + ": " + e.what() + "\n");
            }
        }
    print(std::to_string(files) + " Dateien, " + std::to_string(pngs) + " PNG, " + std::to_string(errors) + " Fehler\n");
    return errors ? 1 : 0;
}

} // namespace

int runCommand(const std::vector<std::string>& a, const GameData& g,
               const std::function<void(const std::string&)>& print, const fs::path& modelDir) {
    if (a.size() == 2 && a[0] == "--export-images") return exportImages(outputPath(a[1], g), g, print);

    if (a.size() == 2 && a[0] == "--dump-model") { // Modell als Text, zur Untersuchung
        const auto m = loadModel(g, a[1]);
        std::string t;
        char buf[160];
        std::snprintf(buf, sizeof buf, "%s radius %u shift %u details %zu\n", m.name.c_str(), m.model.radius,
                      m.model.shift, m.model.details.size());
        t += buf;
        for (std::size_t di = 0; di < m.model.details.size(); ++di) {
            const Detail& d = m.model.details[di];
            std::snprintf(buf, sizeof buf, "detail %zu threshold %u flags %02x parts %zu\n", di, d.threshold, d.flags, d.parts.size());
            t += buf;
            for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
                const Part& p = d.parts[pi];
                std::snprintf(buf, sizeof buf, " part %zu switch %d groups %u points %zu faces %zu discs %zu\n", pi, p.switchId,
                              p.groupCount, p.points.size(), p.faces.size(), p.discs.size());
                t += buf;
                for (std::size_t i = 0; i < p.points.size(); ++i) {
                    std::snprintf(buf, sizeof buf, "  p%zu %d %d %d\n", i, p.points[i].x, p.points[i].y, p.points[i].z);
                    t += buf;
                }
                for (const Face& f : p.faces) {
                    std::snprintf(buf, sizeof buf, "  f@%zu fl %02x c %u/%u n %d zone %d grp %u :", f.offset, f.flags, f.color1,
                                  f.color2, f.normal, f.zone, f.group);
                    t += buf;
                    for (auto i : f.indices) t += " " + std::to_string(i);
                    t += "\n";
                }
                for (const Disc& c : p.discs) {
                    std::snprintf(buf, sizeof buf, "  disc p%u r %u c %u\n", c.point, c.radius, c.color);
                    t += buf;
                }
            }
        }
        if (const auto mesh = remodel(m.name, m.model, true)) t += "--- Umbau (" + std::to_string(mesh->faces.size()) + " Flaechen) ---\n" + mesh->report;
        else t += "--- Umbau: nicht moeglich ---\n";
        print(t);
        return 0;
    }

    if (a.size() >= 3 && a[0] == "--render-model") {
        const auto out = outputPath(a[2], g);
        ModelView v;
        v.yaw = 2.5;
        v.pitch = 0.45;
        v.distance = 2.9;
        Source s = Source::Auto;
        int detail = 0;
        constexpr double rad = 3.14159265358979 / 180;
        for (std::size_t i = 3; i < a.size(); ++i) {
            auto next = [&] {
                if (++i >= a.size()) throw FormatError("Wert fehlt nach " + a[i - 1]);
                return number(a[i]);
            };
            if (a[i] == "--detail") detail = static_cast<int>(next());
            else if (a[i] == "--yaw") v.yaw = next() * rad;
            else if (a[i] == "--pitch") v.pitch = next() * rad;
            else if (a[i] == "--abstand") v.distance = next();
            else if (a[i] == "--propeller") v.state[0] = static_cast<int>(next());
            else if (a[i] == "--schaden") v.state[1] = static_cast<int>(next());
            else if (a[i] == "--abzeichen") v.state[2] = static_cast<int>(next());
            else if (a[i] == "--volume") s = Source::Volume;
            else if (a[i] == "--lose") s = Source::Loose;
            else if (a[i] == "--draht") v.wireframe = true;
            else throw FormatError("Unbekannte Option: " + a[i]);
        }
        const auto m = loadModel(g, a[1], s);
        const int n = static_cast<int>(m.model.details.size());
        if (detail < 0 || detail > n) throw FormatError("Detailstufe nicht vorhanden");
        v.detail = static_cast<std::size_t>(detail ? detail - 1 : n - 1);
        if (!(v.distance >= 1.05 && v.distance <= 1000)) throw FormatError("Abstand außerhalb 1,05 bis 1000");
        v.pixelAspect = 1.0; // PNG mit quadratischen Pixeln, Seitenverhaeltnis 4:3
        Framebuffer fb(1280, 960);
        const auto pal = parsePalette(g.load("BARON.PAL"));
        fb.clear(nearestColor(pal, {120, 160, 205}));
        renderModel(fb, m.model, v);
        writePng(out, fb.width, fb.height, fb.px, pal);
        return 0;
    }

    if (a.size() >= 3 && a[0] == "--render-motor") {
        // Motor im Standgas, nach 3 Sekunden Vollgas, nach 7 aus, 10 Sekunden lang als WAV (16 Bit, einkanalig).
        if (a[1] != "innen" && a[1] != "aussen") throw FormatError("--render-motor: innen oder aussen");
        const bool buttons = a.size() == 4 && a[3] == "--knoepfe";
        if (a.size() > 3 && !buttons) throw FormatError("Unbekannte Option: " + a[3]);
        const auto out = outputPath(a[2], g);
        EngineSound sound(g);
        AircraftMotion motion;
        std::vector<std::int16_t> pcm(10 * EngineSound::kRate);
        const std::size_t step = EngineSound::kRate / 60;
        motion.toggleEngine();
        for (std::size_t i = 0, n = 0; i < pcm.size(); i += step, ++n) {
            if (n == 3 * 60) motion.control('9', true);
            if (n == 7 * 60) motion.toggleEngine();
            if (buttons) {
                const double s = static_cast<double>(n) / 60;
                StickState b;
                b.gun = (s >= 1 && s < 2) || (s >= 6 && s < 7) || n == 9 * 60;
                b.blip = (s >= 4.5 && s < 5) || (s >= 5.3 && s < 5.6);
                motion.steer(b);
            }
            motion.update(1 / 60.0);
            sound.set(motion.tone(a[1] == "aussen"));
            sound.render(std::span(pcm).subspan(i, std::min(step, pcm.size() - i)));
        }
        const auto bytes = static_cast<std::uint32_t>(pcm.size() * 2), rate = static_cast<std::uint32_t>(EngineSound::kRate);
        std::ofstream f(out, std::ios::binary);
        auto put = [&f](std::uint32_t v, int n) {
            for (int i = 0; i < n; ++i) f.put(static_cast<char>(v >> 8 * i));
        };
        f << "RIFF", put(36 + bytes, 4), f << "WAVEfmt ", put(16, 4), put(1, 2), put(1, 2), put(rate, 4), put(rate * 2, 4);
        put(2, 2), put(16, 2), f << "data", put(bytes, 4);
        for (const auto v : pcm) put(static_cast<std::uint16_t>(v), 2);
        if (!f.flush()) throw FormatError("Datei nicht schreibbar: " + pathText(out));
        return 0;
    }

    if (a.size() >= 3 && a[0] == "--render-screen") {
        const auto out = outputPath(a[2], g);
        App app(g);
        app.modelDir = modelDir;
        std::string first;
        Input mouse;
        mouse.type = Input::MouseMove;
        bool moved = false;
        int clicks = 0;
        std::vector<std::pair<char, double>> keys;
        StickState stick;
        double blip = 0, gun = 0; // Sekunden
        AirplaneOptions planes;
        for (std::size_t i = 3; i < a.size(); ++i) {
            if (a[i] == "--maus" && i + 2 < a.size()) {
                mouse.x = number(a[i + 1]) + 0.5;
                mouse.y = number(a[i + 2]) + 0.5;
                moved = true;
                i += 2;
            } else if (a[i] == "--zonen" && i + 6 < a.size()) {
                std::array<std::uint8_t, 6> z{};
                for (std::size_t k = 0; k < 6; ++k) {
                    const double v = number(a[i + 1 + k]);
                    if (v < 0 || v > 255) throw FormatError("--zonen: Farbe außerhalb 0..255");
                    z[k] = static_cast<std::uint8_t>(v);
                }
                planes.zones = z;
                i += 6;
            } else if (a[i] == "--kamera" && i + 8 < a.size()) {
                std::array<double, 8> c{};
                for (std::size_t k = 0; k < 8; ++k) c[k] = number(a[i + 1 + k]);
                planes.camera = c;
                i += 8;
            } else if (a[i] == "--horizont" && i + 1 < a.size()) {
                const double h = number(a[i + 1]);
                if (h < 20 || h > 139) throw FormatError("--horizont: Zeile außerhalb 20..139");
                planes.horizon = static_cast<int>(h);
                ++i;
            } else if (a[i] == "--abzeichen" && i + 1 < a.size()) {
                const double m = number(a[i + 1]);
                if (m < -1 || m > 15) throw FormatError("--abzeichen: Gruppe außerhalb -1..15");
                planes.marking = static_cast<int>(m);
                ++i;
            } else if (a[i] == "--welt" && i + 6 < a.size()) {
                planes.world = std::array<double, 6>{number(a[i + 1]), number(a[i + 2]), number(a[i + 3]),
                                                     number(a[i + 4]), number(a[i + 5]), number(a[i + 6])};
                i += 6;
            } else if (a[i] == "--ohne-landschaft") {
                planes.noLandscape = true;
            } else if (a[i] == "--waagrecht") {
                planes.level = true;
            } else if (a[i] == "--drehung" && i + 1 < a.size()) {
                const double d = number(a[i + 1]);
                if (d < -360 || d > 360) throw FormatError("--drehung: Grad außerhalb -360..360");
                app.airplaneCamera.heading = d * 3.14159265358979323846 / 180;
                ++i;
            } else if (a[i] == "--zoom" && i + 1 < a.size()) {
                const double z = number(a[++i]);
                if (z < 0.6 || z > 6) throw FormatError("--zoom: erlaubt ist 0.6..6");
                app.airplaneCamera.zoom = z;
            } else if (a[i] == "--taste" && i + 2 < a.size()) {
                const double s = number(a[i + 2]);
                if (a[i + 1].size() != 1 || s < 0 || s > 60) throw FormatError("--taste: ein Zeichen und 0..60 Sekunden");
                keys.push_back({toUpper(a[i + 1])[0], s});
                i += 2;
            } else if (a[i] == "--stick" && i + 3 < a.size()) {
                double v[3];
                for (std::size_t n = 0; n < 3; ++n) {
                    v[n] = number(a[i + 1 + n]);
                    if (std::abs(v[n]) > 1) throw FormatError("--stick: erlaubt sind -1..1");
                    v[n] = stickCurve(v[n], {});
                }
                stick = {v[0], v[1], v[2]};
                i += 3;
            } else if ((a[i] == "--blip" || a[i] == "--mg") && i + 1 < a.size()) {
                const double s = number(a[i + 1]);
                if (!(s > 0 && s <= 60)) throw FormatError(a[i] + ": mehr als 0 bis 60 Sekunden");
                (a[i] == "--mg" ? gun : blip) = s;
                ++i;
            } else if (a[i] == "--blick" && i + 3 < a.size()) {
                const double yaw = number(a[i + 1]), pitch = number(a[i + 2]), zoom = number(a[i + 3]);
                if (std::abs(yaw) > 165 || pitch < -75 || pitch > 60 || zoom < 0.75 || zoom > 6)
                    throw FormatError("--blick: erlaubt sind -165..165, -75..60 und 0,75..6");
                constexpr double deg = 3.14159265358979323846 / 180;
                app.cockpitLook = CockpitLook{yaw * deg, pitch * deg, 160 * zoom};
                i += 3;
            } else if (a[i] == "--original-modelle") {
                app.detailedModels = false;
            } else if (a[i] == "--original-landschaft") {
                app.detailedScenery = false;
            } else if (a[i] == "--256-farben") {
                app.trueColor = false;
            } else if (a[i] == "--original-himmel") {
                app.originalSky = true;
            } else if (a[i] == "--hoch") {
                app.airplaneHighRes = true;
            } else if (a[i] == "--klick") {
                if (++clicks > 20) throw FormatError("--klick: höchstens 20 Mal");
            } else if (a[i].rfind("--", 0) == 0) {
                throw FormatError("Unbekannte Option: " + a[i]);
            } else {
                first = a[i];
            }
        }
        if (a[1] == "menue") app.push(makeMainMenu(app));
        else if (a[1] == "einzel") app.push(makeSingleMissionMenu(app));
        else if (a[1] == "grafik") app.push(makeGraphicsMenu(app));
        else if (a[1] == "bilder") app.push(makeImageViewer(app, first));
        else if (a[1] == "modelle") app.push(makeModelViewer(app, first));
        else if (a[1] == "flugzeugwahl") app.push(makeAirplaneChooser(app));
        else if (a[1] == "asse") {
            app.push(makeAceList(app));
            app.applyChanges();
            const double n = first.empty() ? 0 : number(first);
            if (n < 0 || n > 99) throw FormatError("asse: Listenplatz außerhalb 0..99");
            Input down;
            down.type = Input::KeyDown;
            down.key = Key::Down;
            for (int k = 0; k < static_cast<int>(n); ++k) app.input(down);
        } else if (a[1] == "ass") {
            const double n = first.empty() ? 0 : number(first);
            if (n < 0 || n > 99) throw FormatError("ass: Nummer außerhalb 0..99");
            app.push(makeAceViewer(app, static_cast<std::size_t>(n)));
        }
        else if (a[1] == "flugzeuge") {
            planes.first = first;
            app.push(makeAirplaneViewer(app, planes));
        }
        else if (a[1] == "cockpit") {
            planes.first = first.empty() ? "Fokker Eindecker" : first;
            app.push(makeAirplaneViewer(app, planes));
            app.applyChanges();
            Input open;
            open.type = Input::KeyDown;
            open.key = Key::Char;
            open.ch = 'C';
            const auto depth = app.depth();
            app.input(open);
            if (app.depth() == depth) throw FormatError("Dieses Flugzeug hat kein Cockpit: " + planes.first);
        }
        else throw FormatError("Unbekannter Bildschirm: " + a[1]);
        app.applyChanges();
        if (moved) app.input(mouse);
        for (int k = 0; k < clicks && app.running(); ++k) { // Druecken und Loslassen
            mouse.button = 1;
            mouse.type = Input::MouseDown;
            app.input(mouse);
            mouse.type = Input::MouseUp;
            if (app.running()) app.input(mouse);
            app.applyChanges();
        }
        if (stick != StickState{}) { // die Ruder folgen in einer halben Sekunde ganz
            app.steer(stick);
            for (int n = 0; n < 30; ++n) app.update(1 / 60.0);
        }
        for (const auto& [ch, seconds] : keys) {
            Input press;
            press.key = Key::Char;
            press.ch = ch;
            app.input(press);
            for (int n = static_cast<int>(std::lround(seconds * 60)); n > 0; --n) app.update(1 / 60.0);
        }
        auto hold = [&](bool StickState::*button, double seconds) {
            if (seconds <= 0) return;
            StickState s = stick;
            s.*button = true;
            app.steer(s);
            for (long n = std::max(1L, std::lround(seconds * 60)); n > 0; --n) app.update(1 / 60.0);
        };
        hold(&StickState::blip, blip);
        hold(&StickState::gun, gun);
        if (!app.running()) throw FormatError("Die Eingaben haben das Programm beendet");
        Canvas c;
        app.draw(c);
        if (c.rgb.size() == c.fb.px.size()) writePngRgb(out, c.fb.width, c.fb.height, c.rgb);
        else writePng(out, c.fb.width, c.fb.height, c.fb.px, c.pal);
        return 0;
    }
    print(kUsage);
    return a.size() == 1 && a[0] == "--help" ? 0 : 2;
}

} // namespace rb
