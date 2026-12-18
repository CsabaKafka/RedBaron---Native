#include "formats/model.h"

#include <algorithm>
#include <map>

namespace rb {

std::size_t Detail::faceCount() const {
    std::size_t n = 0;
    for (const auto& p : parts) n += p.faces.size();
    return n;
}

bool isSingleModel(ByteView f) {
    return f.size() >= 0x18 && f[0] == 8 &&
           std::all_of(f.begin() + 1, f.begin() + 8, [](auto b) { return b == 0; });
}

static Face parseFace(ByteView f, std::size_t base, std::size_t at, std::size_t pointCount) {
    Reader r(slice(f, at, 8, "Fläche"), "Fläche");
    Face face;
    face.offset = at;
    face.flags = r.u8();
    face.color1 = r.u8();
    face.color2 = r.u8();
    r.skip(2); // vermutlich EGA-Farben
    const auto normal = r.u8();
    std::size_t p = base + r.u16();
    if (face.flags & 1) {
        if (normal >= pointCount) throw FormatError("Fläche: Normalenindex ungültig");
        face.normal = normal;
    }
    for (;;) {
        const auto i = u8At(f, p++, "Indexliste");
        if (i == 0xFF) break;
        if (i >= pointCount) throw FormatError("Fläche: Punktindex ungültig");
        face.indices.push_back(i);
        if (face.indices.size() > 255) throw FormatError("Fläche: Indexliste ohne Ende");
    }
    if (face.indices.size() < 2) throw FormatError("Fläche mit weniger als 2 Punkten");
    return face;
}

static Part parsePart(ByteView f, std::size_t base, std::size_t at) {
    Part part;
    part.switchId = s16At(f, at, "Bauteil");
    const std::size_t nPoints = u8At(f, at + 3, "Bauteil");
    const std::size_t oPoints = base + u16At(f, at + 4, "Bauteil");
    const std::size_t nGroups = u8At(f, at + 6, "Bauteil");
    const std::size_t oGroups = base + u16At(f, at + 8, "Bauteil");
    part.groupCount = static_cast<std::uint8_t>(nGroups);
    for (std::size_t i = 0; i < nPoints; ++i) {
        const auto o = oPoints + i * 6;
        part.points.push_back({s16At(f, o, "Punkte"), s16At(f, o + 2, "Punkte"), s16At(f, o + 4, "Punkte")});
    }
    for (std::size_t g = 0; g < nGroups; ++g) {
        const auto o = oGroups + g * 7;
        const auto type = u8At(f, o, "Flächengruppe");
        if (type == 0) {
            const std::size_t n = u8At(f, o + 1, "Flächengruppe");
            const std::size_t faces = base + u16At(f, o + 3, "Flächengruppe");
            for (std::size_t i = 0; i < n; ++i) {
                part.faces.push_back(parseFace(f, base, faces + i * 8, nPoints));
                part.faces.back().group = static_cast<std::uint8_t>(g);
            }
        } else if (type == 1) {
            Disc d{u16At(f, o + 1, "Kreis"), u8At(f, o + 3, "Kreis"), u8At(f, o + 4, "Kreis")};
            if (d.point >= nPoints) throw FormatError("Kreis: Punktindex ungültig");
            part.discs.push_back(d);
        } else {
            throw FormatError("Unbekannter Flächengruppentyp " + std::to_string(type));
        }
    }
    return part;
}

Model parseModelAt(ByteView f, std::size_t base, std::size_t at) {
    const std::size_t h = base + at;
    Model m;
    m.shift = u8At(f, h, "TBL-Kopf");
    m.radius = u16At(f, h + 4, "TBL-Kopf");
    const std::size_t n = u16At(f, h + 12, "TBL-Kopf");
    const std::size_t table = base + u16At(f, h + 14, "TBL-Kopf");
    if (n > 16 || m.shift > 15) throw FormatError("TBL-Kopf unplausibel");
    for (std::size_t i = 0; i < n; ++i) {
        const auto o = table + i * 6;
        Detail d;
        d.threshold = u16At(f, o, "Detailtabelle");
        d.flags = u8At(f, o + 2, "Detailtabelle");
        if (d.flags != 0x40 && d.flags != 0x00) throw FormatError("Detailtabelle: Kennbyte weder 40 noch 00");
        const std::size_t parts = u8At(f, o + 3, "Detailtabelle");
        const std::size_t partsAt = base + u16At(f, o + 4, "Detailtabelle");
        for (std::size_t k = 0; k < parts; ++k) d.parts.push_back(parsePart(f, base, partsAt + k * 10));
        m.details.push_back(std::move(d));
    }
    return m;
}

Model parseModel(ByteView f) {
    if (!isSingleModel(f)) throw FormatError("Kein Einzelmodell (anderer TBL-Aufbau)");
    Model m = parseModelAt(f, 0, 8);
    if (m.radius == 0 || m.details.empty()) throw FormatError("TBL-Kopf unplausibel");
    for (const auto& d : m.details)
        if (d.flags != 0x40) throw FormatError("Detailtabelle: Kennbyte 40 fehlt");
    return m;
}

std::vector<Model> parseModelCollection(ByteView f) {
    std::vector<Model> r;
    std::size_t first = f.size();
    for (std::size_t i = 0; 4 * i + 4 <= first; ++i) {
        const std::size_t at = u16At(f, 4 * i, "TBL-Verzeichnis");
        const std::size_t seg = u16At(f, 4 * i + 2, "TBL-Verzeichnis");
        if (seg == 0) throw FormatError("TBL-Verzeichnis: Segment 0");
        first = std::min(first, seg * 16);
        r.push_back(parseModelAt(f, seg * 16, at));
    }
    if (r.empty()) throw FormatError("TBL-Verzeichnis leer");
    return r;
}

Livery parseLivery(ByteView file) {
    Reader r(file, "CLG");
    std::array<std::size_t, 6> counts{};
    for (auto& c : counts) c = r.u16();
    Livery l;
    for (std::size_t z = 0; z < 6; ++z)
        for (std::size_t i = 0; i < counts[z]; ++i) l[z].push_back(std::size_t{r.u16()} + 8);
    if (r.remaining() != 0) throw FormatError("CLG: überzählige Daten");
    return l;
}

void applyLivery(Model& m, const Livery& l) {
    std::multimap<std::size_t, Face*> byOffset;
    for (auto& d : m.details)
        for (auto& p : d.parts)
            for (auto& f : p.faces) byOffset.emplace(f.offset, &f);
    for (std::size_t z = 0; z < l.size(); ++z)
        for (const auto o : l[z]) {
            const auto [begin, end] = byOffset.equal_range(o);
            if (begin == end) throw FormatError("CLG: Offset trifft keine Fläche");
            for (auto it = begin; it != end; ++it) {
                Face& f = *it->second;
                if ((f.flags & ~0x21) != 0x80) throw FormatError("CLG: Fläche mit unerwarteten Flags");
                if (f.color1 != kZonePlaceholder[z])
                    throw FormatError("CLG: Fläche hat nicht die Platzhalterfarbe ihrer Zone");
                f.zone = static_cast<std::int8_t>(z);
            }
        }
}

std::vector<std::string> listModels(const GameData& g) {
    std::vector<std::string> r;
    for (const auto& n : g.list(".TBL")) {
        if (n == "SMOKE.TBL") continue; // passt zum Kopf, gehoert aber nicht zu Stufe 1
        if (isSingleModel(g.load(n))) r.push_back(n.substr(0, n.size() - 4));
    }
    return r;
}

LoadedModel loadModel(const GameData& g, const std::string& name, Source s) {
    LoadedModel lm;
    lm.name = toUpper(name);
    if (lm.name.ends_with(".TBL")) lm.name.resize(lm.name.size() - 4);
    const auto tbl = lm.name + ".TBL", clg = lm.name + ".CLG";
    lm.source = g.resolve(tbl, s);
    lm.model = parseModel(g.load(tbl, lm.source));
    if (g.has(clg, lm.source)) {
        applyLivery(lm.model, parseLivery(g.load(clg, lm.source)));
        lm.hasLivery = true;
    }
    return lm;
}

} // namespace rb
