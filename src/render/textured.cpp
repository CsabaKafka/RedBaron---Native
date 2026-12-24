#include "render/textured.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

namespace rb {

Texture::Texture(int width, int height, std::vector<Rgb> px) {
    if (width <= 0 || height <= 0 || px.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height))
        throw FormatError("Textur: Bildgröße passt nicht");
    mips_.push_back({width, height, std::move(px)});
    while (mips_.back().w > 1 || mips_.back().h > 1) {
        const Level& a = mips_.back();
        Level b{std::max(1, a.w / 2), std::max(1, a.h / 2), {}};
        b.px.resize(static_cast<std::size_t>(b.w) * static_cast<std::size_t>(b.h));
        for (int y = 0; y < b.h; ++y)
            for (int x = 0; x < b.w; ++x) {
                int s[3] = {2, 2, 2}; // zum Runden
                for (int k = 0; k < 4; ++k) {
                    const int xx = std::min(a.w - 1, 2 * x + (k & 1)), yy = std::min(a.h - 1, 2 * y + (k >> 1));
                    const Rgb c = a.px[static_cast<std::size_t>(yy) * static_cast<std::size_t>(a.w) + static_cast<std::size_t>(xx)];
                    s[0] += c.r, s[1] += c.g, s[2] += c.b;
                }
                b.px[static_cast<std::size_t>(y) * static_cast<std::size_t>(b.w) + static_cast<std::size_t>(x)] = {
                    static_cast<std::uint8_t>(s[0] / 4), static_cast<std::uint8_t>(s[1] / 4), static_cast<std::uint8_t>(s[2] / 4)};
            }
        mips_.push_back(std::move(b));
    }
}

Rgb Texture::sample(double u, double v, int level) const {
    if (mips_.empty()) return {};
    const Level& t = mips_[static_cast<std::size_t>(std::clamp(level, 0, levels() - 1))];
    const double x = std::clamp(u, 0.0, 1.0) * t.w - 0.5, y = (1 - std::clamp(v, 0.0, 1.0)) * t.h - 0.5;
    const double fx = std::floor(x), fy = std::floor(y);
    const int ax = static_cast<int>((x - fx) * 256), ay = static_cast<int>((y - fy) * 256);
    const auto x0 = static_cast<std::size_t>(std::clamp(static_cast<int>(fx), 0, t.w - 1));
    const auto x1 = static_cast<std::size_t>(std::clamp(static_cast<int>(fx) + 1, 0, t.w - 1));
    const auto y0 = static_cast<std::size_t>(std::clamp(static_cast<int>(fy), 0, t.h - 1)) * static_cast<std::size_t>(t.w);
    const auto y1 = static_cast<std::size_t>(std::clamp(static_cast<int>(fy) + 1, 0, t.h - 1)) * static_cast<std::size_t>(t.w);
    const Rgb &a = t.px[y0 + x0], &b = t.px[y0 + x1], &c = t.px[y1 + x0], &d = t.px[y1 + x1];
    auto mix = [&](int p, int q, int r, int s) {
        return static_cast<std::uint8_t>(((p * (256 - ax) + q * ax) * (256 - ay) + (r * (256 - ax) + s * ax) * ay + 32768) >> 16);
    };
    return {mix(a.r, b.r, c.r, d.r), mix(a.g, b.g, c.g, d.g), mix(a.b, b.b, c.b, d.b)};
}

int Texture::levelFor(double uvArea, double pixelArea) const {
    if (mips_.empty() || uvArea <= 0 || pixelArea <= 0) return 0;
    const double texels = uvArea * mips_[0].w * mips_[0].h;
    return std::clamp(static_cast<int>(std::lround(0.5 * std::log2(texels / pixelArea))), 0, levels() - 1);
}

// Verschattung in Helligkeit. ANNAHME, nach Augenschein: Ganz ohne freien Himmel bleiben 0,4 als
// Streulicht, dazwischen die Wurzel, damit die Zifferblaetter im halbdunklen Cockpit lesbar bleiben.
static float skyLight(std::uint8_t sky) { return 0.4f + 0.6f * std::sqrt(static_cast<float>(sky) / 255); }

static Texture modelTexture(const RbmModel& m) {
    std::vector<Rgb> px(m.texels.size());
    for (std::size_t i = 0; i < px.size(); ++i) px[i] = m.texPalette[m.texels[i]];
    return Texture(m.texWidth, m.texHeight, std::move(px));
}

TexturedMesh sceneryMesh(const RbmModel& m) {
    TexturedMesh t;
    const double s = t.unitsPerMeter = kSceneryUnitsPerMeter;
    for (const auto& p : m.pos) t.pos.push_back({p[0] * s, p[1] * s, p[2] * s});
    for (const auto& n : m.nrm) t.nrm.push_back(normalized({n[0], n[1], n[2]}));
    t.uv = m.uv;
    for (auto v : m.sky) t.light.push_back(skyLight(v));
    t.index = m.index;
    for (const auto& g : m.groups) t.groups.push_back({g.first, g.count, m.materials[g.material].color, m.materials[g.material].textured});
    t.texture = modelTexture(m);
    return t;
}

TexturedMesh fitToOriginal(const RbmModel& m, const Model& original) {
    if (original.details.empty()) throw FormatError("Modell ohne Detailstufen");
    if (m.pos.empty()) throw FormatError("RBM: keine Ecken");
    // Ausdehnung des Originals: feinste Stufe, nur Punkte gezeichneter Flaechen (die Punktliste
    // enthaelt auch Normalen).
    constexpr double inf = std::numeric_limits<double>::infinity();
    double tail = inf, nose = -inf, low = inf;
    for (const Part& part : original.details.back().parts)
        for (const Face& f : part.faces) {
            if (f.group != 0) continue;
            for (auto i : f.indices) {
                const auto& p = part.points[i];
                tail = std::min(tail, double(p.y));
                nose = std::max(nose, double(p.y));
                low = std::min(low, double(p.z));
            }
        }
    double y0 = inf, y1 = -inf, z0 = inf;
    for (const auto& p : m.pos) {
        y0 = std::min(y0, double(p[1]));
        y1 = std::max(y1, double(p[1]));
        z0 = std::min(z0, double(p[2]));
    }
    if (!(nose > tail) || !(y1 > y0)) throw FormatError("RBM: Modell ohne Länge");

    TexturedMesh t;
    const double s = t.unitsPerMeter = (nose - tail) / (y1 - y0);
    auto place = [&](const RbmModel::Point& p) { return Vec3{p[0] * s, nose + (p[1] - y1) * s, low + (p[2] - z0) * s}; };
    t.pos.reserve(m.pos.size());
    t.nrm.reserve(m.nrm.size());
    for (const auto& p : m.pos) t.pos.push_back(place(p));
    for (const auto& n : m.nrm) t.nrm.push_back(normalized({n[0], n[1], n[2]}));
    t.uv = m.uv;
    for (auto v : m.sky) t.light.push_back(skyLight(v));
    t.index = m.index;
    for (const auto& g : m.groups) t.groups.push_back({g.first, g.count, m.materials[g.material].color, m.materials[g.material].textured});
    for (const auto& w : m.wires) t.wires.push_back({place(w.a), place(w.b), scaled(m.materials[w.material].color, skyLight(w.sky))});
    std::vector<std::vector<std::uint32_t>> partCorners(m.parts.size());
    for (const auto& g : m.groups) {
        auto& c = partCorners[g.part];
        c.insert(c.end(), m.index.begin() + g.first, m.index.begin() + g.first + g.count);
    }
    for (std::size_t i = 0; i < m.parts.size(); ++i) {
        const auto& p = m.parts[i];
        if (p.name == "Pilotenauge") t.eye = place(p.pivot);
        if ((p.name == "MG" || p.name.starts_with("MG_")) && !partCorners[i].empty()) {
            float front = m.pos[partCorners[i][0]][1];
            for (auto k : partCorners[i]) front = std::max(front, m.pos[k][1]);
            double n = 0;
            RbmModel::Point sum{};
            for (auto k : partCorners[i])
                if (m.pos[k][1] > front - 0.001f) sum[0] += m.pos[k][0], sum[2] += m.pos[k][2], n += 1; // der Rand des Laufs
            t.muzzles.push_back(place({static_cast<float>(sum[0] / n), front, static_cast<float>(sum[2] / n)}));
        }
        if (p.axis == RbmModel::Point{}) continue;
        auto& c = partCorners[i];
        std::sort(c.begin(), c.end());
        c.erase(std::unique(c.begin(), c.end()), c.end());
        t.turning_.push_back({place(p.pivot), normalized({p.axis[0], p.axis[1], p.axis[2]}), p.sweep, p.name, std::move(c), {}});
        auto& turning = t.turning_.back();
        for (const auto& g : m.groups)
            for (std::size_t k = g.first; g.part == i && k < g.first + g.count; k += 3) {
                const auto a = m.index[k], b = m.index[k + 1], d = m.index[k + 2];
                const Vec3 n = cross(t.pos[b] - t.pos[a], t.pos[d] - t.pos[a]);
                if (dot(n, turning.axis) < -0.9 * std::sqrt(dot(n, n))) turning.front.push_back({a, b, d});
            }
    }
    for (std::size_t i = 0; i < m.groups.size(); ++i) {
        const auto& p = m.parts[m.groups[i].part];
        t.groups[i].rotor = p.axis != RbmModel::Point{} && p.sweep == 0;
    }
    constexpr std::array<const char*, 6> names{"Verwindung+", "Verwindung-", "Hoehenruder+", "Hoehenruder-", "Seitenruder+", "Seitenruder-"};
    auto way = [s](const RbmModel::Point& p) { return Vec3{p[0] * s, p[1] * s, p[2] * s}; };
    for (const auto& p : m.poses)
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (p.name != names[i]) continue;
            for (const auto& c : p.corners) t.poses_[i].corners.push_back({c.corner, way(c.move)});
            for (const auto& w : p.wires) t.poses_[i].wires.push_back({w.wire, way(w.a), way(w.b)});
        }
    t.rest_ = t.pos;
    t.restNrm_ = t.nrm;
    t.restWires_ = t.wires;
    t.texture = modelTexture(m);
    t.buildSwept();
    return t;
}

void TexturedMesh::applyPose(const Pose& p, double amount) {
    if (amount <= 0) return;
    for (const auto& c : p.corners) pos[c.corner] = pos[c.corner] + c.move * amount;
    for (const auto& w : p.wires) {
        wires[w.wire].a = wires[w.wire].a + w.a * amount;
        wires[w.wire].b = wires[w.wire].b + w.b * amount;
    }
}

void TexturedMesh::setMotion(const MotionState& s) {
    pos = rest_;
    nrm = restNrm_;
    wires = restWires_;
    buildFlash(s.flash, s.shot);
    rotorBlur = swept.empty() ? 0 : std::clamp(s.blur, 0.0, 1.0);
    // ANNAHME: zwischen Ruhelage und Endstellung geradlinig, die Normalen bleiben (Ausschlaege bis 25 Grad).
    const double warp = std::clamp(s.warp, -1.0, 1.0), elevator = std::clamp(s.elevator, -1.0, 1.0),
                 rudder = std::clamp(s.rudder, -1.0, 1.0);
    applyPose(poses_[0], warp);
    applyPose(poses_[1], -warp);
    applyPose(poses_[2], elevator);
    applyPose(poses_[3], -elevator);
    applyPose(poses_[4], rudder);
    applyPose(poses_[5], -rudder);
    for (const auto& t : turning_) {
        const bool card = t.name == "Kompassrose";
        const double w = t.sweep == 0 ? s.rotor : card ? s.compass : t.sweep * (t.name == "Zeiger_Hoehe" ? s.altitude : s.pressure);
        if (w == 0) continue;
        Vec3 pivot = t.pivot, axis = t.axis;
        if (card && warp != 0 && !t.front.empty()) {
            // Die Rose sitzt im Fluegel: Drehpunkt und Achse wandern mit der Verwindung.
            Vec3 move{}, normal{};
            for (auto i : t.corners) move = move + (pos[i] - rest_[i]) * (1.0 / static_cast<double>(t.corners.size()));
            for (const auto& f : t.front) normal = normal + cross(pos[f[1]] - pos[f[0]], pos[f[2]] - pos[f[0]]);
            pivot = pivot + move;
            axis = normalized(normal * -1.0);
        }
        const double c = std::cos(w), n = std::sin(w);
        auto turn = [&](Vec3 v) { return v * c + cross(axis, v) * n + axis * (dot(axis, v) * (1 - c)); };
        for (auto i : t.corners) {
            pos[i] = pivot + turn(pos[i] - pivot);
            nrm[i] = turn(nrm[i]);
        }
    }
}

// Kurze Flamme vor jeder Muendung: aussen orange mit ungleichen Zacken, innen ein heller Kern. Groesse und Farben sind
// ANNAHMEN nach Augenschein; so gross, dass der Pilot es am MG vorbei sieht.
void TexturedMesh::buildFlash(double strength, std::uint32_t shot) {
    flash.clear();
    if (strength <= 0) return;
    constexpr int kSpikes = 5;
    std::uint32_t seed = shot * 2654435761u + 1;
    auto random = [&] { return (seed = seed * 1664525u + 1013904223u) >> 16 & 1023; };
    for (const Vec3& m : muzzles) {
        const double size = (0.6 + 0.4 * strength) * unitsPerMeter, turn = random() / 1023.0 * 6.283185307179586;
        for (const auto& [length, radius, color, alpha] : {std::tuple{0.40, 0.20, Rgb{255, 160, 50}, 0.5},
                                                           std::tuple{0.26, 0.11, Rgb{255, 240, 190}, 0.8}}) {
            std::array<Vec3, 2 * kSpikes> ring;
            for (std::size_t i = 0; i < ring.size(); ++i) {
                const double w = turn + 3.14159265358979323846 * static_cast<double>(i) / kSpikes;
                const double r = radius * size * (i % 2 ? 0.45 : 0.8 + 0.4 * random() / 1023.0);
                ring[i] = m + Vec3{std::cos(w) * r, 0.4 * length * size, std::sin(w) * r};
            }
            const Vec3 tip = m + Vec3{0, length * size, 0};
            for (std::size_t i = 0; i < ring.size(); ++i) {
                const Vec3 a = ring[i], b = ring[(i + 1) % ring.size()];
                flash.push_back({{m, a, b}, {0, 1, 0}, color, alpha * strength});
                flash.push_back({{tip, a, b}, {0, 1, 0}, color, alpha * strength});
            }
        }
    }
}

void TexturedMesh::buildSwept() {
    constexpr int kRings = 28, kSegments = 48;
    constexpr double pi = 3.14159265358979323846;
    std::vector<std::pair<double, std::vector<SweptFace>>> discs; // Lage auf der Achse, Flaechen
    for (const auto& t : turning_) {
        if (t.sweep != 0) continue;
        double radius = 0;
        for (auto i : t.corners) {
            const Vec3 d = rest_[i] - t.pivot;
            radius = std::max(radius, std::sqrt(dot(d - t.axis * dot(d, t.axis), d - t.axis * dot(d, t.axis))));
        }
        if (radius <= 0) continue;
        struct Ring {
            double area = 0, height = 0, r = 0, g = 0, b = 0;
        };
        std::vector<Ring> ring(kRings);
        std::vector<bool> own(rest_.size());
        for (auto i : t.corners) own[i] = true;
        for (const auto& g : groups) {
            if (!g.rotor || g.count == 0 || !own[index[g.first]]) continue;
            for (std::size_t i = g.first; i < g.first + g.count; i += 3) {
                const auto a = index[i], b = index[i + 1], c = index[i + 2];
                const double facing = dot(cross(rest_[b] - rest_[a], rest_[c] - rest_[a]), t.axis) / 2;
                if (facing <= 0) continue; // nur die Vorderseite, von vorn gesehene Flaeche
                constexpr int n = 6; // Stichproben je Kante
                for (int u = 0; u < n; ++u)
                    for (int v = 0; v < n - u; ++v) {
                        const double q = (u + 1.0 / 3) / n, w = (v + 1.0 / 3) / n, o = 1 - q - w;
                        const Vec3 d = rest_[a] * o + rest_[b] * q + rest_[c] * w - t.pivot;
                        const double h = dot(d, t.axis), r = std::sqrt(std::max(0.0, dot(d, d) - h * h));
                        Ring& k = ring[static_cast<std::size_t>(std::min(kRings - 1, static_cast<int>(r / radius * kRings)))];
                        const Rgb col = g.textured ? texture.sample(uv[a][0] * o + uv[b][0] * q + uv[c][0] * w,
                                                                    uv[a][1] * o + uv[b][1] * q + uv[c][1] * w, 3)
                                                   : g.color;
                        const double f = facing / (n * (n + 1) / 2);
                        k.area += f, k.height += f * h, k.r += f * col.r, k.g += f * col.g, k.b += f * col.b;
                    }
            }
        }
        // Hoehe an den Ringgrenzen: Mittel der Nachbarringe, damit eine geschlossene Flaeche entsteht.
        auto height = [&](int i) {
            double sum = 0, n = 0;
            for (int k : {i - 1, i})
                if (k >= 0 && k < kRings && ring[static_cast<std::size_t>(k)].area > 0)
                    sum += ring[static_cast<std::size_t>(k)].height / ring[static_cast<std::size_t>(k)].area, n += 1;
            return n > 0 ? sum / n : 0;
        };
        const Vec3 x = normalized(cross(t.axis, std::abs(t.axis.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0})), z = cross(t.axis, x);
        std::vector<SweptFace> faces;
        for (int i = 0; i < kRings; ++i) {
            const Ring& k = ring[static_cast<std::size_t>(i)];
            if (k.area <= 0) continue;
            const double r0 = radius * i / kRings, r1 = radius * (i + 1) / kRings, h0 = height(i), h1 = height(i + 1);
            auto at = [&](double r, double h, int s) {
                const double w = 2 * pi * s / kSegments;
                return t.pivot + t.axis * h + (x * std::cos(w) + z * std::sin(w)) * r;
            };
            auto ch = [&](double v) { return static_cast<std::uint8_t>(std::clamp(std::lround(v / k.area), 0L, 255L)); };
            const Rgb col{ch(k.r), ch(k.g), ch(k.b)};
            const double alpha = std::min(1.0, k.area / (pi * (r1 * r1 - r0 * r0)));
            for (int s = 0; s < kSegments; ++s) {
                const Vec3 a = at(r0, h0, s), b = at(r1, h1, s), c = at(r1, h1, s + 1), d = at(r0, h0, s + 1);
                faces.push_back({{a, b, c}, t.axis, col, alpha});
                if (i > 0) faces.push_back({{a, c, d}, t.axis, col, alpha});
            }
        }
        discs.push_back({dot(t.pivot, t.axis), std::move(faces)});
    }
    std::sort(discs.begin(), discs.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (auto& d : discs) swept.insert(swept.end(), d.second.begin(), d.second.end());
}

ColorMatch::ColorMatch(const Palette& pal) : table_(32768) {
    for (int i = 0; i < 32768; ++i) {
        const int r = (i >> 10) * 8 + 4, g = (i >> 5 & 31) * 8 + 4, b = (i & 31) * 8 + 4;
        int best = std::numeric_limits<int>::max();
        for (int c = 0; c < 256; ++c) {
            if (c >= 48 && c <= 63) continue; // Himmel: seine Farben wechseln mit Realistic Sky
            const Rgb q = pal[static_cast<std::size_t>(c)];
            const int dr = q.r - r, dg = q.g - g, db = q.b - b, e = 3 * dr * dr + 6 * dg * dg + db * db;
            if (e < best) best = e, table_[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(c);
        }
    }
}

} // namespace rb
