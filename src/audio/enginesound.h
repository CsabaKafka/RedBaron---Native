// Sound of engine and gun from the sound data of the original (SIMSNDS.SNG, SXCODE2.OVL), computed as on the AdLib
// card. Which sound and which pitch: confirmed in RB.EXE, see docs/FORMATS.md.
#pragma once
#include <atomic>
#include <optional>
#include <span>

#include "audio/opl2.h"
#include "formats/archive.h"
#include "formats/sound.h"

namespace rb {

// What the engine is doing right now; without running it is silent.
struct EngineTone {
    bool running = false;
    double revs = 0;      // share of the full speed on the ground
    bool outside = false; // outside view: separate sound in the original
    bool cut = false;     // ignition cut: silent even if it still turns
    std::optional<std::uint32_t> shots{}; // shots of the gun so far; empty = no airplane to be heard
};

// Register values that the driver sets for a note. bend: pitch 0..16383, 8192 = center.
OplChannel adlibNote(const AdlibBank& bank, const HeldNote& n, int bend, bool keyOn = true);

class EngineSound {
public:
    static constexpr int kRate = Opl2Voice::kRate;
    explicit EngineSound(const GameData& g);
    // According to RB.EXE: engine speed 0..4096 -> pitch 4000..15000.
    static int bend(double revs);
    void set(const EngineTone& t); // from the main program
    void render(std::span<std::int16_t> out); // from the sound thread, mono with kRate

private:
    AdlibBank bank_;
    HeldNote inside_, outside_, shot_;
    std::atomic<std::uint32_t> wish_{0}; // pitch, bit 16 = running, bit 17 = outside
    std::uint32_t now_ = 0;
    std::uint32_t heard_ = 0;           // value of EngineTone::shots, only in the main program
    std::atomic<std::uint32_t> due_{0}; // shots that the sound thread still has to strike
    int gunRest_ = 0;                   // samples until the next shot at the earliest
    int gunHeld_ = 0;                   // samples until the note is released
    Opl2Voice voice_, gun_;
    double in_ = 0, out_ = 0; // high-pass filter
};

} // namespace rb
