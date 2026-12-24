// Sound data of the original for AdLib: SIMSNDS.SNG (sounds as MIDI-like tracks) and SXCODE2.OVL (sound driver with
// instruments). Structure in docs/FORMATS.md.
#pragma once
#include <array>
#include <vector>

#include "formats/bytes.h"

namespace rb {

// One oscillator of an instrument, fields in the order of the file.
struct AdlibOperator {
    std::uint8_t keyScaleLevel = 0, multiple = 0, feedback = 0, attack = 0, sustain = 0, hold = 0, decay = 0,
                 release = 0, level = 0, tremolo = 0, vibrato = 0, keyScaleRate = 0, modulates = 0;
};
struct AdlibPatch {
    std::array<AdlibOperator, 2> op; // modulator, carrier
    std::array<std::uint8_t, 2> wave{};
};
struct AdlibBank {
    std::vector<AdlibPatch> patches;
    std::array<std::uint8_t, 64> loudness{}; // volume 0..127, halved -> level 0..63
    std::array<std::uint16_t, 48> pitch{};   // frequency numbers of one octave in quarter semitones
};
// SXCODE2.OVL: tables from the driver (ADL:), instruments from 003:.
AdlibBank parseAdlibBank(ByteView overlay);

// All sounds of an SNG file, unpacked.
std::vector<Bytes> parseSounds(ByteView sng);

// Last note of the first AdLib track of a sound.
struct HeldNote {
    std::uint8_t program = 0, volume = 127, note = 0, velocity = 0;
    int ticks = 0; // duration until release in ticks of the file, 0 = sustained note
};
HeldNote parseNote(ByteView sound);
HeldNote parseHeldNote(ByteView sound); // only sustained notes, otherwise FormatError

} // namespace rb
