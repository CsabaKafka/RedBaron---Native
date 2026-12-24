#include "audio/enginesound.h"

#include <algorithm>
#include <cmath>

namespace rb {
namespace {

// Klangnummern in SIMSNDS.SNG. Belegt in RB.EXE: Die Motorfunktion spielt Klang 2; in Aussenansichten
// ersetzt ihn die Klangtabelle durch Klang 3.
constexpr std::size_t kInside = 2, kOutside = 3;
// Belegt in RB.EXE: Jeder Schuss des eigenen MG spielt Klang 1.
constexpr std::size_t kShot = 1;
// Schuesse, die der Ton-Thread gesammelt vorfindet, folgen in diesem Abstand; mehr als kMostDue verfallen.
constexpr int kTick = EngineSound::kRate / 60; // ANNAHME: 60 Takte je Sekunde
constexpr int kShotRest = EngineSound::kRate / 10;
constexpr std::uint32_t kMostDue = 2;
constexpr int kCenter = 8192; // Tonhoehe ohne Verstimmung
// ANNAHME: volle Drehzahl bedeutet Vollgas im Stand. Dafuer strebt das Original auf 3/4 der Skala zu; das
// letzte Viertel kommt mit der Fluggeschwindigkeit.
constexpr double kFull = 0.75 * 4096;
constexpr std::uint32_t kRunning = 1u << 16, kFromOutside = 1u << 17;

} // namespace

OplChannel adlibNote(const AdlibBank& bank, const HeldNote& n, int bend, bool keyOn) {
    if (n.program >= bank.patches.size()) throw FormatError("Klang: Klangfarbe fehlt");
    const AdlibPatch& p = bank.patches[n.program];
    // Lautstaerke des Kanals und Anschlag, beide ueber die Pegeltabelle.
    auto loud = [&](std::uint8_t v) { return bank.loudness[(v & 127) >> 1] + 1; };
    const int volume = (loud(n.volume) * loud(n.velocity) >> 6) - 1;
    OplChannel c;
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& o = p.op[i];
        // Die Lautstaerke daempft den Traeger; den Modulator nur, wenn beide addiert werden.
        const bool scaled = i == 1 || !p.op[0].modulates;
        const int level = scaled ? 63 - std::max(0, volume) * (63 - (o.level & 63)) / 63 : o.level & 63;
        auto byte = [](int v) { return static_cast<std::uint8_t>(v); };
        c.op[i] = {byte((o.tremolo ? 0x80 : 0) | (o.vibrato ? 0x40 : 0) | (o.hold ? 0x20 : 0) | (o.keyScaleRate ? 0x10 : 0) | (o.multiple & 15)),
                   byte((o.keyScaleLevel & 3) << 6 | level), byte((o.attack & 15) << 4 | (o.decay & 15)),
                   byte((o.sustain & 15) << 4 | (o.release & 15)), byte(p.wave[i] & 3)};
    }
    c.rC0 = static_cast<std::uint8_t>((p.op[0].feedback & 7) << 1 | (p.op[0].modulates ? 0 : 1));
    // Vier Schritte je Halbton; 171 Einheiten der Tonhoehe sind ein Schritt.
    const int step = std::clamp(n.note * 4 + (bend - 8192) / 171, 0, 4 * 127 - 1);
    const int fnum = bank.pitch[static_cast<std::size_t>(step % 48)], octave = std::clamp(step / 48 - 1, 0, 7);
    c.rA0 = static_cast<std::uint8_t>(fnum & 255);
    c.rB0 = static_cast<std::uint8_t>((keyOn ? 0x20 : 0) | octave << 2 | fnum >> 8);
    return c;
}

EngineSound::EngineSound(const GameData& g) : bank_(parseAdlibBank(g.load("SXCODE2.OVL"))) {
    const auto sounds = parseSounds(g.load("SIMSNDS.SNG"));
    if (sounds.size() <= kOutside) throw FormatError("SIMSNDS.SNG: Motorklang fehlt");
    inside_ = parseHeldNote(sounds[kInside]);
    outside_ = parseHeldNote(sounds[kOutside]);
    shot_ = parseNote(sounds[kShot]);
    for (const auto& n : {inside_, outside_, shot_}) adlibNote(bank_, n, 0); // wirft hier statt im Ton-Thread
}

int EngineSound::bend(double revs) {
    const int n = static_cast<int>(std::clamp(revs, 0.0, 4.0 / 3) * kFull);
    return 4000 + (n * (15000 - 4000) >> 12);
}

void EngineSound::set(const EngineTone& t) {
    // Wie im Original klingt der auslaufende Motor weiter, bis die Drehzahl unter 10 von 4096 liegt.
    const bool on = !t.cut && (t.running || t.revs * kFull > 10);
    wish_ = static_cast<std::uint32_t>(bend(t.revs)) | (on ? kRunning : 0) | (t.outside ? kFromOutside : 0);
    if (!t.shots) return;
    if (*t.shots > heard_) due_ += *t.shots - heard_;
    heard_ = *t.shots;
}

void EngineSound::render(std::span<std::int16_t> out) {
    const std::uint32_t wish = wish_;
    if (wish != now_) {
        auto note = [&](std::uint32_t w, bool on) {
            return adlibNote(bank_, (w & kFromOutside) ? outside_ : inside_, static_cast<int>(w & 0xFFFF), on);
        };
        if ((wish ^ now_) & kFromOutside) voice_.set(note(now_, false)); // anderer Klang: neu anschlagen
        voice_.set(note(wish, wish & kRunning));
        now_ = wish;
    }
    gunRest_ = std::max(0, gunRest_ - static_cast<int>(out.size()));
    if (gunRest_ == 0 && due_ > 0) {
        if (due_.fetch_sub(1) > kMostDue) due_ = kMostDue - 1;
        gun_.set(adlibNote(bank_, shot_, kCenter, false)); // neu anschlagen
        gun_.set(adlibNote(bank_, shot_, kCenter));
        gunRest_ = kShotRest;
        gunHeld_ = shot_.ticks * kTick;
    }
    // Die Halbwellen haben einen Gleichanteil, den die Karte mit einem Kondensator abtrennt (hier 8 Hz).
    static const double keep = std::exp(-2 * 3.14159265358979323846 * 8 / kRate);
    constexpr double kGain = 4; // ein Kanal in voller Lautstaerke, ohne zu uebersteuern
    for (auto& s : out) {
        if (gunHeld_ > 0 && --gunHeld_ == 0) gun_.set(adlibNote(bank_, shot_, kCenter, false));
        const double x = voice_.sample() + gun_.sample();
        out_ = keep * (out_ + x - in_);
        in_ = x;
        s = static_cast<std::int16_t>(std::clamp(std::lround(out_ * kGain), -32767L, 32767L));
    }
}

} // namespace rb
