#include "app/joystick.h"

#include <algorithm>
#include <cmath>

namespace rb {
namespace {

struct Layout {
    std::uint16_t vendor, product;
    int right, pull, yaw, throttle; // number of the axis, -1 = none
};
// Axes from the HID descriptions of our test devices (December 24, 2026). On the URSA MINOR X, Y and Z are 16 bits
// wide, Rx, Ry (mini stick) and the slider 12 bits; ASSUMPTION: Z is the twist grip. T-Rudder, ASSUMPTION: X and Y are
// the toe brakes, Z the rudder. ASSUMPTION: the slider reports its largest value at the rear (idle).
constexpr Layout kLayouts[] = {
    {0x4098, 0xBC2A, 0, 1, 2, 5},    // WINCTRL URSA MINOR Combat Joystick R
    {0x044F, 0xB679, -1, -1, 2, -1}, // Thrustmaster T-Rudder
};
// Unknown device: only the stick. Its third axis may be a throttle.
constexpr Layout kGeneric{0, 0, 0, 1, -1, -1};
constexpr double kLeverEnd = 0.02; // share of the slider travel at both ends: fully idle, full throttle
constexpr double kFull = 0.99; // full deflection from here on, in case a device does not quite report its end stop

const Layout* known(const JoystickDevice& d) {
    for (const auto& l : kLayouts)
        if (l.vendor == d.vendor && l.product == d.product) return &l;
    return nullptr;
}

} // namespace

double stickCurve(double axis, const JoystickSettings& s) {
    const double dead = std::clamp(s.deadZone, 0.0, 0.5), curve = std::clamp(s.curve, 0.0, 1.0);
    const double t = std::clamp((std::abs(axis) - dead) / (kFull - dead), 0.0, 1.0);
    return std::copysign(t * (1 - curve + curve * t * t), axis);
}

StickState readSticks(std::span<const JoystickDevice> devices, const JoystickSettings& s) {
    StickState out;
    // Next to a known stick an unknown device does not count (for example a throttle).
    const bool stick = std::any_of(devices.begin(), devices.end(), [](const JoystickDevice& d) {
        const Layout* l = known(d);
        return l && l->right >= 0;
    });
    for (const auto& d : devices) {
        const Layout* l = known(d);
        if (!l && stick) continue;
        if (!l) l = &kGeneric;
        auto use = [&](int axis, bool invert, double& to) {
            if (axis < 0 || static_cast<std::size_t>(axis) >= d.axes.size()) return;
            const double v = stickCurve(d.axes[static_cast<std::size_t>(axis)], s) * (invert ? -1 : 1);
            if (std::abs(v) > std::abs(to)) to = v;
        };
        use(l->right, s.invertRoll, out.right);
        use(l->pull, s.invertPitch, out.pull); // Y grows when the stick is pulled
        use(l->yaw, s.invertYaw, out.yaw);
        auto pressed = [&](int button) {
            return button >= 1 && static_cast<std::size_t>(button) <= d.buttons.size() && d.buttons[static_cast<std::size_t>(button) - 1];
        };
        out.gun |= pressed(s.gunButton);
        out.blip |= pressed(s.blipButton);
        if (!out.throttle && l->throttle >= 0 && static_cast<std::size_t>(l->throttle) < d.axes.size()) {
            const double v = (1 - d.axes[static_cast<std::size_t>(l->throttle)] * (s.invertThrottle ? -1 : 1)) / 2;
            out.throttle = std::clamp((v - kLeverEnd) / (1 - 2 * kLeverEnd), 0.0, 1.0);
        }
    }
    return out;
}

} // namespace rb
