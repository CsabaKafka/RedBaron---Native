#include "formats/rbm.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace rb {
namespace {

float f32(Reader& r) {
    const float v = std::bit_cast<float>(r.u32());
    if (!std::isfinite(v) || std::abs(v) > 1000) throw FormatError("RBM: coordinate out of range");
    return v;
}
RbmModel::Point point(Reader& r) {
    RbmModel::Point p;
    for (auto& c : p) c = f32(r);
    return p;
}

} // namespace

RbmModel parseRbm(ByteView d) {
    Reader r(d, "RBM");
    const auto magic = r.bytes(4);
    if (magic[0] != 'R' || magic[1] != 'B' || magic[2] != 'M' || magic[3] != '1') throw FormatError("RBM: wrong tag");
    const std::uint64_t parts = r.u32(), materials = r.u32(), groups = r.u32(), wires = r.u32(), corners = r.u32(),
                        indices = r.u32(), tw = r.u32(), th = r.u32(),
                        poses = r.u32(), poseCorners = r.u32(), poseWires = r.u32();
    // First check the total size, then allocate memory.
    auto power2 = [](std::uint64_t n) { return n > 0 && n <= 8192 && (n & (n - 1)) == 0; };
    if (!power2(tw) || !power2(th)) throw FormatError("RBM: texture size is not a power of two up to 8192");
    const std::uint64_t need = parts * 52 + materials * 4 + groups * 16 + wires * 36 + corners * 23 + indices * 4 +
                               poses * 32 + poseCorners * 16 + poseWires * 28 + 768 + tw * th;
    if (need != r.remaining()) throw FormatError("RBM: file size does not match the header");
    if (indices % 3 != 0) throw FormatError("RBM: number of vertex indices not divisible by 3");

    RbmModel m;
    for (std::uint64_t i = 0; i < parts; ++i) {
        RbmModel::Part p;
        p.name = r.fixedName(24);
        p.pivot = point(r);
        p.axis = point(r);
        p.sweep = f32(r);
        const float len = std::hypot(p.axis[0], p.axis[1], p.axis[2]);
        if (len != 0 && std::abs(len - 1) > 0.01f) throw FormatError("RBM: rotation axis does not have length 1");
        m.parts.push_back(std::move(p));
    }
    for (std::uint64_t i = 0; i < materials; ++i) {
        RbmModel::Material t;
        t.color.r = r.u8();
        t.color.g = r.u8();
        t.color.b = r.u8();
        t.textured = (r.u8() & 1) != 0;
        m.materials.push_back(t);
    }
    for (std::uint64_t i = 0; i < groups; ++i) {
        RbmModel::Group g;
        g.part = r.u32();
        g.material = r.u32();
        g.first = r.u32();
        g.count = r.u32();
        if (g.part >= parts || g.material >= materials || g.first % 3 || g.count % 3 ||
            std::uint64_t{g.first} + g.count > indices)
            throw FormatError("RBM: group points nowhere");
        m.groups.push_back(g);
    }
    for (std::uint64_t i = 0; i < wires; ++i) {
        RbmModel::Wire w;
        w.part = r.u32();
        w.material = r.u32();
        w.a = point(r);
        w.b = point(r);
        const auto sky = r.u32();
        if (sky > 255) throw FormatError("RBM: occlusion outside 0..255");
        w.sky = static_cast<std::uint8_t>(sky);
        if (w.part >= parts || w.material >= materials) throw FormatError("RBM: wire points nowhere");
        m.wires.push_back(w);
    }
    m.pos.resize(corners);
    m.nrm.resize(corners);
    m.uv.resize(corners);
    for (auto& p : m.pos) p = point(r);
    for (auto& n : m.nrm)
        for (auto& c : n) c = static_cast<float>(static_cast<std::int16_t>(r.u16())) / 32767.0f;
    for (auto& t : m.uv)
        for (auto& c : t) c = static_cast<float>(r.u16()) / 65535.0f;
    const auto sky = r.bytes(corners);
    m.sky.assign(sky.begin(), sky.end());
    m.index.resize(indices);
    for (auto& i : m.index) {
        i = r.u32();
        if (i >= corners) throw FormatError("RBM: vertex index too large");
    }
    // First all headers of the poses, then all vertices, then all wire ends.
    std::vector<std::pair<std::uint64_t, std::uint64_t>> sizes;
    std::uint64_t sumCorners = 0, sumWires = 0;
    for (std::uint64_t i = 0; i < poses; ++i) {
        m.poses.push_back({r.fixedName(24), {}, {}});
        const std::uint64_t c = r.u32(), w = r.u32();
        sizes.push_back({c, w});
        sumCorners += c;
        sumWires += w;
    }
    if (sumCorners != poseCorners || sumWires != poseWires) throw FormatError("RBM: size of the poses does not match the header");
    for (std::size_t i = 0; i < m.poses.size(); ++i)
        for (std::uint64_t k = 0; k < sizes[i].first; ++k) {
            const std::uint32_t c = r.u32();
            if (c >= corners) throw FormatError("RBM: pose points nowhere");
            m.poses[i].corners.push_back({c, point(r)});
        }
    for (std::size_t i = 0; i < m.poses.size(); ++i)
        for (std::uint64_t k = 0; k < sizes[i].second; ++k) {
            const std::uint32_t w = r.u32();
            if (w >= wires) throw FormatError("RBM: pose points nowhere");
            const auto a = point(r), b = point(r);
            m.poses[i].wires.push_back({w, a, b});
        }
    for (auto& c : m.texPalette) {
        c.r = r.u8();
        c.g = r.u8();
        c.b = r.u8();
    }
    m.texWidth = static_cast<int>(tw);
    m.texHeight = static_cast<int>(th);
    const auto px = r.bytes(tw * th);
    m.texels.assign(px.begin(), px.end());
    return m;
}

} // namespace rb
