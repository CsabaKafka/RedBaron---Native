// One voice of the sound chip YM3812 (OPL2) of the AdLib card, written from scratch after the published behavior of the
// chip. Only what engine and gun need: without tremolo, vibrato and key scale level (KSL); test_gamedata checks that
// the instruments do not ask for them.
#pragma once
#include <array>
#include <cstdint>

namespace rb {

// Register values of a channel; names after the register number.
struct OplChannel {
    struct Op {
        std::uint8_t r20 = 0, r40 = 0, r60 = 0, r80 = 0, rE0 = 0;
        bool operator==(const Op&) const = default;
    };
    std::array<Op, 2> op; // modulator, carrier
    std::uint8_t rA0 = 0, rB0 = 0, rC0 = 0;
    bool operator==(const OplChannel&) const = default;
};

class Opl2Voice {
public:
    static constexpr int kRate = 49716; // sample rate of the chip, Hz
    void set(const OplChannel& c);      // B0 bit 5 starts the note or lets it fade out
    int sample();                       // next sample, at most +-8168 (one carrier +-4084)
    bool silent() const { return op_[1].stage == Stage::Off; }

private:
    enum class Stage { Off, Attack, Decay, Sustain, Release };
    struct Op {
        std::uint32_t phase = 0; // 19 bits
        int level = 511;         // envelope, 0 = loud, steps of 0.1875 dB
        std::uint32_t clock = 0; // fraction of the next envelope step
        Stage stage = Stage::Off;
    };
    int run(std::size_t i, int modulation);
    void envelope(std::size_t i);

    OplChannel reg_;
    std::array<Op, 2> op_;
    std::array<int, 2> last_{}; // last outputs of the modulator for the feedback
};

} // namespace rb
