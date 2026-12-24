#include "app/motion.h"

#include <algorithm>
#include <cmath>

namespace rb {
namespace {

constexpr double kTwoPi = 6.283185307179586;
// Umlaufmotor Oberursel U.I: Nennleistung bei 1200 U/min. Standgas am Boden 500 bis 600 U/min nach Berichten ueber
// Umlaufmotoren allgemein, fuer den U.I nicht belegt (docs/OFFEN.md). ANNAHMEN: nach einer Aenderung in rund 3 Sekunden
// auf Drehzahl; ausgeschaltet laeuft er in rund 4 Sekunden aus.
constexpr double kFullSpeed = 1200 / 60.0 * kTwoPi, kIdleSpeed = 550 / 60.0 * kTwoPi;
// Gas der Tasten 1 bis 9 im Original, Skala bis 256 (Tabelle in RB.EXE; Handbuch C-5: 1 = idle, 9 = full throttle).
constexpr int kGasKeys[] = {0, 43, 86, 128, 160, 180, 200, 232, 256};
constexpr double kLeverWake = 0.02; // so weit muss sich der Schubregler bewegen, um das Gas zu uebernehmen
constexpr double kSpinUp = 0.9;                  // Zeitkonstante, Sekunden
constexpr double kSpinDown = 1.6, kFriction = 9; // Zeitkonstante und Reibung (Bogenmass je Sekunde^2)
// Zwischen diesen Drehzahlen gehen die einzelnen Blaetter in die Kreisflaeche ueber. Schneller wuerden
// sie bei 60 Bildern je Sekunde springen oder scheinbar rueckwaerts laufen.
constexpr double kBlurFrom = 12, kBlurTo = 35;
// Kraftstoffdruck: der Motor haelt 0,28 atm, danach entweicht er langsam. Skala bis 0,5 atm.
constexpr double kPressure = 0.28, kPressureScale = 0.5, kPressureRise = 1.2, kPressureFall = 4;
constexpr double kStickSpeed = 3.5; // Tasten: Ausschlag je Sekunde
// Joystick: Die Ruder folgen mit dieser Zeitkonstante, kurz genug, um nicht traege zu wirken, und lang genug, um
// Stufen der Messwerte zu glaetten. Kleinere Aenderungen als kStickNoise sind Rauschen (sonst rechnet das Bild dauernd neu).
constexpr double kStickFollow = 0.03, kStickNoise = 0.001;
// MG des Fokker, synchronisiert mit dem Propeller. ANNAHME: 400 Schuss je Minute, unabhaengig von der Drehzahl; im
// Original haengt die Schussfolge von der Bildrate ab. Ohne Munitionsgrenze und Ladehemmung (docs/OFFEN.md).
constexpr double kShotGap = 60 / 400.0, kFlash = 0.05; // Sekunden
constexpr char kKeys[] = {'A', 'D', 'W', 'S', 'Y', 'X'};
// Kompassrose, schwimmend gelagert: schwingt gedaempft um ihre Ruhelage. Das Flugzeug steht am Boden und
// aendert seinen Kurs nicht; nur der Schub auf das Seitenruder drueckt es bei laufendem Motor etwas
// herum, und das Drehmoment beim Anlassen stoesst die Rose an.
constexpr double kCardPeriod = 2.6, kCardDamping = 0.22; // Sekunden, Anteil der kritischen Daempfung
constexpr double kCardYaw = 0.21;                        // 12 Grad bei vollem Ausschlag und voller Drehzahl
constexpr double kCardKick = 0.012;                      // Bogenmass je Sekunde je Bogenmass je Sekunde des Motors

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
            gas_ = key == '0' ? 1 : kGasKeys[key - '1'] / 256.0; // 0 wie 9 (Wunsch des Nutzers)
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
        // Mitte und Anschlag immer genau uebernehmen.
        if (v == 0 || std::abs(v) == 1 || std::abs(v - now) >= kStickNoise) now = v;
    };
    take(warp_.stick, s.right);
    take(elevator_.stick, s.pull);
    take(rudder_.stick, s.yaw);
    gunTap_ |= s.gun && !gunStick_;
    gunStick_ = s.gun;
    blip_ = s.blip;
    if (on_) cut_ = blip_; // nach dem Abstellen bleibt es, wie es war: Ein stummer Motor klingt nicht wieder auf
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
    if (speed_ == 0) on_ = false; // Zuendung unterbrochen, bis er stand
    angle_ = std::fmod(angle_ + (before + speed_) / 2 * s, kTwoPi);
    if (speed_ > 0) time_ = std::fmod(time_ + s, 1000.0);
    // Druck nur, solange die Pumpe am Motor mitlaeuft; ab Standgas haelt ihn das Ueberdruckventil.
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
    // Dreht das Flugzeug nach rechts, wandert die Rose vom Piloten aus nach links.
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
    // Der laufende Motor laesst die Zeiger zittern, gut 1 Grad; beide liegen dabei nie unter null.
    const double shake = speed_ / kFullSpeed;
    m.pressure = std::max(0.0, pressure_ / kPressureScale +
                                   0.005 * shake * (std::sin(time_ * 47) + 0.6 * std::sin(time_ * 71 + 1)));
    // Am Boden steht der Hoehenmesser auf null; beim Fliegen kaeme hier die Hoehe dazu.
    m.altitude = 0.002 * shake * (1 + std::sin(time_ * 59));
    m.compass = card_ + 0.006 * shake * std::sin(time_ * 43);
    if (flash_ > 0) m.flash = flash_ / kFlash, m.shot = shots_;
    return m;
}

// Im Original strebt die Drehzahl am Boden auf 3/4 der Gasstellung zu: Bei Gas 0 klingt der laufende Motor in der
// tiefsten Tonhoehe. Daher zaehlt fuer den Klang die Drehzahl ueber dem Standgas.
EngineTone AircraftMotion::tone(bool outside) const {
    return {on_, std::clamp((speed_ - kIdleSpeed) / (kFullSpeed - kIdleSpeed), 0.0, 1.0), outside, cut_, shots_};
}

} // namespace rb
