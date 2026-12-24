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
    Reader r(slice(f, at, 8, "Face"), "Face");
    Face face;
    face.offset = at;
    face.flags = r.u8();
    face.color1 = r.u8();
    face.color2 = r.u8();
    r.skip(2); // presumably EGA colors
    const auto normal = r.u8();
    std::size_t p = base + r.u16();
    if (face.flags & 1) {
        if (normal >= pointCount) throw FormatError("Face: invalid normal index");
        face.normal = normal;
    }
    for (;;) {
        const auto i = u8At(f, p++, "Index list");
        if (i == 0xFF) break;
        if (i >= pointCount) throw FormatError("Face: invalid point index");
        face.indices.push_back(i);
        if (face.indices.size() > 255) throw FormatError("Face: index list without end");
    }
    if (face.indices.size() < 2) throw FormatError("Face with fewer than 2 points");
    return face;
}

static Part parsePart(ByteView f, std::size_t base, std::size_t at) {
    Part part;
    part.switchId = s16At(f, at, "Part");
    const std::size_t nPoints = u8At(f, at + 3, "Part");
    const std::size_t oPoints = base + u16At(f, at + 4, "Part");
    const std::size_t nGroups = u8At(f, at + 6, "Part");
    const std::size_t oGroups = base + u16At(f, at + 8, "Part");
    part.groupCount = static_cast<std::uint8_t>(nGroups);
    for (std::size_t i = 0; i < nPoints; ++i) {
        const auto o = oPoints + i * 6;
        part.points.push_back({s16At(f, o, "Points"), s16At(f, o + 2, "Points"), s16At(f, o + 4, "Points")});
    }
    for (std::size_t g = 0; g < nGroups; ++g) {
        const auto o = oGroups + g * 7;
        const auto type = u8At(f, o, "Face group");
        if (type == 0) {
            const std::size_t n = u8At(f, o + 1, "Face group");
            const std::size_t faces = base + u16At(f, o + 3, "Face group");
            for (std::size_t i = 0; i < n; ++i) {
                part.faces.push_back(parseFace(f, base, faces + i * 8, nPoints));
                part.faces.back().group = static_cast<std::uint8_t>(g);
            }
        } else if (type == 1) {
            Disc d{u16At(f, o + 1, "Circle"), u8At(f, o + 3, "Circle"), u8At(f, o + 4, "Circle")};
            if (d.point >= nPoints) throw FormatError("Circle: invalid point index");
            part.discs.push_back(d);
        } else {
            throw FormatError("Unknown face group type " + std::to_string(type));
        }
    }
    return part;
}

Model parseModelAt(ByteView f, std::size_t base, std::size_t at) {
    const std::size_t h = base + at;
    Model m;
    m.shift = u8At(f, h, "TBL header");
    m.radius = u16At(f, h + 4, "TBL header");
    const std::size_t n = u16At(f, h + 12, "TBL header");
    const std::size_t table = base + u16At(f, h + 14, "TBL header");
    if (n > 16 || m.shift > 15) throw FormatError("Implausible TBL header");
    for (std::size_t i = 0; i < n; ++i) {
        const auto o = table + i * 6;
        Detail d;
        d.threshold = u16At(f, o, "Detail table");
        d.flags = u8At(f, o + 2, "Detail table");
        if (d.flags != 0x40 && d.flags != 0x00) throw FormatError("Detail table: tag byte neither 40 nor 00");
        const std::size_t parts = u8At(f, o + 3, "Detail table");
        const std::size_t partsAt = base + u16At(f, o + 4, "Detail table");
        for (std::size_t k = 0; k < parts; ++k) d.parts.push_back(parsePart(f, base, partsAt + k * 10));
        m.details.push_back(std::move(d));
    }
    return m;
}

Model parseModel(ByteView f) {
    if (!isSingleModel(f)) throw FormatError("Not a single model (different TBL structure)");
    Model m = parseModelAt(f, 0, 8);
    if (m.radius == 0 || m.details.empty()) throw FormatError("Implausible TBL header");
    for (const auto& d : m.details)
        if (d.flags != 0x40) throw FormatError("Detail table: tag byte 40 missing");
    return m;
}

std::vector<Model> parseModelCollection(ByteView f) {
    std::vector<Model> r;
    std::size_t first = f.size();
    for (std::size_t i = 0; 4 * i + 4 <= first; ++i) {
        const std::size_t at = u16At(f, 4 * i, "TBL directory");
        const std::size_t seg = u16At(f, 4 * i + 2, "TBL directory");
        if (seg == 0) throw FormatError("TBL directory: segment 0");
        first = std::min(first, seg * 16);
        r.push_back(parseModelAt(f, seg * 16, at));
    }
    if (r.empty()) throw FormatError("TBL directory is empty");
    return r;
}

Livery parseLivery(ByteView file) {
    Reader r(file, "CLG");
    std::array<std::size_t, 6> counts{};
    for (auto& c : counts) c = r.u16();
    Livery l;
    for (std::size_t z = 0; z < 6; ++z)
        for (std::size_t i = 0; i < counts[z]; ++i) l[z].push_back(std::size_t{r.u16()} + 8);
    if (r.remaining() != 0) throw FormatError("CLG: surplus data");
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
            if (begin == end) throw FormatError("CLG: offset does not hit a face");
            for (auto it = begin; it != end; ++it) {
                Face& f = *it->second;
                if ((f.flags & ~0x21) != 0x80) throw FormatError("CLG: face with unexpected flags");
                if (f.color1 != kZonePlaceholder[z])
                    throw FormatError("CLG: face does not have the placeholder color of its zone");
                f.zone = static_cast<std::int8_t>(z);
            }
        }
}

std::vector<std::string> listModels(const GameData& g) {
    std::vector<std::string> r;
    for (const auto& n : g.list(".TBL")) {
        if (n == "SMOKE.TBL") continue; // matches the header but is not a single airplane model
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
