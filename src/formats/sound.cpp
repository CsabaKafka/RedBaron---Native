#include "formats/sound.h"

#include <algorithm>
#include <string>

#include "formats/chunk.h"

namespace rb {
namespace {

constexpr std::size_t kPatchBytes = 28, kBankPatches = 48;

AdlibPatch parsePatch(ByteView b) {
    AdlibPatch p;
    std::size_t i = 0;
    for (auto& o : p.op)
        for (std::uint8_t* f : {&o.keyScaleLevel, &o.multiple, &o.feedback, &o.attack, &o.sustain, &o.hold, &o.decay,
                                &o.release, &o.level, &o.tremolo, &o.vibrato, &o.keyScaleRate, &o.modulates})
            *f = b[i++];
    p.wave = {b[i], b[i + 1]};
    return p;
}

} // namespace

AdlibBank parseAdlibBank(ByteView overlay) {
    const auto chunks = parseChunks(overlay);
    AdlibBank bank;

    // Treiber: Kennung mit Laenge davor, dann Tabellen an festen Stellen. Die Kennung und die Pruefung der
    // Werte sichern ab, dass es die bekannte Fassung ist.
    const Bytes driver = unpack(requireChunk(chunks, "ADL").data);
    const auto name = slice(driver, 0x09, 7, "AdLib-Treiber");
    constexpr std::uint8_t kName[7] = {6, 'a', 'd', 'l', 'd', 'r', 'v'};
    if (!std::equal(name.begin(), name.end(), kName)) throw FormatError("AdLib-Treiber: Kennung fehlt");
    const auto loud = slice(driver, 0x624, bank.loudness.size(), "AdLib-Treiber, Pegel");
    std::copy(loud.begin(), loud.end(), bank.loudness.begin());
    if (!std::is_sorted(bank.loudness.begin(), bank.loudness.end()) || bank.loudness.back() != 63)
        throw FormatError("AdLib-Treiber: Pegeltabelle unplausibel");
    for (std::size_t i = 0; i < bank.pitch.size(); ++i) bank.pitch[i] = u16At(driver, 0x22A + 2 * i, "AdLib-Treiber, Tonhoehen");
    if (!std::is_sorted(bank.pitch.begin(), bank.pitch.end()) || bank.pitch.front() == 0 || bank.pitch.back() > 1023)
        throw FormatError("AdLib-Treiber: Tonhöhentabelle unplausibel");

    // Klangfarben: 19 Byte Kopf, 48 Klangfarben, Trennwort, weitere 48 (Trennwort: erst AB, dann CD).
    const Bytes data = unpack(requireChunk(chunks, "003").data);
    Reader r(data, "AdLib-Klangfarben");
    if (r.u8() != 0x89) throw FormatError("AdLib-Klangfarben: Kennung fehlt");
    r.bytes(18);
    for (int half = 0; half < 2; ++half) {
        if (half == 1 && r.u16() != 0xCDAB) throw FormatError("AdLib-Klangfarben: Trennwort fehlt");
        for (std::size_t i = 0; i < kBankPatches; ++i) bank.patches.push_back(parsePatch(r.bytes(kPatchBytes)));
    }
    return bank;
}

std::vector<Bytes> parseSounds(ByteView sng) {
    std::vector<Bytes> out;
    for (const auto& c : parseChunks(sng))
        if (c.id == "SNG") out.push_back(unpack(c.data));
    if (out.empty()) throw FormatError("SNG: keine Klänge");
    return out;
}

HeldNote parseNote(ByteView sound) {
    Reader head(sound, "Klang");
    if (head.u8() != 0x84) throw FormatError("Klang: Kennung fehlt");
    head.u8();
    // Geraeteliste: Nummer, Spuren zu 6 Byte (0, Kennung, Anfang, Laenge), 0xFF; am Ende 0xFF. AdLib = 0.
    for (int device; (device = head.u8()) != 0xFF;)
        for (int first; (first = head.u8()) != 0xFF;) {
            head.u8();
            const std::size_t start = head.u16(), size = head.u16();
            if (device != 0) continue;
            Reader r(slice(sound, start + 2, size, "Klang, Spur"), "Klang, Spur");
            r.bytes(2); // Kanal, Stimmen
            HeldNote note;
            int status = 0, now = 0, struck = 0;
            // Ende der Note; eine neue schlaegt vorher wieder an.
            auto release = [&] { note.ticks = std::max(1, now - struck); };
            while (r.remaining() > 0) {
                const int wait = r.u8();
                if (wait == 0xF8) { // ANNAHME: 240 Takte wie im verwandten Format von Sierra
                    now += 240;
                    continue;
                }
                now += wait;
                int d = r.u8();
                if (d == 0xFC) break;
                if (d >= 0x80) status = d, d = r.u8();
                switch (status >> 4) {
                case 0x8:
                    r.u8();
                    if (d == note.note && note.velocity && !note.ticks) release();
                    break;
                case 0x9:
                    if (const auto v = r.u8()) note.note = static_cast<std::uint8_t>(d), note.velocity = v, note.ticks = 0, struck = now;
                    else if (d == note.note && note.velocity && !note.ticks) release(); // Anschlag 0 = loslassen
                    break;
                case 0xB:
                    if (const auto v = r.u8(); d == 7) note.volume = v;
                    break;
                case 0xC: note.program = static_cast<std::uint8_t>(d); break;
                case 0xE: r.u8(); break;
                default: throw FormatError("Klang: unbekanntes Ereignis " + std::to_string(status));
                }
            }
            if (note.velocity == 0) throw FormatError("Klang: keine Note");
            return note;
        }
    throw FormatError("Klang: keine AdLib-Spur");
}

HeldNote parseHeldNote(ByteView sound) {
    const HeldNote n = parseNote(sound);
    if (n.ticks) throw FormatError("Klang: kein Dauerton");
    return n;
}

} // namespace rb
