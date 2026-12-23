#include "audio/opl2.h"

#include <algorithm>
#include <cmath>

namespace rb {
namespace {

// Der Baustein rechnet logarithmisch: Viertelsinus als Daempfung (256 Schritte je Halbierung) und die
// Umkehrung dazu.
struct Tables {
    std::array<int, 256> sine{}, power{};
    Tables() {
        for (int i = 0; i < 256; ++i) {
            sine[static_cast<std::size_t>(i)] =
                static_cast<int>(std::lround(-256 * std::log2(std::sin((i + 0.5) * 3.14159265358979323846 / 512))));
            power[static_cast<std::size_t>(i)] = static_cast<int>(std::lround(1024 * std::exp2((255 - i) / 256.0)));
        }
    }
};

// Ausgabe einer Welle: phase 10 Bit je Schwingung, level = Daempfung in 0,1875 dB.
int wave(int form, int phase, int level) {
    static const Tables t;
    const bool second = phase & 512; // zweite Halbschwingung
    if (form == 1 && second) return 0;
    if (form == 3 && (phase & 256)) return 0;
    const int q = (phase & 256) ? 255 - (phase & 255) : phase & 255;
    const int a = t.sine[static_cast<std::size_t>(q)] + level * 8;
    const int v = (t.power[static_cast<std::size_t>(a & 255)] * 2) >> (a >> 8);
    return form == 0 && second ? -v : v;
}

} // namespace

void Opl2Voice::set(const OplChannel& c) {
    const bool was = reg_.rB0 & 0x20, on = c.rB0 & 0x20;
    reg_ = c;
    if (on && !was)
        for (auto& o : op_) o.phase = 0, o.clock = 0, o.stage = Stage::Attack;
    if (!on && was)
        for (auto& o : op_)
            if (o.stage != Stage::Off) o.stage = Stage::Release;
}

void Opl2Voice::envelope(std::size_t i) {
    Op& o = op_[i];
    const auto& r = reg_.op[i];
    const int sustain = (r.r80 >> 4) == 15 ? 31 * 16 : (r.r80 >> 4) * 16;
    if (o.stage == Stage::Attack && o.level == 0) o.stage = Stage::Decay;
    if (o.stage == Stage::Decay && o.level >= sustain) o.stage = Stage::Sustain;
    int rate = 0;
    switch (o.stage) {
    case Stage::Off: return;
    case Stage::Attack: rate = r.r60 >> 4; break;
    case Stage::Decay: rate = r.r60 & 15; break;
    case Stage::Sustain: rate = (r.r20 & 0x20) ? 0 : r.r80 & 15; break; // Bit 5: Ton halten
    case Stage::Release: rate = r.r80 & 15; break;
    }
    if (rate == 0) return;
    // Hoehere Toene laufen schneller ab: Oktave und oberstes Bit der Frequenzzahl.
    const int key = reg_.rB0 >> 1 & 15;
    const int fine = std::min(63, rate * 4 + ((r.r20 & 0x10) ? key : key >> 2));
    if (o.stage == Stage::Attack && fine >= 60) {
        o.level = 0;
        return;
    }
    // Im Mittel (4 + unterste 2 Bit) * 2^(obere 4 Bit) / 32768 Schritte je Abtastwert.
    o.clock += static_cast<std::uint32_t>(4 + (fine & 3)) << (fine >> 2);
    const int steps = static_cast<int>(o.clock >> 15);
    o.clock &= 0x7FFF;
    if (steps == 0) return;
    if (o.stage == Stage::Attack) o.level = std::max(0, o.level - ((o.level + 1) * steps + 7) / 8);
    else o.level = std::min(511, o.level + steps);
    if (o.stage == Stage::Release && o.level == 511) o.stage = Stage::Off;
}

int Opl2Voice::run(std::size_t i, int modulation) {
    constexpr int kMultiple[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 12, 12, 15, 15}; // 0 = halb
    Op& o = op_[i];
    const auto& r = reg_.op[i];
    envelope(i);
    const int level = std::min(511, o.level + (r.r40 & 63) * 4);
    const int out = o.stage == Stage::Off ? 0 : wave(r.rE0 & 3, (static_cast<int>(o.phase >> 9) + modulation) & 1023, level);
    const std::uint32_t base = (static_cast<std::uint32_t>((reg_.rB0 & 3) << 8 | reg_.rA0) << (reg_.rB0 >> 2 & 7)) >> 1;
    const int m = kMultiple[r.r20 & 15];
    o.phase = (o.phase + (m ? base * static_cast<std::uint32_t>(m) : base >> 1)) & 0x7FFFF;
    return out;
}

int Opl2Voice::sample() {
    const int feedback = reg_.rC0 >> 1 & 7;
    const int first = run(0, feedback ? (last_[0] + last_[1]) >> (9 - feedback) : 0);
    last_ = {last_[1], first};
    // C0 Bit 0: beide Schwingungen addiert, sonst steuert die erste die Phase der zweiten.
    return (reg_.rC0 & 1) ? first + run(1, 0) : run(1, first);
}

} // namespace rb
