// Analoge Steuerung: rechnet die Achsen der angeschlossenen Joysticks und Pedale in Steuerausschlaege um.
// Ohne SDL (die Geraete liest app/main.cpp) und unabhaengig vom Flugzeug: Was hier entsteht, gilt fuer jedes
// Flugzeug mit beweglichen Teilen (app/motion.h). Ergaenzung auf Wunsch des Nutzers; Totzone, Kennlinie und
// Zuordnung sind ANNAHMEN (docs/OFFEN.md).
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace rb {

// Ausschlaege -1..1, Vorzeichen wie MotionState: 1 = nach rechts, gezogen, Seitenruder rechts.
struct StickState {
    double right = 0, pull = 0, yaw = 0;
    std::optional<double> throttle{}; // Schubregler 0..1, leer = keiner angeschlossen
    bool gun = false, blip = false;   // Knopf fuer das MG, Unterbrecherknopf der Zuendung
    bool operator==(const StickState&) const = default;
};

struct JoystickSettings {
    double deadZone = 0.05; // Anteil des Wegs um die Mitte, der nichts bewirkt
    double curve = 0.4;     // 0 = gerade Kennlinie, 1 = um die Mitte am feinsten
    bool invertRoll = false, invertPitch = false, invertYaw = false, invertThrottle = false;
    // Knoepfe, gezaehlt ab 1 wie in Windows; 0 = keiner. Vorgaben nach Wunsch des Nutzers (URSA MINOR).
    int gunButton = 37, blipButton = 39;
};

struct JoystickDevice {
    std::uint16_t vendor = 0, product = 0;
    std::vector<double> axes; // -1..1, Reihenfolge X, Y, Z, Rx, Ry, Rz, Schieber (nur die vorhandenen)
    std::vector<bool> buttons{};
};

// Kennlinie einer Achse: Totzone ohne Sprung am Rand, danach stetig ansteigend bis genau 1 kurz vor dem Anschlag.
double stickCurve(double axis, const JoystickSettings& s);
// Alle Geraete zusammen: Je Ruder gilt der groesste Ausschlag, so gehen Drehgriff und Pedale nebeneinander.
StickState readSticks(std::span<const JoystickDevice> devices, const JoystickSettings& s);

} // namespace rb
