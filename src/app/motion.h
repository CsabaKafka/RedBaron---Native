// Moving parts of the textured airplane on the ground: engine, gun, needles, compass card, stick with wing warping and
// elevator, pedals with rudder. Our addition; all times and values are ASSUMPTIONS (docs/OPEN.md).
#pragma once
#include <array>
#include <optional>

#include "app/joystick.h"
#include "audio/enginesound.h"
#include "render/textured.h"

namespace rb {

class AircraftMotion {
public:
    // Switches the engine; it always starts at idle, no matter where the throttle is.
    void toggleEngine();
    bool engineOn() const { return on_; }
    double speed() const { return speed_; } // radians per second
    double throttle() const { return gas_; } // 0 = idle, 1 = full throttle
    // Control key pressed or released: A, D stick left, right; W push, S pull; Y, X rudder left, right; 1 (idle) to 9
    // and 0 (full throttle) set the throttle; space fires. false: not a control key. When released everything returns
    // to the center. Outside view and cockpit share the state, so no key gets stuck when switching.
    bool control(char key, bool down);
    // Analog controls: the control follows the stick continuously, a small deflection stays small. A held key takes
    // precedence on its axis; afterwards the control returns to the position of the stick. For the throttle the last
    // one moved counts: the throttle axis only takes over when it moves after the engine start or after a number key.
    // Blip button: ignition off while it is held. If the propeller comes to a stop meanwhile, the engine is off.
    void steer(const StickState& s);
    void update(double seconds);
    void reset() { *this = {}; }
    // Will anything change at the next update?
    bool moving() const;
    MotionState state() const;
    std::uint32_t shots() const { return shots_; } // of the gun since reset
    EngineTone tone(bool outside) const;

private:
    bool on_ = false;
    double gas_ = 0;
    std::optional<double> lever_; // throttle, last position taken over
    bool leverLeads_ = false;     // it currently sets the throttle
    double speed_ = 0, angle_ = 0, time_ = 0;
    double pressure_ = 0; // atm
    bool blip_ = false, cut_ = false; // button held; ignition cut by it
    bool gunStick_ = false, gunKey_ = false;
    bool gunTap_ = false; // held, but no shot yet: even a short press fires one
    std::uint32_t shots_ = 0;
    double gunWait_ = 0, flash_ = 0; // seconds until the next shot, remaining muzzle flash
    std::array<bool, 6> held_{}; // keys kKeys
    struct Axis {
        double value = 0;           // deflection, -1..1
        double keys = 0, stick = 0; // target according to the keys and to the stick
        bool keyed = false;         // moves at the speed of the keys
        double target() const { return keys != 0 ? keys : stick; }
        void update(double seconds);
    };
    Axis warp_, elevator_, rudder_;
    double card_ = 0, cardSpeed_ = 0; // compass card, radians
};

} // namespace rb
