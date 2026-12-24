// Klang von Motor und MG aus den Klangdaten des Originals (SIMSNDS.SNG, SXCODE2.OVL), gerechnet wie auf der
// AdLib-Karte. Welcher Klang, welche Tonhoehe: aus RB.EXE belegt, siehe docs/FORMATE.md.
#pragma once
#include <atomic>
#include <optional>
#include <span>

#include "audio/opl2.h"
#include "formats/archive.h"
#include "formats/sound.h"

namespace rb {

// Was der Motor gerade tut; ohne running ist er still.
struct EngineTone {
    bool running = false;
    double revs = 0;      // Anteil der vollen Drehzahl im Stand
    bool outside = false; // Aussenansicht: eigener Klang des Originals
    bool cut = false;     // Zuendung unterbrochen: still, auch wenn er noch dreht
    std::optional<std::uint32_t> shots{}; // Schuesse des MG bisher; leer = kein Flugzeug zu hoeren
};

// Registerwerte, die der Treiber fuer eine Note setzt. bend: Tonhoehe 0..16383, 8192 = Mitte.
OplChannel adlibNote(const AdlibBank& bank, const HeldNote& n, int bend, bool keyOn = true);

class EngineSound {
public:
    static constexpr int kRate = Opl2Voice::kRate;
    explicit EngineSound(const GameData& g);
    // Laut RB.EXE: Drehzahl 0..4096 -> Tonhoehe 4000..15000.
    static int bend(double revs);
    void set(const EngineTone& t); // vom Hauptprogramm
    void render(std::span<std::int16_t> out); // vom Ton-Thread, einkanalig mit kRate

private:
    AdlibBank bank_;
    HeldNote inside_, outside_, shot_;
    std::atomic<std::uint32_t> wish_{0}; // Tonhoehe, Bit 16 = laeuft, Bit 17 = aussen
    std::uint32_t now_ = 0;
    std::uint32_t heard_ = 0;           // Stand von EngineTone::shots, nur im Hauptprogramm
    std::atomic<std::uint32_t> due_{0}; // Schuesse, die der Ton-Thread noch anschlagen muss
    int gunRest_ = 0;                   // Abtastwerte bis zum fruehesten naechsten Schuss
    int gunHeld_ = 0;                   // Abtastwerte bis zum Loslassen der Note
    Opl2Voice voice_, gun_;
    double in_ = 0, out_ = 0; // Hochpass
};

} // namespace rb
