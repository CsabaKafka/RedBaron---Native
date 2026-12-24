// Bewegliche Teile des texturierten Flugzeugs am Boden: Motor, MG, Zeiger, Kompassrose, Knueppel mit
// Verwindung und Hoehenruder, Pedale mit Seitenruder. Ergaenzung auf Wunsch des Nutzers; alle Zeiten und Werte sind ANNAHMEN (docs/OFFEN.md).
#pragma once
#include <array>
#include <optional>

#include "app/joystick.h"
#include "audio/enginesound.h"
#include "render/textured.h"

namespace rb {

class AircraftMotion {
public:
    // Schaltet den Motor; er laeuft immer im Standgas an, wo auch der Schubregler steht.
    void toggleEngine();
    bool engineOn() const { return on_; }
    double speed() const { return speed_; } // Bogenmass je Sekunde
    double throttle() const { return gas_; } // 0 = Standgas, 1 = Vollgas
    // Taste der Steuerung gedrueckt oder losgelassen: A, D Knueppel links, rechts; W druecken, S ziehen;
    // Y, X Seitenruder links, rechts; 1 (Standgas) bis 9 und 0 (Vollgas) stellen das Gas; Leerzeichen feuert. false: keine Steuertaste. Losgelassen kehrt alles zur Mitte zurueck.
    // Aussenansicht und Cockpit teilen sich den Stand, so bleibt beim Wechsel keine Taste haengen.
    bool control(char key, bool down);
    // Analoge Steuerung: Das Ruder folgt dem Stick stufenlos, ein kleiner Ausschlag bleibt klein. Eine gehaltene
    // Taste geht auf ihrer Achse vor; danach kehrt das Ruder zur Lage des Sticks zurueck. Beim Gas gilt, was zuletzt
    // bewegt wurde: Der Schubregler uebernimmt erst, wenn er sich nach dem Anlassen oder einer Zifferntaste bewegt.
    // Blip-Knopf: Zuendung aus, solange er gedrueckt ist. Kommt der Propeller dabei zum Stehen, ist der Motor aus.
    void steer(const StickState& s);
    void update(double seconds);
    void reset() { *this = {}; }
    // Aendert sich beim naechsten update etwas?
    bool moving() const;
    MotionState state() const;
    std::uint32_t shots() const { return shots_; } // des MG seit reset
    EngineTone tone(bool outside) const;

private:
    bool on_ = false;
    double gas_ = 0;
    std::optional<double> lever_; // Schubregler, letzte uebernommene Lage
    bool leverLeads_ = false;     // er stellt gerade das Gas
    double speed_ = 0, angle_ = 0, time_ = 0;
    double pressure_ = 0; // atm
    bool blip_ = false, cut_ = false; // Knopf gedrueckt; Zuendung durch ihn unterbrochen
    bool gunStick_ = false, gunKey_ = false;
    bool gunTap_ = false; // gedrueckt, aber noch kein Schuss: auch ein kurzer Druck gibt einen
    std::uint32_t shots_ = 0;
    double gunWait_ = 0, flash_ = 0; // Sekunden bis zum naechsten Schuss, restliches Muendungsfeuer
    std::array<bool, 6> held_{}; // Tasten kKeys
    struct Axis {
        double value = 0;           // Ausschlag, -1..1
        double keys = 0, stick = 0; // Ziel nach den Tasten und nach dem Stick
        bool keyed = false;         // bewegt sich mit der Geschwindigkeit der Tasten
        double target() const { return keys != 0 ? keys : stick; }
        void update(double seconds);
    };
    Axis warp_, elevator_, rudder_;
    double card_ = 0, cardSpeed_ = 0; // Kompassrose, Bogenmass
};

} // namespace rb
