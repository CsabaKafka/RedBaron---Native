#include "render/raster.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace rb {

constexpr double kNear = 1.0;

Raster::Raster(Framebuffer& fb, double focal, double pixelAspect, double cx, double cy)
    : fb_(fb), depth_(fb.px.size(), std::numeric_limits<float>::infinity()),
      owner_(fb.px.size(), 0), fx_(focal), fy_(focal / pixelAspect), cx_(cx < 0 ? fb.width * 0.5 : cx),
      cy_(cy < 0 ? fb.height * 0.5 : cy) {}

Raster::P2 Raster::project(Vec3 v) const {
    return {cx_ + fx_ * v.x / v.y, cy_ - fy_ * v.z / v.y, 1.0 / v.y};
}

void Raster::plot(int x, int y, double w, std::uint8_t c, double bias) {
    if (x < 0 || y < 0 || x >= fb_.width || y >= fb_.height) return;
    const auto i = fb_.index(x, y);
    const auto z = static_cast<float>(1.0 / w);
    if (z > depth_[i] + static_cast<float>(bias)) {
        const auto o = owner_[i];
        const bool decal = o >= partStart_ && dot(owners_[o], owners_.back()) > 0.95 &&
                           z <= depth_[i] + static_cast<float>(decalBias);
        if (!decal) return;
    }
    depth_[i] = std::min(depth_[i], z);
    owner_[i] = static_cast<std::uint32_t>(owners_.size() - 1);
    fb_.px[i] = c;
}

void Raster::polygon(const std::vector<Vec3>& in, std::uint8_t color, double bias) {
    // Normale nach Newell: kommt mit Punkten auf einer Geraden zurecht.
    Vec3 n;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const Vec3 a = in[i], b = in[(i + 1) % in.size()];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    double len = std::sqrt(dot(n, n));
    if (len < 1e-9) len = 1;
    if (dot(n, in[0]) > 0) len = -len; // zum Betrachter drehen
    owners_.push_back({n.x / len, n.y / len, n.z / len});

    // An der Nahebene abschneiden.
    std::vector<P2> p;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const Vec3 a = in[i], b = in[(i + 1) % in.size()];
        if (a.y >= kNear) p.push_back(project(a));
        if ((a.y >= kNear) != (b.y >= kNear)) {
            const double t = (kNear - a.y) / (b.y - a.y);
            p.push_back(project({a.x + t * (b.x - a.x), kNear, a.z + t * (b.z - a.z)}));
        }
    }
    if (p.size() < 3) return;

    double lo = p[0].y, hi = p[0].y;
    for (const auto& q : p) {
        lo = std::min(lo, q.y);
        hi = std::max(hi, q.y);
    }
    const int y0 = static_cast<int>(std::ceil(std::max(lo, 0.0) - 0.5));
    const int y1 = static_cast<int>(std::ceil(std::min(hi, double(fb_.height)) - 0.5));
    // Zeilenweise mit Gerade/Ungerade-Regel: funktioniert auch bei konkaven Polygonen.
    std::vector<std::pair<double, double>> hits; // x, 1/Tiefe
    for (int y = std::max(y0, 0); y < y1; ++y) {
        const double yc = y + 0.5;
        hits.clear();
        for (std::size_t i = 0; i < p.size(); ++i) {
            const P2 &a = p[i], &b = p[(i + 1) % p.size()];
            if ((a.y <= yc) == (b.y <= yc)) continue;
            const double t = (yc - a.y) / (b.y - a.y);
            hits.emplace_back(a.x + t * (b.x - a.x), a.w + t * (b.w - a.w));
        }
        std::sort(hits.begin(), hits.end());
        for (std::size_t i = 0; i + 1 < hits.size(); i += 2) {
            const auto [xa, wa] = hits[i];
            const auto [xb, wb] = hits[i + 1];
            const int x0 = static_cast<int>(std::ceil(std::max(xa, 0.0) - 0.5));
            const int x1 = static_cast<int>(std::ceil(std::min(xb, double(fb_.width)) - 0.5));
            for (int x = x0; x < x1; ++x)
                plot(x, y, wa + (wb - wa) * (x + 0.5 - xa) / (xb - xa), color, bias);
        }
    }
}

bool Raster::isSliver(const std::vector<Vec3>& pts) const {
    double area = 0, extent = 0;
    for (const auto& v : pts)
        if (v.y < kNear) return false;
    const P2 o = project(pts[0]);
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const P2 a = project(pts[i]), b = project(pts[(i + 1) % pts.size()]);
        area += (a.x - o.x) * (b.y - o.y) - (b.x - o.x) * (a.y - o.y);
        extent = std::max(extent, std::hypot(a.x - o.x, a.y - o.y));
    }
    return std::abs(area) / 2 < extent;
}

void Raster::line(Vec3 a, Vec3 b, std::uint8_t color, double bias, int thickness) {
    if (a.y < kNear && b.y < kNear) return;
    owners_.push_back({}); // ohne Normale
    auto clip = [](Vec3 in, Vec3 out) {
        const double t = (kNear - in.y) / (out.y - in.y);
        return Vec3{in.x + t * (out.x - in.x), kNear, in.z + t * (out.z - in.z)};
    };
    if (a.y < kNear) a = clip(b, a);
    if (b.y < kNear) b = clip(a, b);
    const P2 p = project(a), q = project(b);
    const double len = std::max(std::abs(q.x - p.x), std::abs(q.y - p.y));
    const int n = std::clamp(static_cast<int>(std::ceil(len)), 1, 20000);
    const double off = (thickness - 1) * 0.5;
    for (int i = 0; i <= n; ++i) {
        const double t = double(i) / n;
        const int x = static_cast<int>(std::floor(p.x + t * (q.x - p.x) - off));
        const int y = static_cast<int>(std::floor(p.y + t * (q.y - p.y) - off));
        const double w = p.w + t * (q.w - p.w);
        for (int dy = 0; dy < thickness; ++dy)
            for (int dx = 0; dx < thickness; ++dx) plot(x + dx, y + dy, w, color, bias);
    }
}

void Raster::disc(Vec3 c, double radius, std::uint8_t color, double bias) {
    if (c.y < kNear) return;
    owners_.push_back({});
    const P2 p = project(c);
    const double rx = std::max(0.5, fx_ * radius / c.y), ry = std::max(0.5, fy_ * radius / c.y);
    const int x0 = std::max(0, static_cast<int>(p.x - rx)), x1 = std::min(fb_.width - 1, static_cast<int>(p.x + rx));
    const int y0 = std::max(0, static_cast<int>(p.y - ry)), y1 = std::min(fb_.height - 1, static_cast<int>(p.y + ry));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const double dx = (x + 0.5 - p.x) / rx, dy = (y + 0.5 - p.y) / ry;
            if (dx * dx + dy * dy <= 1.0) plot(x, y, p.w, color, bias);
        }
}

namespace {

struct Style {
    std::array<int, 3> state{0, 0, 0};
    std::array<std::uint8_t, 6> zoneColors = kZonePlaceholder;
    bool wireframe = false;
    int thick = 1;
};

// Zeichnet die gewaehlten Alternativen aller Bauteile. place bildet Modellpunkte in
// Kamerakoordinaten ab, turn nur die Drehung (fuer Normalen).
template <class Place, class Turn>
void drawDetail(Raster& r, const Model& m, const Detail& d, const Style& st, Place place, Turn turn) {
    // ANNAHME: Tiefenversatz fuer deckungsgleiche Flaechen, spaetere in der Datei liegen oben.
    const double bias = 1.5; // Modelleinheiten; die Punkte sind auf ganze Einheiten gerundet
    r.decalBias = m.radius * 0.04;
    std::vector<Vec3> pts, poly;
    for (const Part& part : d.parts) {
        pts.clear();
        r.beginPart();
        for (const auto& p : part.points) pts.push_back(place(p));
        const bool switched = part.switchId >= 0 && part.switchId < static_cast<int>(st.state.size());
        const int wanted = switched ? st.state[static_cast<std::size_t>(part.switchId)] : 0;
        for (const Face& f : part.faces) {
            // ANNAHME: fehlt die gewaehlte Alternative, entfaellt das Bauteil.
            if (f.group != wanted) continue;
            const std::uint8_t color = f.zone >= 0 ? st.zoneColors[static_cast<std::size_t>(f.zone)] : f.color1;
            if (st.wireframe) {
                const std::size_t n = f.indices.size();
                for (std::size_t i = 0; i < (n == 2 ? 1 : n); ++i)
                    r.line(pts[f.indices[i]], pts[f.indices[(i + 1) % n]], color, bias, st.thick);
                continue;
            }
            if (f.normal >= 0) {
                const Vec3 n = turn(part.points[static_cast<std::size_t>(f.normal)]);
                if (dot(n, pts[f.indices[0]]) >= 0) continue; // zeigt vom Betrachter weg
            }
            if (f.indices.size() == 2) {
                r.line(pts[f.indices[0]], pts[f.indices[1]], color, bias, st.thick);
            } else {
                poly.clear();
                for (auto i : f.indices) poly.push_back(pts[i]);
                r.polygon(poly, color, bias);
                // ANNAHME: von der Kante gesehene Streben und Tragflaechen bleiben als Linie sichtbar.
                if (f.normal < 0 && r.isSliver(poly))
                    for (std::size_t i = 0; i < poly.size(); ++i) r.line(poly[i], poly[(i + 1) % poly.size()], color, bias, 1);
            }
        }
        for (const Disc& c : part.discs) r.disc(pts[c.point], c.radius, c.color, bias);
    }
}

const Detail& pickDetail(const Model& m, std::size_t detail) {
    if (m.details.empty()) throw FormatError("Modell ohne Detailstufen");
    return m.details[std::min(detail, m.details.size() - 1)];
}

} // namespace

void renderModel(Framebuffer& fb, const Model& m, const ModelView& v) {
    const Detail& d = pickDetail(m, v.detail);
    const double dist = v.distance * m.radius;
    // Modell mit Radius 1 fuellt bei Abstand 2,5 etwa die Bildhoehe.
    Raster r(fb, fb.width * 1.0, v.pixelAspect);
    const double cy = std::cos(v.yaw), sy = std::sin(v.yaw), cp = std::cos(v.pitch), sp = std::sin(v.pitch);
    auto rotate = [&](const Point3& p) {
        const double x = p.x * cy - p.y * sy, y = p.x * sy + p.y * cy;
        return Vec3{x, y * cp - p.z * sp, y * sp + p.z * cp};
    };
    Style st;
    st.state = v.state;
    st.zoneColors = v.zoneColors;
    st.wireframe = v.wireframe;
    st.thick = std::max(1, fb.width / 640); // ANNAHME: Linien in 4-fach 2 Pixel breit
    drawDetail(r, m, d, st, [&](const Point3& p) { auto q = rotate(p); q.y += dist; return q; }, rotate);
}

double horizonRow(const GroundView& v) {
    return v.centerY - v.focal / v.pixelAspect * std::tan(v.pitch);
}

void renderGroundScene(Framebuffer& fb, const Model& m, const GroundView& v) {
    const Detail& d = pickDetail(m, v.detail);
    const double k = fb.width / 320.0, R = m.radius;
    Raster r(fb, v.focal * k, v.pixelAspect, v.centerX * k, v.centerY * k);
    // Boden = tiefster Punkt der gezeichneten Flaechen. Die Punktliste enthaelt auch Normalen,
    // die nicht zur Gestalt gehoeren.
    auto chosen = [&](const Part& part, const Face& f) {
        const bool switched = part.switchId >= 0 && part.switchId < static_cast<int>(v.state.size());
        return f.group == (switched ? v.state[static_cast<std::size_t>(part.switchId)] : 0);
    };
    std::vector<Point3> shape; // Punkte der gezeichneten Flaechen
    for (const Part& part : d.parts)
        for (const Face& f : part.faces)
            if (chosen(part, f))
                for (auto i : f.indices) shape.push_back(part.points[i]);
    if (shape.empty()) return;
    const Point3 low = *std::min_element(shape.begin(), shape.end(), [](auto& a, auto& b) { return a.z < b.z; });
    double tilt = 0; // Nase hoch, Bogenmass
    if (v.restOnTail) {
        double best = -1;
        for (const auto& p : shape)
            if (p.y < low.y - m.radius * 0.1) {
                const double t = std::atan2(double(p.z) - low.z, double(low.y) - p.y);
                if (best < 0 || t < best) best = t;
            }
        if (best > 0) tilt = best;
    }
    const double ct = std::cos(tilt), stl = std::sin(tilt);
    const double ch = std::cos(v.heading), sh = std::sin(v.heading), cp = std::cos(v.pitch), sp = std::sin(v.pitch);
    auto world = [&](const Point3& p) {
        const double y = p.y * ct - p.z * stl, z = p.y * stl + p.z * ct;
        return Vec3{p.x * ch - y * sh, p.x * sh + y * ch, z};
    };
    double ground = world(shape.front()).z;
    for (const auto& p : shape) ground = std::min(ground, world(p).z);
    const Vec3 eye{v.side * R, -v.distance * R, ground + v.height * R};
    auto view = [&](Vec3 w) { // Welt -> Kamera, Kamera um pitch nach unten geneigt
        const Vec3 q = w - eye;
        return Vec3{q.x, q.y * cp - q.z * sp, q.y * sp + q.z * cp};
    };
    auto turn = [&](const Point3& p) {
        const Vec3 w = world(p);
        return Vec3{w.x, w.y * cp - w.z * sp, w.y * sp + w.z * cp};
    };

    // Schatten: alle Flaechen der gewaehlten Alternativen, entlang des Lichts auf den Boden gelegt.
    // ANNAHME: einfarbig, ohne Ruecksicht auf die Blickrichtung.
    if (v.sun.z < 0) {
        r.beginPart();
        std::vector<Vec3> poly;
        for (const Part& part : d.parts) {
            for (const Face& f : part.faces) {
                if (!chosen(part, f)) continue;
                poly.clear();
                for (auto i : f.indices) {
                    const Vec3 w = world(part.points[i]);
                    const double t = (w.z - ground) / -v.sun.z;
                    poly.push_back(view({w.x + t * v.sun.x, w.y + t * v.sun.y, ground}));
                }
                if (poly.size() == 2) r.line(poly[0], poly[1], v.shadowColor, 0, 1);
                else r.polygon(poly, v.shadowColor, 0);
            }
        }
    }

    Style st;
    st.state = v.state;
    st.zoneColors = v.zoneColors;
    st.thick = std::max(1, fb.width / 640);
    drawDetail(r, m, d, st, [&](const Point3& p) { return view(world(p)); }, turn);
}

} // namespace rb
