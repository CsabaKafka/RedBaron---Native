// Bewegliche Teile des texturierten Flugzeugs am Boden: Motor, Zeiger, Kompassrose, Knueppel mit
// Verwindung und Hoehenruder, Pedale mit Seitenruder. Ergaenzung auf Wunsch des Nutzers; alle Zeiten und Werte sind ANNAHMEN (docs/OFFEN.md).
#pragma once
#include <array>

#include "app/joystick.h"
#include "audio/enginesound.h"
#include "render/textured.h"

namespace rb {

class AircraftMotion {
public:
    void toggleEngine() { on_ = !on_; }
    bool engineOn() const { return on_; }
    double speed() const { return speed_; } // Bogenmass je Sekunde
    // Taste der Steuerung gedrueckt oder losgelassen: A, D Knueppel links, rechts; W druecken, S ziehen;
    // Y, X Seitenruder links, rechts. false: keine Steuertaste. Losgelassen kehrt alles zur Mitte zurueck.
    // Aussenansicht und Cockpit teilen sich den Stand, so bleibt beim Wechsel keine Taste haengen.
    bool control(char key, bool down);
    // Analoge Steuerung: Das Ruder folgt dem Stick stufenlos, ein kleiner Ausschlag bleibt klein. Eine gehaltene
    // Taste geht auf ihrer Achse vor; danach kehrt das Ruder zur Lage des Sticks zurueck.
    void steer(const StickState& s);
    void update(double seconds);
    void reset() { *this = {}; }
    // Aendert sich beim naechsten update etwas?
    bool moving() const;
    MotionState state() const;
    EngineTone tone(bool outside) const;

private:
    bool on_ = false;
    double speed_ = 0, angle_ = 0, time_ = 0;
    double pressure_ = 0; // atm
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
