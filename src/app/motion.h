// Bewegliche Teile des texturierten Flugzeugs am Boden: Motor, Zeiger, Kompassrose, Knueppel mit
// Verwindung und Hoehenruder, Pedale mit Seitenruder. Ergaenzung auf Wunsch des Nutzers; alle Zeiten und Werte sind ANNAHMEN (docs/OFFEN.md).
#pragma once
#include <array>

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
    double right_ = 0, pull_ = 0, yaw_ = 0, warp_ = 0, elevator_ = 0, rudder_ = 0;
    double card_ = 0, cardSpeed_ = 0; // Kompassrose, Bogenmass
};

} // namespace rb
