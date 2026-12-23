// Eine Stimme des Klangbausteins YM3812 (OPL2) der AdLib-Karte, nach dem veroeffentlichten Verhalten des
// Bausteins selbst geschrieben. Nur was der Motorklang braucht: ohne Tremolo, Vibrato und die
// tonhoehenabhaengige Daempfung (KSL); test_gamedata prueft, dass die Klangfarben sie nicht verlangen.
#pragma once
#include <array>
#include <cstdint>

namespace rb {

// Registerwerte eines Kanals; Namen nach der Registernummer.
struct OplChannel {
    struct Op {
        std::uint8_t r20 = 0, r40 = 0, r60 = 0, r80 = 0, rE0 = 0;
        bool operator==(const Op&) const = default;
    };
    std::array<Op, 2> op; // Modulator, Traeger
    std::uint8_t rA0 = 0, rB0 = 0, rC0 = 0;
    bool operator==(const OplChannel&) const = default;
};

class Opl2Voice {
public:
    static constexpr int kRate = 49716; // Abtastrate des Bausteins, Hz
    void set(const OplChannel& c);      // B0 Bit 5 startet den Ton oder laesst ihn ausklingen
    int sample();                       // naechster Abtastwert, hoechstens +-8168 (ein Traeger +-4084)
    bool silent() const { return op_[1].stage == Stage::Off; }

private:
    enum class Stage { Off, Attack, Decay, Sustain, Release };
    struct Op {
        std::uint32_t phase = 0; // 19 Bit
        int level = 511;         // Huellkurve, 0 = laut, Schritte von 0,1875 dB
        std::uint32_t clock = 0; // Bruchteil des naechsten Huellkurvenschritts
        Stage stage = Stage::Off;
    };
    int run(std::size_t i, int modulation);
    void envelope(std::size_t i);

    OplChannel reg_;
    std::array<Op, 2> op_;
    std::array<int, 2> last_{}; // letzte Ausgaben des Modulators fuer die Rueckkopplung
};

} // namespace rb
