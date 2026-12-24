// Analog controls: converts the axes of the connected joysticks and pedals into control deflections. Without SDL
// (app/main.cpp reads the devices) and independent of the airplane: whatever is created here applies to every airplane
// with moving parts (app/motion.h). Our addition; dead zone, curve and assignment are ASSUMPTIONS (docs/OPEN.md).
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace rb {

// Deflections -1..1, signs as in MotionState: 1 = to the right, pulled, right rudder.
struct StickState {
    double right = 0, pull = 0, yaw = 0;
    std::optional<double> throttle{}; // throttle 0..1, empty = none connected
    bool gun = false, blip = false;   // button for the gun, cut-out button of the ignition
    bool operator==(const StickState&) const = default;
};

struct JoystickSettings {
    double deadZone = 0.05; // share of the travel around the center that has no effect
    double curve = 0.4;     // 0 = straight curve, 1 = finest around the center
    bool invertRoll = false, invertPitch = false, invertYaw = false, invertThrottle = false;
    // Buttons, counted from 1 as in Windows; 0 = none. Defaults for the URSA MINOR.
    int gunButton = 37, blipButton = 39;
};

struct JoystickDevice {
    std::uint16_t vendor = 0, product = 0;
    std::vector<double> axes; // -1..1, order X, Y, Z, Rx, Ry, Rz, slider (only the existing ones)
    std::vector<bool> buttons{};
};

// Curve of an axis: dead zone without a jump at its edge, then rising steadily to exactly 1 just before the end stop.
double stickCurve(double axis, const JoystickSettings& s);
// All devices together: for every control the largest deflection counts, so twist grip and pedals work side by side.
StickState readSticks(std::span<const JoystickDevice> devices, const JoystickSettings& s);

} // namespace rb
