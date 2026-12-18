#include "formats/fighters.h"

#include <algorithm>
#include <set>
#include <utility>

namespace rb {
namespace {

// Anfaenge der nullterminierten Namen ab pos; leer, wenn der letzte Name nicht abgeschlossen ist.
std::vector<std::size_t> nameStarts(ByteView d, std::size_t pos) {
    std::vector<std::size_t> starts;
    std::size_t begin = pos;
    for (std::size_t i = pos; i < d.size(); ++i)
        if (d[i] == 0) {
            starts.push_back(begin - pos);
            begin = i + 1;
        }
    if (begin != d.size()) return {};
    return starts;
}

std::size_t countEntries(ByteView d) {
    for (std::size_t n = 1; n * 9 < d.size(); ++n) {
        const auto starts = nameStarts(d, n * 9);
        if (starts.size() != n) continue;
        const std::set<std::size_t> valid(starts.begin(), starts.end());
        bool ok = true;
        for (std::size_t i = 0; i < n && ok; ++i) ok = valid.count(u16At(d, i * 9, "FIGHTER.DAT")) != 0;
        if (ok) return n;
    }
    throw FormatError("FIGHTER.DAT: Tabelle und Namensliste passen nicht zusammen");
}

} // namespace

std::vector<Fighter> parseFighters(ByteView dat, ByteView text) {
    const std::size_t n = countEntries(dat);
    std::vector<Fighter> out(n);
    for (std::size_t i = 0; i < n; ++i) {
        Reader r(slice(dat, i * 9, 9, "FIGHTER.DAT"), "FIGHTER.DAT");
        const std::size_t at = n * 9 + r.u16();
        auto& f = out[i];
        f.design = r.u8();
        for (auto& v : f.values) v = r.u8();
        for (std::size_t p = at; dat[p] != 0; ++p) f.name += static_cast<char>(dat[p]); // nullterminiert, geprueft
    }

    const std::size_t table = n * 2;
    if (text.size() < table) throw FormatError("FTEXT.DAT: zu kurz für " + std::to_string(n) + " Texte");
    std::vector<std::size_t> starts(n);
    for (std::size_t i = 0; i < n; ++i) {
        starts[i] = table + u16At(text, i * 2, "FTEXT.DAT");
        if (starts[i] > text.size()) throw FormatError("FTEXT.DAT: Text " + std::to_string(i) + " liegt außerhalb");
    }
    std::vector<std::size_t> sorted = starts;
    sorted.push_back(text.size());
    std::sort(sorted.begin(), sorted.end());
    for (std::size_t i = 0; i < n; ++i) {
        const auto next = std::upper_bound(sorted.begin(), sorted.end(), starts[i]);
        const std::size_t end = next == sorted.end() ? text.size() : *next;
        std::string s;
        for (std::size_t p = starts[i]; p < end; ++p) s += text[p] == 0 ? ' ' : static_cast<char>(text[p]);
        while (!s.empty() && s.back() == ' ') s.pop_back();
        out[i].text = std::move(s);
    }
    return out;
}

std::vector<std::size_t> fighterListOrder(const std::vector<Fighter>& fighters, std::vector<std::size_t> v) {
    auto date = [&](std::size_t i) { return fighters.at(i).values[1] * 12 + fighters.at(i).values[0]; };
    for (std::size_t a = 0; a < v.size(); ++a) {
        std::size_t best = a;
        for (std::size_t b = a + 1; b < v.size(); ++b)
            if (date(v[b]) < date(v[best])) best = b;
        std::swap(v[a], v[best]);
    }
    return v;
}

} // namespace rb
