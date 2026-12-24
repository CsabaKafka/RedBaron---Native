// Klangdaten des Originals fuer AdLib: SIMSNDS.SNG (Klaenge als MIDI-artige Spuren) und SXCODE2.OVL
// (Tontreiber mit Klangfarben). Aufbau in docs/FORMATE.md.
#pragma once
#include <array>
#include <vector>

#include "formats/bytes.h"

namespace rb {

// Ein Schwingungserzeuger einer Klangfarbe, Felder in der Reihenfolge der Datei.
struct AdlibOperator {
    std::uint8_t keyScaleLevel = 0, multiple = 0, feedback = 0, attack = 0, sustain = 0, hold = 0, decay = 0,
                 release = 0, level = 0, tremolo = 0, vibrato = 0, keyScaleRate = 0, modulates = 0;
};
struct AdlibPatch {
    std::array<AdlibOperator, 2> op; // Modulator, Traeger
    std::array<std::uint8_t, 2> wave{};
};
struct AdlibBank {
    std::vector<AdlibPatch> patches;
    std::array<std::uint8_t, 64> loudness{}; // Lautstaerke 0..127, halbiert -> Pegel 0..63
    std::array<std::uint16_t, 48> pitch{};   // Frequenzzahlen einer Oktave in Viertel-Halbtoenen
};
// SXCODE2.OVL: Tabellen aus dem Treiber (ADL:), Klangfarben aus 003:.
AdlibBank parseAdlibBank(ByteView overlay);

// Alle Klaenge einer SNG-Datei, entpackt.
std::vector<Bytes> parseSounds(ByteView sng);

// Letzte Note der ersten AdLib-Spur eines Klangs.
struct HeldNote {
    std::uint8_t program = 0, volume = 127, note = 0, velocity = 0;
    int ticks = 0; // Dauer bis zum Loslassen in Takten der Datei, 0 = Dauerton
};
HeldNote parseNote(ByteView sound);
HeldNote parseHeldNote(ByteView sound); // nur Dauertoene, sonst FormatError

} // namespace rb
