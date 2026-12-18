#include "formats/aces.h"

namespace rb {
namespace {

constexpr std::size_t kRecord = 93; // 0xFE und 92 Byte

// Nullterminierte Zeichenkette ab pos (geprueft); pos zeigt danach hinter die 0.
std::string cString(ByteView d, std::size_t& pos, std::size_t end, const char* what) {
    std::string s;
    for (;; ++pos) {
        if (pos >= end) throw FormatError(std::string(what) + ": Zeichenkette nicht abgeschlossen");
        if (d[pos] == 0) break;
        s += static_cast<char>(d[pos]);
    }
    ++pos;
    return s;
}

std::vector<AcePlane> parsePlanes(ByteView d, std::size_t pos, std::size_t end) {
    std::vector<AcePlane> planes;
    for (;;) {
        if (pos >= end) throw FormatError("APLANE.DAT: Ende der Flugzeugliste fehlt");
        if (d[pos] == 0xFD) return planes;
        AcePlane p;
        p.type = d[pos++];
        while (true) {
            if (pos >= end) throw FormatError("APLANE.DAT: Text nicht abgeschlossen");
            if (d[pos] == 0xFD) break;
            p.lines.push_back(cString(d, pos, end, "APLANE.DAT"));
        }
        ++pos; // 0xFD
        planes.push_back(std::move(p));
    }
}

} // namespace

std::vector<Ace> parseAces(ByteView ace, ByteView aplane) {
    std::size_t n = 0;
    while (n * kRecord < ace.size() && ace[n * kRecord] == 0xFE) ++n;
    if (n == 0) throw FormatError("ACE.DAT: keine Asse");
    const std::size_t textBase = n * kRecord + 1;
    if (u8At(ace, n * kRecord, "ACE.DAT") != 0xFD) throw FormatError("ACE.DAT: Textteil fehlt");

    std::vector<Ace> out(n);
    std::vector<std::size_t> starts(n);
    for (std::size_t i = 0; i < n; ++i) {
        Reader r(slice(ace, i * kRecord + 1, kRecord - 1, "ACE.DAT"), "ACE.DAT");
        auto& a = out[i];
        a.side = r.u8();
        a.nation = r.u8();
        a.kills = r.u8();
        starts[i] = textBase + r.u16();
        if (a.side > 1) throw FormatError("ACE.DAT: unbekannte Seite bei Ass " + std::to_string(i));
        if (starts[i] >= ace.size()) throw FormatError("ACE.DAT: Text von Ass " + std::to_string(i) + " liegt außerhalb");
    }
    for (std::size_t i = 0; i < n; ++i) {
        auto& a = out[i];
        std::size_t p = starts[i];
        const std::size_t end = ace.size();
        a.name = cString(ace, p, end, "ACE.DAT");
        a.shortName = cString(ace, p, end, "ACE.DAT");
        for (auto& l : a.bio) l = cString(ace, p, end, "ACE.DAT");
        for (auto& l : a.taunt) l = cString(ace, p, end, "ACE.DAT");
    }

    const std::size_t table = n * 2;
    if (aplane.size() < table) throw FormatError("APLANE.DAT: zu kurz für " + std::to_string(n) + " Asse");
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t at = table + u16At(aplane, i * 2, "APLANE.DAT");
        out[i].planes = parsePlanes(aplane, at, aplane.size());
    }
    return out;
}

int fighterIndex(std::uint8_t type) {
    if (type < 12) return type;
    if (type >= 18 && type < 28) return type - 6;
    return -1;
}

std::vector<std::size_t> aceListOrder(const std::vector<Ace>& aces) {
    std::vector<std::size_t> out;
    for (std::uint8_t side : {std::uint8_t{0}, std::uint8_t{1}}) {
        std::vector<std::size_t> v;
        for (std::size_t i = 0; i < aces.size(); ++i)
            if (aces[i].side == side) v.push_back(i);
        for (std::size_t a = 0; a < v.size(); ++a) {
            std::size_t best = a;
            for (std::size_t b = a + 1; b < v.size(); ++b)
                if (aces[v[b]].kills >= aces[v[best]].kills) best = b;
            std::swap(v[a], v[best]);
        }
        out.insert(out.end(), v.begin(), v.end());
    }
    return out;
}

} // namespace rb
