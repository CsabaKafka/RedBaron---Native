#include "app/motion.h"

#include <algorithm>
#include <cmath>

namespace rb {
namespace {

constexpr double kTwoPi = 6.283185307179586;
// Rotary engine Oberursel U.I: rated power at 1200 rpm. Idle on the ground 500 to 600 rpm according to reports about
// rotary engines in general, not confirmed for the U.I (docs/OPEN.md). ASSUMPTIONS: up to speed about 3 seconds after a
// change; switched off it runs down in about 4 seconds.
constexpr double kFullSpeed = 1200 / 60.0 * kTwoPi, kIdleSpeed = 550 / 60.0 * kTwoPi;
// Throttle of the keys 1 to 9 in the original, scale up to 256 (table in RB.EXE; manual C-5: 1 = idle, 9 = full
// throttle).
constexpr int kGasKeys[] = {0, 43, 86, 128, 160, 180, 200, 232, 256};
constexpr double kLeverWake = 0.02; // the throttle has to move this far to take over
constexpr double kSpinUp = 0.9;                  // time constant, seconds
constexpr double kSpinDown = 1.6, kFriction = 9; // time constant and friction (radians per second^2)
// Between these speeds the individual blades blend into the propeller disc. Faster ones would jump or seem to turn
// backward at 60 frames per second.
constexpr double kBlurFrom = 12, kBlurTo = 35;
// Fuel pressure: the engine holds 0.28 atm, afterwards it escapes slowly. Scale up to 0.5 atm.
constexpr double kPressure = 0.28, kPressureScale = 0.5, kPressureRise = 1.2, kPressureFall = 4;
constexpr double kStickSpeed = 3.5; // Keys: deflection per second
// Joystick: the controls follow with this time constant, short enough not to feel sluggish and long enough to smooth
// steps of the readings. Changes smaller than kStickNoise are noise (otherwise the image would be rendered again all
// the time).
constexpr double kStickFollow = 0.03, kStickNoise = 0.001;
// Gun of the Fokker, synchronized with the propeller. ASSUMPTION: 400 rounds per minute, independent of the engine
// speed; in the original the rate of fire depends on the frame rate. Without ammunition limit and jams (docs/OPEN.md).
constexpr double kShotGap = 60 / 400.0, kFlash = 0.05; // seconds
constexpr char kKeys[] = {'A', 'D', 'W', 'S', 'Y', 'X'};
// Compass card, floating: swings around its rest position with damping. The airplane stands on the ground and does not
// change its heading; only the slipstream on the rudder pushes it around a little while the engine is running, and the
// torque at engine start gives the card a nudge.
constexpr double kCardPeriod = 2.6, kCardDamping = 0.22; // seconds, share of the critical damping
constexpr double kCardYaw = 0.21;                        // 12 degrees at full deflection and full engine speed
constexpr double kCardKick = 0.012;                      // radians per second per radian per second of the engine

double toward(double v, double target, double step) { return v + std::clamp(target - v, -step, step); }

} // namespace

void AircraftMotion::toggleEngine() {
    on_ = !on_;
    gas_ = 0;
    leverLeads_ = false;
    if (on_) cut_ = blip_;
}

bool AircraftMotion::control(char key, bool down) {
    if (key >= '0' && key <= '9') {
        if (down) {
            gas_ = key == '0' ? 1 : kGasKeys[key - '1'] / 256.0; // 0 is the same as 9 (our addition)
            leverLeads_ = false;
        }
        return true;
    }
    if (key == ' ') {
        gunTap_ |= down && !gunKey_;
        gunKey_ = down;
        return true;
    }
    const auto k = std::find(std::begin(kKeys), std::end(kKeys), key);
    if (k == std::end(kKeys)) return false;
    held_[static_cast<std::size_t>(k - kKeys)] = down;
    auto pair = [&](std::size_t i) { return double(held_[i + 1]) - double(held_[i]); };
    warp_.keys = pair(0), elevator_.keys = pair(2), rudder_.keys = pair(4);
    return true;
}

void AircraftMotion::steer(const StickState& s) {
    auto take = [](double& now, double v) {
        // Always take over the center and the end stops exactly.
        if (v == 0 || std::abs(v) == 1 || std::abs(v - now) >= kStickNoise) now = v;
    };
    take(warp_.stick, s.right);
    take(elevator_.stick, s.pull);
    take(rudder_.stick, s.yaw);
    gunTap_ |= s.gun && !gunStick_;
    gunStick_ = s.gun;
    blip_ = s.blip;
    if (on_) cut_ = blip_; // after switching off it stays as it was: a silent engine does not sound again
    if (!s.throttle) {
        lever_.reset();
        leverLeads_ = false;
    } else if (!lever_) {
        lever_ = s.throttle;
    } else if (leverLeads_ || std::abs(*s.throttle - *lever_) >= kLeverWake) {
        take(*lever_, *s.throttle);
        gas_ = *lever_;
        leverLeads_ = true;
    }
}

void AircraftMotion::Axis::update(double s) {
    if (keys != 0) keyed = true;
    if (keyed) {
        value = toward(value, target(), kStickSpeed * s);
        if (keys == 0 && value == target()) keyed = false;
        return;
    }
    value = target() + (value - target()) * std::exp(-s / kStickFollow);
    if (std::abs(value - target()) < kStickNoise / 2) value = target();
}

void AircraftMotion::update(double s) {
    if (s <= 0) return;
    const double before = speed_;
    if (on_ && !cut_) {
        const double wish = kIdleSpeed + (kFullSpeed - kIdleSpeed) * gas_;
        speed_ = wish + (speed_ - wish) * std::exp(-s / (wish > speed_ ? kSpinUp : kSpinDown));
    }
    else speed_ = std::max(0.0, (speed_ + kFriction * kSpinDown) * std::exp(-s / kSpinDown) - kFriction * kSpinDown);
    if (speed_ == 0) on_ = false; // ignition cut until it stopped
    angle_ = std::fmod(angle_ + (before + speed_) / 2 * s, kTwoPi);
    if (speed_ > 0) time_ = std::fmod(time_ + s, 1000.0);
    // Pressure only while the pump on the engine runs along; from idle on the relief valve keeps it.
    const double target = on_ ? kPressure * std::min(1.0, speed_ / kIdleSpeed) : 0;
    pressure_ = target + (pressure_ - target) * std::exp(-s / (target > pressure_ ? kPressureRise : kPressureFall));
    if (!on_ && pressure_ < 0.0005) pressure_ = 0;
    const bool gun = gunStick_ || gunKey_;
    flash_ = std::max(0.0, flash_ - s);
    gunWait_ -= s;
    if (!gun && !gunTap_) gunWait_ = std::max(0.0, gunWait_);
    while ((gun || gunTap_) && gunWait_ <= 0) {
        ++shots_;
        gunWait_ += kShotGap;
        gunTap_ = false;
        flash_ = kFlash;
    }
    for (Axis* a : {&warp_, &elevator_, &rudder_}) a->update(s);
    // When the airplane turns to the right, the card moves to the left as seen by the pilot.
    const double rest = -kCardYaw * rudder_.value * speed_ / kFullSpeed, w = kTwoPi / kCardPeriod;
    cardSpeed_ += kCardKick * (speed_ - before);
    for (double left = s; left > 0; left -= 0.004) {
        const double h = std::min(left, 0.004);
        cardSpeed_ += h * (w * w * (rest - card_) - 2 * kCardDamping * w * cardSpeed_);
        card_ += h * cardSpeed_;
    }
    if (rest == 0 && speed_ == 0 && std::abs(card_) < 0.001 && std::abs(cardSpeed_) < 0.002) card_ = cardSpeed_ = 0;
}

bool AircraftMotion::moving() const {
    return on_ || speed_ > 0 || pressure_ > 0 || warp_.value != warp_.target() || elevator_.value != elevator_.target() ||
           rudder_.value != rudder_.target() || card_ != 0 || cardSpeed_ != 0 || gunStick_ || gunKey_ || gunTap_ ||
           gunWait_ > 0 || flash_ > 0;
}

MotionState AircraftMotion::state() const {
    MotionState m;
    m.rotor = angle_;
    const double t = std::clamp((speed_ - kBlurFrom) / (kBlurTo - kBlurFrom), 0.0, 1.0);
    m.blur = t * t * (3 - 2 * t);
    m.warp = warp_.value;
    m.elevator = elevator_.value;
    m.rudder = rudder_.value;
    // The running engine makes the needles tremble by a good 1 degree; both never go below zero.
    const double shake = speed_ / kFullSpeed;
    m.pressure = std::max(0.0, pressure_ / kPressureScale +
                                   0.005 * shake * (std::sin(time_ * 47) + 0.6 * std::sin(time_ * 71 + 1)));
    // On the ground the altimeter shows zero; when flying, the altitude would be added here.
    m.altitude = 0.002 * shake * (1 + std::sin(time_ * 59));
    m.compass = card_ + 0.006 * shake * std::sin(time_ * 43);
    if (flash_ > 0) m.flash = flash_ / kFlash, m.shot = shots_;
    return m;
}

// In the original the engine speed on the ground tends toward 3/4 of the throttle setting: at throttle 0 the running
// engine sounds at its lowest pitch. So for the sound the speed above idle counts.
EngineTone AircraftMotion::tone(bool outside) const {
    return {on_, std::clamp((speed_ - kIdleSpeed) / (kFullSpeed - kIdleSpeed), 0.0, 1.0), outside, cut_, shots_};
}

} // namespace rb
