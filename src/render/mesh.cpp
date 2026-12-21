#include "render/mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <tuple>

namespace rb {

namespace {

constexpr double kPi = 3.14159265358979323846;

// ANNAHME (frei gewaehlt, nach Augenschein): Rumpfquerschnitt als Superellipse |x/w|^n + |z/h|^n = 1,
// Rundung n, Ecken je Ring, groesster Abstand der Ringe; Profil NACA 4-stellig.
constexpr double kRoundness = 2.4;
constexpr int kRing = 24;
constexpr double kStationStep = 8;
constexpr double kSmoothing = 18;  // halbe Fensterbreite, Laengsverlauf des Rumpfs geglaettet
constexpr int kChord = 10;          // Profilpunkte je Seite
constexpr double kSpanStep = 10;
constexpr double kWingThickness = 0.09, kWingCamber = 0.035, kCamberAt = 0.4;
constexpr double kTailThickness = 0.07;
constexpr double kDecalLift = 0.5, kDecalEdge = 5;
// Raeder, Propeller und Spanndraehte (ANNAHME, frei gewaehlt): Reifen als Wulst mit 22 % des Radius,
// Radscheibe leicht gewoelbt; der Reifen ist dunkelgrau (67), weil das Schwarz des Originals (192) in
// Echtfarben keine Rundung zeigt. Zweiblattpropeller aus Holz (Farbe 40), groesste Blatttiefe 13 %
// des Radius, Steigungswinkel 20 Grad bei drei Vierteln des Radius, Blatt 55 Grad aus der Senkrechten (genug Abstand zum Boden).
// Spanndraehte in Farbe 65, immer 1 Pixel breit.
constexpr double kTireTube = 0.22;
constexpr std::uint8_t kTireColor = 67, kWoodColor = 40, kWireColor = 65;
// Streben (ANNAHME): Tropfenprofil 7 Einheiten tief, 35 % davon dick, Vorderkante in Flugrichtung.
constexpr double kStrutChord = 7, kStrutThickness = 0.35;
constexpr double kNarrowChord = 12; // schmalere ebene Flaechen sind Streben (Profil wie oben)
constexpr double kBladeChord = 0.13, kBladePitch = 20 * kPi / 180, kBladeAngle = 55 * kPi / 180;

Vec3 pointOf(const Part& p, std::size_t i) {
    const Point3& q = p.points.at(i);
    return {double(q.x), double(q.y), double(q.z)};
}

Vec3 newell(const std::vector<Vec3>& pts) {
    Vec3 n;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Vec3 a = pts[i], b = pts[(i + 1) % pts.size()];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    return n;
}

double spow(double v, double e) { return v < 0 ? -std::pow(-v, e) : std::pow(v, e); }

struct Builder {
    Mesh m;
    std::function<bool(Vec3)> flatAt; // gesetzt: grid schattiert Flaechen mit diesem Mittelpunkt flach

    std::uint32_t add(Vec3 p) {
        m.pos.push_back(p);
        m.nrm.push_back({});
        return static_cast<std::uint32_t>(m.pos.size() - 1);
    }

    // Flaeche mit Ausrichtung nach hint; smooth: Normale zaehlt fuer die Ecken.
    void face(std::vector<std::uint32_t> v, Vec3 hint, const MeshFace& style, bool smooth) {
        std::vector<Vec3> pts;
        for (auto i : v) pts.push_back(m.pos[i]);
        Vec3 n = newell(pts);
        if (dot(n, hint) < 0) {
            std::reverse(v.begin(), v.end());
            n = -n;
        }
        MeshFace f = style;
        f.v = std::move(v);
        f.facing = normalized(n);
        f.smooth = smooth;
        if (smooth)
            for (auto i : f.v) m.nrm[i] = m.nrm[i] + n; // nach Flaeche gewichtet
        m.faces.push_back(std::move(f));
    }

    // Vierecke zwischen benachbarten Reihen und Spalten eines Eckenrasters.
    template <class Hint, class Style>
    void grid(const std::vector<std::vector<std::uint32_t>>& g, bool wrap, Hint hint, Style style) {
        for (std::size_t r = 0; r + 1 < g.size(); ++r) {
            const std::size_t cols = g[r].size();
            for (std::size_t c = 0; c < (wrap ? cols : cols - 1); ++c) {
                const std::size_t c1 = (c + 1) % cols;
                std::vector<std::uint32_t> v{g[r][c], g[r][c1], g[r + 1][c1], g[r + 1][c]};
                Vec3 centre;
                for (auto i : v) centre = centre + m.pos[i] * 0.25;
                const bool smooth = !flatAt || !flatAt(centre);
                face(std::move(v), hint(centre, r, c), style(centre), smooth);
            }
        }
    }

    Mesh finish() {
        for (auto& n : m.nrm) n = normalized(n);
        return std::move(m);
    }
};

// --- Rumpf ---------------------------------------------------------------------------------------

using Point2 = std::pair<double, double>; // x, z eines Rumpfschnitts

struct Station {
    double y = 0, w = 0, top = 0, bot = 0;
    // Kastenrumpf: Umriss des Schnitts als Ring (x, z), gleich viele Ecken in jeder Station, Ecke k in
    // Richtung 2*pi*k/n von der Achse (0, zc) aus, 0 = oben, dann nach rechts. Leer = Superellipse.
    std::vector<Point2> ring;
    double zc() const { return (top + bot) / 2; }
    double hz() const { return (top - bot) / 2; }
};

// Laengsverlauf: Stationen nach y absteigend (Nase zuerst), linear dazwischen.
struct Profile {
    std::vector<Station> st;
    Station at(double y) const {
        if (y >= st.front().y) return st.front();
        if (y <= st.back().y) return st.back();
        for (std::size_t i = 0; i + 1 < st.size(); ++i)
            if (y <= st[i].y && y >= st[i + 1].y) {
                const Station &a = st[i], &b = st[i + 1];
                const double t = a.y == b.y ? 0 : (a.y - y) / (a.y - b.y);
                Station s{y, a.w + t * (b.w - a.w), a.top + t * (b.top - a.top), a.bot + t * (b.bot - a.bot), {}};
                if (a.ring.size() == b.ring.size())
                    for (std::size_t k = 0; k < a.ring.size(); ++k)
                        s.ring.push_back({a.ring[k].first + t * (b.ring[k].first - a.ring[k].first),
                                          a.ring[k].second + t * (b.ring[k].second - a.ring[k].second)});
                return s;
            }
        return st.back();
    }
};

Vec3 ringPoint(const Station& s, double theta) {
    return {s.w * spow(std::sin(theta), 2 / kRoundness), s.y, s.zc() + s.hz() * spow(std::cos(theta), 2 / kRoundness)};
}

// Abstand vom Punkt (cx, cz) in Richtung (dx, dz) (Laenge 1) bis zum Rand des Rings; -1 ohne Treffer.
double rayRing(const std::vector<Point2>& ring, double cx, double cz, double dx, double dz) {
    double best = -1;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const auto [ax, az] = ring[i];
        const auto [bx, bz] = ring[(i + 1) % ring.size()];
        const double ex = bx - ax, ez = bz - az, den = dx * ez - dz * ex;
        if (std::abs(den) < 1e-12) continue;
        const double t = ((ax - cx) * ez - (az - cz) * ex) / den, u = ((ax - cx) * dz - (az - cz) * dx) / den;
        if (t >= 0 && u >= -1e-9 && u <= 1 + 1e-9 && t > best) best = t;
    }
    return best;
}

// Punkt der neuen Rumpfoberflaeche in Richtung des Originalpunkts p, von der Rumpfachse aus.
Vec3 onFuselage(const Profile& pr, Vec3 p, double lift) {
    const Station s = pr.at(p.y);
    const double dx = p.x, dz = p.z - s.zc();
    if (s.w < 0.5 || s.hz() < 0.5 || (std::abs(dx) < 1e-9 && std::abs(dz) < 1e-9)) return p;
    const Vec3 d = normalized({dx, 0, dz});
    if (!s.ring.empty()) {
        const double t = rayRing(s.ring, 0, s.zc(), d.x, d.z);
        if (t < 0) return p;
        return {d.x * (t + lift), p.y, s.zc() + d.z * (t + lift)};
    }
    const double r = std::pow(std::pow(std::abs(dx / s.w), kRoundness) + std::pow(std::abs(dz / s.hz()), kRoundness), -1 / kRoundness);
    return {dx * r + d.x * lift, p.y, s.zc() + dz * r + d.z * lift};
}

// Seitenwand des Rumpfs in der Hoehe z (side +1 rechts, -1 links).
Vec3 fuselageSide(const Profile& pr, double y, double z, double side) {
    const Station s = pr.at(y);
    if (!s.ring.empty()) {
        double x = 0;
        for (std::size_t i = 0; i < s.ring.size(); ++i) {
            const auto [ax, az] = s.ring[i];
            const auto [bx, bz] = s.ring[(i + 1) % s.ring.size()];
            if ((az - z) * (bz - z) > 0 || az == bz) continue;
            x = std::max(x, side * (ax + (bx - ax) * (z - az) / (bz - az)));
        }
        return {side * x, y, z};
    }
    const double dz = std::min(1.0, std::abs(z - s.zc()) / std::max(s.hz(), 1e-6));
    return {side * s.w * std::pow(1 - std::pow(dz, kRoundness), 1 / kRoundness), y, z};
}

// Ring einer Superellipse (runde Motorhaube vor einem Kastenrumpf), Ecken wie bei Station::ring.
std::vector<Point2> roundRing(const Station& s, int n) {
    std::vector<Point2> r;
    for (int k = 0; k < n; ++k) {
        const double th = 2 * kPi * k / n, sx = std::sin(th), cz = std::cos(th);
        double d = 0;
        if (s.w >= 0.5 && s.hz() >= 0.5)
            d = std::pow(std::pow(std::abs(sx / s.w), kRoundness) + std::pow(std::abs(cz / s.hz()), kRoundness), -1 / kRoundness);
        r.push_back({sx * d, s.zc() + cz * d});
    }
    return r;
}

// Ring aus dem Schnitt des Originals: konvexe Huelle der Schnittpunkte (beidseitig gespiegelt, die
// Modelle sind symmetrisch), abgetastet in n Richtungen von (0, zc).
std::vector<Point2> polygonRing(std::vector<Point2> pts, double zc, int n) {
    const std::size_t m = pts.size();
    for (std::size_t i = 0; i < m; ++i) pts.push_back({-pts[i].first, pts[i].second});
    std::sort(pts.begin(), pts.end());
    pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
    if (pts.size() < 3) return {};
    auto cross = [](Point2 o, Point2 a, Point2 b) {
        return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first);
    };
    std::vector<Point2> h(2 * pts.size());
    std::size_t k = 0;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], pts[i]) <= 0) --k;
        h[k++] = pts[i];
    }
    for (std::size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross(h[k - 2], h[k - 1], pts[i - 1]) <= 0) --k;
        h[k++] = pts[i - 1];
    }
    h.resize(k - 1);
    if (h.size() < 3) return {};
    std::vector<Point2> r;
    for (int j = 0; j < n; ++j) {
        const double th = 2 * kPi * j / n, dx = std::sin(th), dz = std::cos(th);
        const double t = rayRing(h, 0, zc, dx, dz);
        if (t < 0) return {};
        r.push_back({dx * t, zc + dz * t});
    }
    return r;
}

bool insidePolygon2(const std::vector<std::pair<double, double>>& poly, double x, double y, double tol) {
    bool in = false;
    double best = 1e30;
    for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const auto [xi, yi] = poly[i];
        const auto [xj, yj] = poly[j];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
        const double ex = xj - xi, ey = yj - yi, l2 = ex * ex + ey * ey;
        const double t = l2 > 0 ? std::clamp(((x - xi) * ex + (y - yi) * ey) / l2, 0.0, 1.0) : 0;
        best = std::min(best, std::hypot(x - xi - t * ex, y - yi - t * ey));
    }
    return in || best <= tol;
}

// Liegt x auf dem ebenen Polygon (innerhalb tol)? Liefert den Abstand zur Ebene oder -1.
double onPolygon(const std::vector<Vec3>& poly, Vec3 x, double tol) {
    const Vec3 n = normalized(newell(poly));
    const double dist = std::abs(dot(n, x - poly[0]));
    // In die Ebene mit der kleinsten Verzerrung projizieren.
    const double ax = std::abs(n.x), ay = std::abs(n.y), az = std::abs(n.z);
    auto proj = [&](Vec3 p) {
        if (ax >= ay && ax >= az) return std::pair{p.y, p.z};
        if (ay >= az) return std::pair{p.x, p.z};
        return std::pair{p.x, p.y};
    };
    std::vector<std::pair<double, double>> q;
    for (const auto& p : poly) q.push_back(proj(p));
    const auto [px, py] = proj(x);
    return insidePolygon2(q, px, py, tol) ? dist : -1;
}

// Schnitt eines Strahls mit einem ebenen Polygon: t oder -1.
double rayPolygon(const std::vector<Vec3>& poly, Vec3 a, Vec3 d) {
    const Vec3 n = normalized(newell(poly));
    const double den = dot(n, d);
    if (std::abs(den) < 1e-9) return -1;
    const double t = dot(n, poly[0] - a) / den;
    if (t <= 0) return -1;
    return onPolygon(poly, a + d * t, 0.5) >= 0 ? t : -1;
}

// Dreiecke eines konvexen Polygons, fein unterteilt (Kantenlaenge hoechstens edge).
std::vector<std::array<Vec3, 3>> subdivide(const std::vector<Vec3>& poly, double edge) {
    std::vector<std::array<Vec3, 3>> out;
    for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
        const Vec3 a = poly[0], b = poly[i], c = poly[i + 1];
        const double l = std::max({std::sqrt(dot(b - a, b - a)), std::sqrt(dot(c - b, c - b)), std::sqrt(dot(a - c, a - c))});
        const int n = std::clamp(static_cast<int>(std::ceil(l / edge)), 1, 40);
        auto p = [&](int u, int v) { return a + (b - a) * (double(u) / n) + (c - a) * (double(v) / n); };
        for (int u = 0; u < n; ++u)
            for (int v = 0; u + v < n; ++v) {
                out.push_back({p(u, v), p(u + 1, v), p(u, v + 1)});
                if (u + v + 1 < n) out.push_back({p(u + 1, v), p(u + 1, v + 1), p(u, v + 1)});
            }
    }
    return out;
}

// --- Tragflaechen und Leitwerke ------------------------------------------------------------------

enum class Axis { X, Z }; // Ebene x = const (Seitenleitwerk) oder z = const (Tragflaeche, Hoehenleitwerk)

// Ebene eines Vielecks: d = plane + tiltS * s + tiltY * y mit d = z (Achse Z, s = x) oder d = x
// (Achse X, s = z). Leicht geneigte Ebenen (bis 15 Grad, Abweichung hoechstens 1 Einheit) zaehlen
// mit, etwa das Hoehenleitwerk des Dreideckers.
struct Plane {
    Axis axis = Axis::Z;
    double plane = 0, tiltS = 0, tiltY = 0;
    bool operator<(const Plane& o) const { return std::tie(axis, plane, tiltS, tiltY) < std::tie(o.axis, o.plane, o.tiltS, o.tiltY); }
};

bool fitPlane(const std::vector<Vec3>& poly, Axis axis, Plane& out) {
    auto sd = [&](Vec3 p) { return axis == Axis::Z ? std::array<double, 3>{p.x, p.y, p.z} : std::array<double, 3>{p.z, p.y, p.x}; };
    bool same = true;
    for (const auto& p : poly) same = same && sd(p)[2] == sd(poly[0])[2];
    out = {axis, sd(poly[0])[2], 0, 0};
    if (same) return true;
    // kleinste Quadrate fuer d = a + b s + c y
    double m[3][4] = {};
    for (const auto& p : poly) {
        const auto [s, y, d] = sd(p);
        const double r[3] = {1, s, y};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) m[i][j] += r[i] * r[j];
            m[i][3] += r[i] * d;
        }
    }
    for (int c = 0; c < 3; ++c) { // Gauss mit Pivotsuche
        int piv = c;
        for (int r = c + 1; r < 3; ++r)
            if (std::abs(m[r][c]) > std::abs(m[piv][c])) piv = r;
        if (std::abs(m[piv][c]) < 1e-9) return false;
        for (int k = 0; k < 4; ++k) std::swap(m[c][k], m[piv][k]);
        for (int r = 0; r < 3; ++r) {
            if (r == c) continue;
            const double f = m[r][c] / m[c][c];
            for (int k = 0; k < 4; ++k) m[r][k] -= f * m[c][k];
        }
    }
    out.plane = m[0][3] / m[0][0];
    out.tiltS = m[1][3] / m[1][1];
    out.tiltY = m[2][3] / m[2][2];
    if (std::hypot(out.tiltS, out.tiltY) > std::tan(15 * kPi / 180)) return false;
    for (const auto& p : poly) {
        const auto [s, y, d] = sd(p);
        if (std::abs(out.plane + out.tiltS * s + out.tiltY * y - d) > 1) return false;
    }
    return true;
}

bool planeOf(const std::vector<Vec3>& poly, Plane& out) {
    if (poly.size() < 3) return false;
    bool sameX = true, sameZ = true;
    for (const auto& p : poly) {
        sameX = sameX && p.x == poly[0].x;
        sameZ = sameZ && p.z == poly[0].z;
    }
    if (sameZ) return fitPlane(poly, Axis::Z, out);
    if (sameX) return fitPlane(poly, Axis::X, out);
    return fitPlane(poly, Axis::Z, out) || fitPlane(poly, Axis::X, out);
}

struct Surface {
    Axis axis = Axis::Z;
    double plane = 0, tiltS = 0, tiltY = 0;
    std::vector<std::vector<std::pair<double, double>>> polys; // (Spannweite s, Laengsachse y)
    MeshFace style;
    double thickness = kTailThickness, camber = 0;
    bool wing = false; // Tragflaeche (sonst Leitwerk oder Verkleidung)

    double smin() const {
        double v = 1e30;
        for (const auto& p : polys)
            for (const auto& q : p) v = std::min(v, q.first);
        return v;
    }
    double smax() const {
        double v = -1e30;
        for (const auto& p : polys)
            for (const auto& q : p) v = std::max(v, q.first);
        return v;
    }
    // Profilsehne bei s: vorn yhi, hinten ylo. false, wenn s ausserhalb liegt.
    bool chord(double s, double& ylo, double& yhi) const {
        ylo = 1e30;
        yhi = -1e30;
        for (const auto& p : polys)
            for (std::size_t i = 0; i < p.size(); ++i) {
                const auto [s0, y0] = p[i];
                const auto [s1, y1] = p[(i + 1) % p.size()];
                if (s0 == s1) {
                    if (std::abs(s0 - s) < 1e-6) {
                        ylo = std::min({ylo, y0, y1});
                        yhi = std::max({yhi, y0, y1});
                    }
                    continue;
                }
                if ((s0 - s) * (s1 - s) > 0) continue;
                const double y = y0 + (y1 - y0) * (s - s0) / (s1 - s0);
                ylo = std::min(ylo, y);
                yhi = std::max(yhi, y);
            }
        return ylo <= yhi;
    }
    // u: 0 = Vorderkante, 1 = Hinterkante; Rueckgabe in Sehnenlaengen.
    static double halfThickness(double t, double u) {
        return 5 * t * (0.2969 * std::sqrt(u) - 0.1260 * u - 0.3516 * u * u + 0.2843 * u * u * u - 0.1036 * u * u * u * u);
    }
    // Woelbungslinie, um die halbe Woelbung abgesenkt: das Profil liegt mittig um die Originalebene.
    double meanLine(double u) const {
        if (camber == 0) return 0;
        const double p = kCamberAt;
        const double m = u < p ? camber / (p * p) * (2 * p * u - u * u) : camber / ((1 - p) * (1 - p)) * (1 - 2 * p + 2 * p * u - u * u);
        return m - camber / 2;
    }
    double at(double s, double y) const { return plane + tiltS * s + tiltY * y; } // Mittelebene
    Vec3 place(double s, double y, double d) const { return axis == Axis::Z ? Vec3{s, y, d} : Vec3{d, y, s}; }
    Vec3 normalDir() const { return axis == Axis::Z ? Vec3{0, 0, 1} : Vec3{1, 0, 0}; }
    Vec3 spanDir() const { return axis == Axis::Z ? Vec3{1, 0, 0} : Vec3{0, 0, 1}; }
    // Punkt auf der Oberseite (side +1) oder Unterseite (-1) ueber (s, y).
    Vec3 onSurface(double s, double y, int side, double lift) const {
        double ylo, yhi;
        if (!chord(s, ylo, yhi)) return place(s, y, at(s, y) + side * lift);
        const double c = std::max(yhi - ylo, 1e-6);
        const double u = std::clamp((yhi - y) / c, 0.0, 1.0);
        return place(s, y, at(s, y) + (meanLine(u) + side * halfThickness(thickness, u)) * c + side * lift);
    }
};

void buildSurface(Builder& b, const Surface& sf) {
    const double s0 = sf.smin(), s1 = sf.smax();
    if (s1 - s0 < 1) return;
    std::vector<double> ss;
    for (const auto& p : sf.polys)
        for (const auto& q : p) ss.push_back(q.first);
    std::sort(ss.begin(), ss.end());
    ss.erase(std::unique(ss.begin(), ss.end(), [](double a, double c) { return std::abs(a - c) < 0.01; }), ss.end());
    std::vector<double> st;
    for (std::size_t i = 0; i + 1 < ss.size(); ++i) {
        const int n = std::max(1, static_cast<int>(std::ceil((ss[i + 1] - ss[i]) / kSpanStep)));
        for (int k = 0; k < n; ++k) st.push_back(ss[i] + (ss[i + 1] - ss[i]) * k / n);
    }
    st.push_back(ss.back());
    st.front() += 0.02; // Enden knapp innen, damit die Sehne eindeutig ist
    st.back() -= 0.02;

    std::vector<double> us(kChord + 1);
    for (int k = 0; k <= kChord; ++k) us[static_cast<std::size_t>(k)] = (1 - std::cos(kPi * k / kChord)) / 2;
    // Profilschleife: Oberseite von der Hinterkante zur Vorderkante, dann Unterseite zurueck.
    std::vector<std::pair<double, int>> loop;
    for (int k = kChord; k >= 0; --k) loop.push_back({us[static_cast<std::size_t>(k)], +1});
    for (int k = 1; k <= kChord; ++k) loop.push_back({us[static_cast<std::size_t>(k)], -1});

    std::vector<std::vector<std::uint32_t>> g;
    std::vector<double> chords;
    for (double s : st) {
        double ylo, yhi;
        if (!sf.chord(s, ylo, yhi)) continue;
        const double c = yhi - ylo;
        std::vector<std::uint32_t> row;
        for (const auto& [u, side] : loop)
            row.push_back(b.add(sf.place(s, yhi - u * c, sf.at(s, yhi - u * c) + (sf.meanLine(u) + side * Surface::halfThickness(sf.thickness, u)) * c)));
        g.push_back(std::move(row));
        chords.push_back(c);
    }
    if (g.size() < 2) return;
    const Vec3 nd = sf.normalDir();
    const auto half = static_cast<std::size_t>(kChord);
    b.grid(g, false, [&](Vec3, std::size_t, std::size_t c) { return c < half ? nd : -nd; }, [&](Vec3) { return sf.style; });
    // Endflaechen, wo die Sehne nicht auf null zulaeuft.
    const Vec3 sd = sf.spanDir();
    for (const bool last : {false, true}) {
        if ((last ? chords.back() : chords.front()) < 1) continue;
        std::vector<std::uint32_t> cap;
        for (auto i : (last ? g.back() : g.front())) cap.push_back(b.add(b.m.pos[i]));
        b.face(std::move(cap), last ? sd : -sd, sf.style, false);
    }
}

// Rad: Drehkoerper um die x-Achse durch centre; Profil aus Radscheibe (Farbe disc) und Reifen.
void buildWheel(Builder& b, Vec3 centre, double radius, std::uint8_t disc) {
    const double tube = kTireTube * radius, rim = radius - 2 * tube, hubBulge = tube * 0.9;
    // Profilpunkte (Abstand zur Achse, Versatz in x), von der Nabe aussen ueber den Reifen zur Nabe innen.
    std::vector<std::pair<double, double>> diskOut, tire, diskIn;
    // Reifenquerschnitt: Kreis um (rim + tube, 0); er beginnt und endet bei 150 Grad, wo die Scheibe
    // ansetzt (0 Grad = aeusserster Umfang).
    constexpr int dn = 4, tn = 12;
    constexpr double join = 150 * kPi / 180;
    const double rimJ = rim + tube * (1 + std::cos(join)), dxJ = tube * std::sin(join);
    for (int i = 0; i <= dn; ++i) {
        const double t = double(i) / dn; // Scheibe: zur Nabe hin gewoelbt
        diskOut.push_back({rimJ * t, dxJ + (hubBulge - dxJ) * (1 - t * t)});
    }
    for (int i = 0; i <= tn; ++i) {
        const double psi = join - 2 * join * i / tn;
        tire.push_back({rim + tube + tube * std::cos(psi), tube * std::sin(psi)});
    }
    for (int i = dn; i >= 0; --i) {
        const double t = double(i) / dn;
        diskIn.push_back({rimJ * t, -(dxJ + (hubBulge - dxJ) * (1 - t * t))});
    }
    MeshFace discStyle, tireStyle;
    discStyle.color = disc;
    tireStyle.color = kTireColor;
    discStyle.bias = tireStyle.bias = 0.3;
    auto revolve = [&](const std::vector<std::pair<double, double>>& prof, const MeshFace& st) {
        std::vector<std::vector<std::uint32_t>> g;
        for (const auto& [rho, dx] : prof) {
            std::vector<std::uint32_t> row;
            for (int k = 0; k < kRing; ++k) {
                const double a = 2 * kPi * k / kRing;
                row.push_back(b.add({centre.x + dx, centre.y + rho * std::cos(a), centre.z + rho * std::sin(a)}));
            }
            g.push_back(std::move(row));
        }
        b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) {
            const Vec3 r{0, c.y - centre.y, c.z - centre.z};
            return normalized(r) + Vec3{c.x - centre.x, 0, 0} * (1.0 / std::max(tube, 1e-6));
        }, [&](Vec3) { return st; });
    };
    revolve(diskOut, discStyle);
    revolve(tire, tireStyle);
    revolve(diskIn, discStyle);
}

// Zweiblattpropeller in der Ebene y = hub.y, Drehachse parallel zu y.
void buildPropeller(Builder& b, Vec3 hub, double radius) {
    MeshFace st;
    st.color = kWoodColor;
    st.bias = 0.3;
    const double pitch = 2 * kPi * 0.75 * radius * std::tan(kBladePitch); // Steigung
    constexpr int spans = 14, chordN = 6;
    for (int blade = 0; blade < 2; ++blade) {
        const double phi = kBladeAngle + kPi * blade;
        const Vec3 e{std::sin(phi), 0, std::cos(phi)}; // Blattachse
        const Vec3 t{std::cos(phi), 0, -std::sin(phi)}; // Drehrichtung
        const Vec3 a{0, 1, 0};
        std::vector<std::vector<std::uint32_t>> g;
        for (int i = 0; i <= spans; ++i) {
            const double x = 0.12 + 0.88 * (1 - std::cos(kPi / 2 * i / spans)); // zur Spitze dichter
            const double r = std::min(1.0, x) * radius;
            const double beta = std::atan(pitch / (2 * kPi * std::max(r, 1.0)));
            double width = std::sqrt(std::max(0.0, 1 - std::pow((x - 0.6) / 0.62, 2)));
            if (x > 0.88) width *= std::sqrt(std::max(0.0, 1 - std::pow((x - 0.88) / 0.12, 2)));
            const double c = std::max(kBladeChord * radius * width, 0.01);
            const double thick = 0.25 - 0.17 * (x - 0.12) / 0.88; // Dicke im Verhaeltnis zur Tiefe
            const Vec3 chordDir = t * std::cos(beta) + a * std::sin(beta); // zur Vorderkante
            const Vec3 up = a * std::cos(beta) - t * std::sin(beta);        // Saugseite nach vorn
            const Vec3 centre = hub + e * r;
            std::vector<std::uint32_t> row;
            for (int k = 0; k <= 2 * chordN; ++k) {
                const bool upper = k <= chordN;
                const double u = (1 - std::cos(kPi * (upper ? chordN - k : k - chordN) / chordN)) / 2;
                const double h = Surface::halfThickness(thick, u) * c * (upper ? 1 : -1) + 0.02 * c * std::sin(kPi * u);
                row.push_back(b.add(centre + chordDir * (c * (0.4 - u)) + up * h));
            }
            g.push_back(std::move(row));
        }
        b.grid(g, false, [&](Vec3, std::size_t, std::size_t k) { return k < static_cast<std::size_t>(chordN) ? a : -a; },
               [&](Vec3) { return st; });
    }
}

// Strebe von a nach c als Rohr mit Tropfenprofil. Darunter bleibt die Linie des Originals (1 Pixel),
// damit die Strebe auch dort sichtbar ist, wo das Rohr schmaler als ein Pixel waere.
void buildStrut(Builder& b, Vec3 a, Vec3 c, const MeshFace& style) {
    MeshFace line = style;
    line.thin = true;
    line.v = {b.add(a), b.add(c)};
    b.m.faces.push_back(line);
    const Vec3 axis = normalized(c - a);
    if (dot(c - a, c - a) < 1) return;
    Vec3 chord = Vec3{0, 1, 0} - axis * axis.y; // Flugrichtung quer zur Strebe
    if (dot(chord, chord) < 1e-4) chord = Vec3{1, 0, 0} - axis * axis.x;
    chord = normalized(chord);
    const Vec3 side = normalized(cross(axis, chord));
    constexpr int n = 6;
    std::vector<std::pair<double, int>> loop; // (u, Seite), Hinterkante -> Vorderkante -> Hinterkante
    for (int k = n; k >= 0; --k) loop.push_back({(1 - std::cos(kPi * k / n)) / 2, +1});
    for (int k = 1; k < n; ++k) loop.push_back({(1 - std::cos(kPi * k / n)) / 2, -1});
    MeshFace st = style;
    st.bias = 0.3;
    std::vector<std::vector<std::uint32_t>> g;
    for (const Vec3 end : {a, c}) {
        std::vector<std::uint32_t> row;
        for (const auto& [u, sd] : loop)
            row.push_back(b.add(end + chord * (kStrutChord * (0.35 - u)) + side * (sd * kStrutChord * Surface::halfThickness(kStrutThickness, u))));
        g.push_back(std::move(row));
    }
    const Vec3 mid = (a + c) * 0.5;
    b.grid(g, true, [&](Vec3 p, std::size_t, std::size_t) { const Vec3 r = p - mid; return r - axis * dot(r, axis); }, [&](Vec3) { return st; });
    for (int e = 0; e < 2; ++e) { // Enden (meist in Flaeche oder Rumpf verborgen)
        std::vector<std::uint32_t> cap;
        for (auto i : g[static_cast<std::size_t>(e)]) cap.push_back(b.add(b.m.pos[i]));
        b.face(std::move(cap), e == 0 ? -axis : axis, st, false);
    }
}

std::pair<double, double> to2(const Surface& sf, Vec3 p) { return sf.axis == Axis::Z ? std::pair{p.x, p.y} : std::pair{p.z, p.y}; }

// Originalflaeche als eigenes Stueck des Netzes uebernehmen.
void copyFace(Builder& b, const Part& part, const Face& f) {
    MeshFace mf;
    mf.color = f.color1;
    mf.zone = f.zone;
    mf.switchId = part.switchId;
    mf.group = f.group;
    if (f.normal >= 0) mf.facing = pointOf(part, static_cast<std::size_t>(f.normal));
    for (auto i : f.indices) mf.v.push_back(b.add(pointOf(part, i)));
    b.m.faces.push_back(std::move(mf));
}

void addDecal(Builder& b, const std::vector<Vec3>& poly, const Part& part, const Face& f, Vec3 outward,
              const std::function<Vec3(Vec3)>& onto) {
    MeshFace style;
    style.color = f.color1;
    style.zone = f.zone;
    style.switchId = part.switchId;
    style.group = f.group;
    style.bias = 1.0;
    for (const auto& t : subdivide(poly, kDecalEdge)) {
        std::vector<std::uint32_t> v;
        for (const auto& p : t) v.push_back(b.add(onto(p)));
        b.face(std::move(v), outward, style, false);
    }
}

} // namespace

std::optional<Mesh> remodel(const std::string& name, const Model& m, bool force) {
    // Verfeinert werden vorerst nur Albatros D. II und D. III (Wunsch des Nutzers, 21.12.2026: die
    // uebrigen zeigen wieder das Original und kommen einzeln nacheinander hinzu). Die Regeln fuer die
    // anderen deutschen Flugzeuge bleiben erhalten; --dump-model baut jedes Modell mit force um.
    static const char* const kDetailedModels[] = {"ALBA_D2", "ALBA_D3"};
    // ANNAHME (Vorbild, nicht aus den Daten): Fokker Dr. I, D. VII und D. VIII hatten freitragende
    // Flaechen ohne Spanndraehte.
    static const char* const kCantilever[] = {"FOKDR1", "FOKD7", "FOKD8"};
    // Kastenrumpf (Hinweis des Nutzers: Fokker Eindecker und Dr. I hatten keinen runden Rumpf): Hinter
    // der Motorhaube folgt der Querschnitt dem Schnitt des Originals statt einer Superellipse.
    static const char* const kBoxFuselage[] = {"FOKE3", "FOKDR1"};
    bool known = force, cantilever = false, box = false;
    for (const char* n : kDetailedModels) known = known || name == n;
    for (const char* n : kCantilever) cantilever = cantilever || name == n;
    for (const char* n : kBoxFuselage) box = box || name == n;
    if (!known || m.details.empty()) return std::nullopt;
    const Detail& d = m.details.back();
    if (d.parts.empty()) return std::nullopt;
    Builder b;
    auto note = [&](const std::string& t) { b.m.report += t + "\n"; };
    auto polyOf = [](const Part& p, const Face& f) {
        std::vector<Vec3> v;
        for (auto i : f.indices) v.push_back(pointOf(p, i));
        return v;
    };
    auto centreOf = [](const std::vector<Vec3>& poly) {
        Vec3 c;
        for (const auto& p : poly) c = c + p * (1.0 / poly.size());
        return c;
    };
    const std::size_t none = d.parts.size();

    // Rumpf: das Bauteil ohne Schalter mit den meisten Flaechen in Zone 4 (Rumpf). Dazu kommen Bauteile
    // ohne Schalter und ohne Linien, deren Vielecke ueberwiegend in Zone 5 (Motorhaube) liegen, beide
    // Seiten umfassen und an den Rumpf reichen (Bug von Halberstadt, Siemens, D. VIII). Ein Bauteil nur
    // aus Zone 5 vor dem Rumpf ist dagegen die Propellerhaube.
    std::size_t main = none;
    int mainCount = 0;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (p.switchId != -1) continue;
        int n = 0;
        for (const Face& f : p.faces) n += f.indices.size() >= 3 && f.group == 0 && f.zone == 4;
        if (n > mainCount) mainCount = n, main = pi;
    }
    if (main == none || mainCount < 3) return std::nullopt;
    double mainFront = -1e30;
    for (const Face& f : d.parts[main].faces)
        if (f.indices.size() >= 3)
            for (auto i : f.indices) mainFront = std::max(mainFront, double(d.parts[main].points.at(i).y));
    std::vector<bool> isBody(d.parts.size(), false);
    isBody[main] = true;
    auto zone5Only = [](const Part& p) {
        bool ok = !p.faces.empty();
        for (const Face& f : p.faces) ok = ok && f.zone == 5 && f.indices.size() >= 3;
        return ok;
    };
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (pi == main || p.switchId != -1 || p.faces.empty()) continue;
        int polys = 0, cowl = 0;
        bool lines = false;
        double xmin = 1e30, xmax = -1e30, ymin = 1e30;
        for (const Face& f : p.faces) {
            if (f.indices.size() < 3) {
                lines = true;
                continue;
            }
            ++polys;
            cowl += f.zone == 5;
            for (auto i : f.indices) {
                xmin = std::min(xmin, double(p.points.at(i).x));
                xmax = std::max(xmax, double(p.points.at(i).x));
                ymin = std::min(ymin, double(p.points.at(i).y));
            }
        }
        if (lines || polys == 0 || 2 * cowl < polys || xmin >= 0 || xmax <= 0 || ymin > mainFront + 1) continue;
        if (zone5Only(p) && ymin >= mainFront - 1) continue; // Propellerhaube
        isBody[pi] = true;
    }
    struct BodyFace {
        const Part* part;
        const Face* f;
        std::vector<Vec3> pts;
    };
    std::vector<BodyFace> bodyFaces;
    std::string bodyParts;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        if (!isBody[pi]) continue;
        bodyParts += " " + std::to_string(pi);
        for (const Face& f : d.parts[pi].faces) bodyFaces.push_back({&d.parts[pi], &f, polyOf(d.parts[pi], f)});
    }

    // Flaechen, deren Ecken alle auf einer groesseren Rumpfflaeche liegen (Cockpit), liegen auf; die
    // uebrigen bilden die Huelle. Den Laengsverlauf liefern Schnitte der Huelle bei festem y: halbe
    // Breite, Ober- und Unterkante des Schnitts.
    auto areaOf = [](const std::vector<Vec3>& poly) { return std::sqrt(dot(newell(poly), newell(poly))); };
    std::vector<const BodyFace*> hull, inset;
    for (const BodyFace& bf : bodyFaces) {
        if (bf.pts.size() < 3 || bf.f->group != 0) continue;
        bool lies = false;
        for (const BodyFace& o : bodyFaces) {
            if (&o == &bf || o.pts.size() < 3 || o.f->group != 0 || areaOf(o.pts) <= areaOf(bf.pts)) continue;
            bool all = true;
            for (const Vec3& p : bf.pts) {
                const double dist = onPolygon(o.pts, p, 1.0);
                all = all && dist >= 0 && dist <= 1.5;
            }
            lies = lies || all;
        }
        (lies ? inset : hull).push_back(&bf);
    }
    auto sectionAt = [&](double y, Station& s, std::vector<Point2>* pts = nullptr) {
        s = {y, 0, -1e30, 1e30, {}};
        auto take = [&](Vec3 p) {
            s.w = std::max(s.w, std::abs(p.x));
            s.top = std::max(s.top, p.z);
            s.bot = std::min(s.bot, p.z);
            if (pts) pts->push_back({p.x, p.z});
        };
        for (const BodyFace* f : hull)
            for (std::size_t i = 0; i < f->pts.size(); ++i) {
                const Vec3 a = f->pts[i], c = f->pts[(i + 1) % f->pts.size()];
                if (a.y == y) take(a);
                if ((a.y - y) * (c.y - y) < 0) take(a + (c - a) * ((y - a.y) / (c.y - a.y)));
            }
        return s.top >= s.bot;
    };
    std::vector<double> breaks;
    for (const BodyFace* f : hull)
        for (const Vec3& p : f->pts) breaks.push_back(p.y);
    std::sort(breaks.rbegin(), breaks.rend());
    breaks.erase(std::unique(breaks.begin(), breaks.end()), breaks.end());
    if (breaks.size() < 2) return std::nullopt;
    Profile raw;
    for (std::size_t i = 0; i < breaks.size(); ++i) {
        const int fill = i + 1 < breaks.size() ? std::max(1, static_cast<int>(std::ceil((breaks[i] - breaks[i + 1]) / 4))) : 1;
        for (int k = 0; k < fill; ++k) {
            Station s;
            if (sectionAt(i + 1 < breaks.size() ? breaks[i] - (breaks[i] - breaks[i + 1]) * k / fill : breaks[i], s)) raw.st.push_back(s);
        }
    }
    if (raw.st.size() < 3) return std::nullopt;
    const double yFront = raw.st.front().y, yTail = raw.st.back().y;
    {
        std::string t = "Rumpf (Bauteile" + bodyParts + "): Schnitte";
        for (double y : breaks) {
            Station st;
            if (sectionAt(y, st))
                t += " y" + std::to_string(int(st.y)) + "(b" + std::to_string(int(st.w)) + " z" + std::to_string(int(st.bot)) + ".." + std::to_string(int(st.top)) + ")";
        }
        note(t + ", Huelle " + std::to_string(hull.size()) + ", aufliegend " + std::to_string(inset.size()));
    }
    // Kastenrumpf: Die Motorhaube (Huellflaechen in Zone 5) bleibt rund, dahinter ist jeder Schnitt der
    // Umriss des Originals (konvexe Huelle der Schnittpunkte). Ecken je Ring frei gewaehlt (ANNAHME).
    constexpr int kBoxRing = 96;
    double cowlBack = 1e30; // hinteres Ende der Motorhaube
    for (const BodyFace* f : hull)
        if (f->f->zone == 5)
            for (const Vec3& p : f->pts) cowlBack = std::min(cowlBack, p.y);
    auto boxRing = [&](double y) {
        Station s;
        std::vector<Point2> pts;
        if (!sectionAt(y, s, &pts)) return std::vector<Point2>{};
        if (y > cowlBack) return roundRing(s, kBoxRing);
        auto r = polygonRing(std::move(pts), s.zc(), kBoxRing);
        return r.empty() ? roundRing(s, kBoxRing) : r;
    };
    if (box)
        note(cowlBack < 1e30 ? "Kastenrumpf hinter der Haube ab y" + std::to_string(int(cowlBack)) : "Kastenrumpf ohne Haube");
    Profile pr;
    const int count = std::max(2, static_cast<int>(std::ceil((yFront - yTail) / kStationStep)));
    for (int i = 0; i <= count; ++i) {
        const double y = yFront - (yFront - yTail) * i / count;
        Station acc{y, 0, 0, 0, {}};
        constexpr int taps = 13;
        std::vector<Point2> ring(box ? kBoxRing : 0);
        int rings = 0;
        for (int k = 0; k < taps; ++k) {
            const double yy = std::clamp(y + kSmoothing * (2.0 * k / (taps - 1) - 1), yTail, yFront);
            const Station s = raw.at(yy);
            acc.w += s.w / taps;
            acc.top += s.top / taps;
            acc.bot += s.bot / taps;
            if (!box) continue;
            const auto r = boxRing(yy);
            if (r.size() != ring.size()) continue;
            for (std::size_t j = 0; j < r.size(); ++j)
                ring[j] = {ring[j].first + r[j].first, ring[j].second + r[j].second};
            ++rings;
        }
        if (box) {
            for (auto& p : ring) p = {p.first / std::max(1, rings), p.second / std::max(1, rings)};
            acc.ring = rings > 0 ? std::move(ring) : roundRing(acc, kBoxRing);
        }
        if (i == count) { // hinten laeuft der Rumpf wie im Original in eine Kante aus
            acc.w = 0;
            for (auto& p : acc.ring) p.first = 0;
        }
        pr.st.push_back(acc);
    }
    double bodyBottom = 1e30;
    for (const Station& st : pr.st) bodyBottom = std::min(bodyBottom, st.bot);
    std::vector<std::vector<Vec3>> hullPolys;
    for (const BodyFace* f : hull) hullPolys.push_back(f->pts);
    auto bodyStyle = [&](Vec3 c) { // Farbe der Originalflaeche, die der Strahl von der Achse trifft
        const Station s = pr.at(c.y);
        const Vec3 a{0, c.y, s.zc()}, dir = normalized({c.x, 0, c.z - s.zc()});
        std::size_t best = 0;
        double bt = 1e30;
        for (std::size_t i = 0; i < hullPolys.size(); ++i) {
            const double t = rayPolygon(hullPolys[i], a, dir);
            if (t > 0 && t < bt) bt = t, best = i;
        }
        if (bt == 1e30) { // kein Treffer: naechster Flaechenmittelpunkt
            for (std::size_t i = 0; i < hullPolys.size(); ++i) {
                const Vec3 m0 = centreOf(hullPolys[i]);
                const double dd = dot(m0 - c, m0 - c);
                if (dd < bt) bt = dd, best = i;
            }
        }
        MeshFace st;
        st.color = hull[best]->f->color1;
        st.zone = hull[best]->f->zone;
        st.bias = 0.3;
        return st;
    };
    std::vector<std::vector<std::uint32_t>> g;
    for (const Station& s : pr.st) {
        std::vector<std::uint32_t> row;
        if (!s.ring.empty())
            for (const auto& [x, z] : s.ring) row.push_back(b.add({x, s.y, z}));
        else
            for (int k = 0; k < kRing; ++k) row.push_back(b.add(ringPoint(s, 2 * kPi * k / kRing)));
        g.push_back(std::move(row));
    }
    // Kastenrumpf: flache Seiten mit sichtbaren Kanten, nur Haube und Uebergang weich schattiert.
    if (box) b.flatAt = [&](Vec3 c) { return c.y < cowlBack - kSmoothing; };
    b.grid(g, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{c.x, 0, c.z - pr.at(c.y).zc()}; }, bodyStyle);
    b.flatAt = nullptr;

    // Propellerhaube: Bauteil nur aus Zone 5 vor dem Rumpf. Runde Spitze vom vorderen Rumpfring bis
    // zur Spitze des Originals.
    std::size_t spinner = none;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || !zone5Only(p)) continue;
        double ymin = 1e30;
        for (const Face& f : p.faces)
            for (auto i : f.indices) ymin = std::min(ymin, double(p.points.at(i).y));
        if (ymin >= yFront - 1) spinner = pi;
    }
    const Station front = pr.st.front();
    Vec3 hub{0, front.y, front.zc()}; // Propellernabe
    note(spinner < none ? "Haube: Bauteil " + std::to_string(spinner) : "Haube: keine");
    if (spinner < none) {
        const Part& p = d.parts[spinner];
        double ymax = -1e30;
        for (const Face& f : p.faces)
            for (auto i : f.indices) ymax = std::max(ymax, double(p.points.at(i).y));
        Vec3 tip;
        int n = 0;
        for (const Face& f : p.faces)
            for (auto i : f.indices)
                if (p.points.at(i).y == ymax) tip = tip + pointOf(p, i), ++n;
        tip = tip * (1.0 / std::max(1, n));
        double rt = 0;
        for (const Face& f : p.faces)
            for (auto i : f.indices)
                if (p.points.at(i).y == ymax) rt = std::max(rt, std::hypot(p.points.at(i).x - tip.x, p.points.at(i).z - tip.z));
        const double r0 = std::max({front.w, front.hz(), 1.0});
        const double q = std::min(1.0, rt / r0);
        MeshFace st;
        st.color = p.faces.front().color1;
        st.zone = p.faces.front().zone;
        st.bias = 0.3;
        std::vector<std::vector<std::uint32_t>> sg;
        constexpr int steps = 8;
        for (int j = 0; j <= steps; ++j) {
            const double s = double(j) / steps, k = std::sqrt(1 - s * s * (1 - q * q));
            const Station ring{front.y + (tip.y - front.y) * s, front.w * k, 0, 0};
            const double zc = front.zc() + (tip.z - front.zc()) * s, hz = front.hz() * k;
            std::vector<std::uint32_t> row;
            for (int c = 0; c < kRing; ++c)
                row.push_back(b.add(ringPoint({ring.y, ring.w, zc + hz, zc - hz}, 2 * kPi * c / kRing)));
            sg.push_back(std::move(row));
        }
        hub = {tip.x, front.y + 0.35 * (tip.y - front.y), front.zc() + 0.35 * (tip.z - front.zc())};
        const Vec3 axisTip{tip.x, tip.y + rt * 0.6, tip.z};
        b.grid(sg, true, [&](Vec3 c, std::size_t, std::size_t) { return Vec3{c.x - tip.x, 0.3, c.z - tip.z}; }, [&](Vec3) { return st; });
        const std::uint32_t apex = b.add(axisTip);
        for (int c = 0; c < kRing; ++c) {
            const auto& last = sg.back();
            b.face({last[static_cast<std::size_t>(c)], last[static_cast<std::size_t>((c + 1) % kRing)], apex}, {0, 1, 0}, st, true);
        }
    }

    // Cockpit und andere Flaechen auf dem Rumpf
    auto ontoBody = [&](Vec3 p) { return onFuselage(pr, p, kDecalLift); };
    auto outwardOf = [&](const std::vector<Vec3>& poly) {
        const Vec3 c = centreOf(poly);
        return Vec3{c.x, 0, c.z - pr.at(c.y).zc()};
    };
    for (const BodyFace* f : inset) addDecal(b, f->pts, *f->part, *f->f, outwardOf(f->pts), ontoBody);
    for (const BodyFace& bf : bodyFaces) {
        if (bf.pts.size() == 2) {
            MeshFace st;
            st.color = bf.f->color1;
            st.zone = bf.f->zone;
            st.switchId = bf.part->switchId;
            st.group = bf.f->group;
            buildStrut(b, bf.pts[0], bf.pts[1], st);
        } else if (bf.pts.size() < 3 || bf.f->group != 0) {
            copyFace(b, *bf.part, *bf.f);
        }
    }
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi)
        if (isBody[pi])
            for (const Disc& c : d.parts[pi].discs) b.m.discs.push_back({b.add(pointOf(d.parts[pi], c.point)), double(c.radius), c.color, -1, 0});

    auto onHull = [&](const std::vector<Vec3>& poly) {
        for (const auto& v : poly) {
            bool near = false;
            for (const auto& h : hullPolys) {
                const double dist = onPolygon(h, v, 1.5);
                near = near || (dist >= 0 && dist <= 2.5);
            }
            if (!near) return false;
        }
        return true;
    };
    // Raeder: ebene Vielecke ohne Zone mit mindestens 6 Ecken in einer Ebene x = const unter dem Rumpf.
    auto wheelOf = [&](const Part& p, const Face& f, Vec3& centre, double& radius) {
        if (f.indices.size() < 6 || f.zone >= 0) return false;
        const std::vector<Vec3> poly = polyOf(p, f);
        for (const auto& v : poly)
            if (v.x != poly[0].x) return false;
        centre = centreOf(poly);
        if (centre.z >= bodyBottom) return false;
        double zmin = 1e30;
        radius = 0;
        for (const auto& v : poly) radius += std::hypot(v.y - centre.y, v.z - centre.z) / poly.size(), zmin = std::min(zmin, v.z);
        centre.z = zmin + radius; // steht wie das Original auf dem Boden
        return true;
    };

    // Ebene Flaechen werden Tragflaechen, Leitwerke und Verkleidungen: Vielecke mit Lackierzone, dazu
    // Vielecke ohne Zone, die weder Rad noch Abzeichen sind (nicht am Rumpf, nicht auf einer anderen
    // Flaeche, nicht in einem groesseren Vieleck derselben Ebene), etwa das weisse Ruder des
    // Eindeckers oder die Brettstreben des Dreideckers.
    struct Key {
        std::size_t part;
        std::uint8_t group;
        Plane pl;
        bool operator<(const Key& o) const { return std::tie(part, group, pl) < std::tie(o.part, o.group, o.pl); }
    };
    std::map<Key, Surface> surfaces;
    auto addSurface = [&](std::size_t pi, const Face& f, const std::vector<Vec3>& poly, const Plane& pl) {
        Surface& sf = surfaces[{pi, f.group, pl}];
        sf.axis = pl.axis;
        sf.plane = pl.plane;
        sf.tiltS = pl.tiltS;
        sf.tiltY = pl.tiltY;
        std::vector<std::pair<double, double>> q;
        for (const auto& v : poly) q.push_back(to2(sf, v));
        sf.polys.push_back(std::move(q));
        sf.style.color = f.color1;
        sf.style.zone = f.zone;
        sf.style.switchId = d.parts[pi].switchId;
        sf.style.group = f.group;
        sf.style.bias = 0.3;
    };
    auto planeDist = [](const Surface& sf, Vec3 v) {
        const auto [s, y] = to2(sf, v);
        return std::abs((sf.axis == Axis::Z ? v.z : v.x) - sf.at(s, y));
    };
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        if (isBody[pi] || pi == spinner) continue;
        for (const Face& f : d.parts[pi].faces) {
            if (f.indices.size() < 3 || f.zone < 0) continue;
            const auto poly = polyOf(d.parts[pi], f);
            Plane pl;
            if (planeOf(poly, pl)) addSurface(pi, f, poly, pl);
        }
    }
    auto surfaceUnder = [&](const std::vector<Vec3>& poly) -> const Surface* {
        Plane pl;
        if (!planeOf(poly, pl)) return nullptr;
        const Vec3 c = centreOf(poly);
        for (const auto& [k, sf] : surfaces) {
            if (sf.axis != pl.axis || planeDist(sf, c) > 1) continue;
            const auto [s, y] = to2(sf, c);
            for (const auto& q : sf.polys)
                if (insidePolygon2(q, s, y, 0.5)) return &sf;
        }
        return nullptr;
    };
    std::vector<const Face*> roots;
    {
        std::vector<std::tuple<std::size_t, const Face*, std::vector<Vec3>, Plane>> found;
        for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
            const Part& p = d.parts[pi];
            if (isBody[pi] || pi == spinner || (p.switchId != -1 && p.switchId != 1)) continue;
            for (const Face& f : p.faces) {
                if (f.indices.size() < 3 || f.zone >= 0) continue;
                const auto poly = polyOf(p, f);
                Plane pl;
                Vec3 wc;
                double wr;
                if (!planeOf(poly, pl) || wheelOf(p, f, wc, wr) || onHull(poly) || surfaceUnder(poly)) continue;
                Surface probe;
                probe.axis = pl.axis;
                probe.plane = pl.plane;
                probe.tiltS = pl.tiltS;
                probe.tiltY = pl.tiltY;
                const Vec3 c = centreOf(poly);
                const auto [cs, cy] = to2(probe, c);
                const double area = std::sqrt(dot(newell(poly), newell(poly)));
                bool inner = false;
                for (const Face& o : p.faces) {
                    if (&o == &f || o.indices.size() < 3 || o.group != f.group) continue;
                    const auto op = polyOf(p, o);
                    if (std::sqrt(dot(newell(op), newell(op))) <= area) continue;
                    bool flat = true;
                    for (const auto& v : op) flat = flat && planeDist(probe, v) <= 1;
                    if (!flat) continue;
                    std::vector<std::pair<double, double>> q;
                    for (const auto& v : op) q.push_back(to2(probe, v));
                    inner = inner || insidePolygon2(q, cs, cy, 0.5);
                }
                if (!inner) found.emplace_back(pi, &f, poly, pl);
            }
        }
        for (const auto& [pi, f, poly, pl] : found) {
            addSurface(pi, *f, poly, pl);
            roots.push_back(f);
        }
    }
    for (auto& [k, sf] : surfaces) {
        sf.wing = sf.axis == Axis::Z && sf.smax() - sf.smin() > 0.35 * m.radius;
        note("Flaeche: Bauteil " + std::to_string(k.part) + " Alternative " + std::to_string(k.group) + (sf.axis == Axis::Z ? " z=" : " x=") +
             std::to_string(int(std::lround(sf.plane))) + (sf.tiltS != 0 || sf.tiltY != 0 ? " geneigt" : "") + " Spannweite " +
             std::to_string(int(sf.smin())) + ".." + std::to_string(int(sf.smax())) + (sf.wing ? " Tragflaeche" : " Leitwerk") + " Farbe " +
             std::to_string(sf.style.color) + " Zone " + std::to_string(sf.style.zone));
        // Schmale Flaechen (Brettstreben des Dreideckers, Kufen) bekommen das Tropfenprofil der Streben.
        double maxChord = 0;
        for (int j = 1; j < 16; ++j) {
            double ylo, yhi;
            if (sf.chord(sf.smin() + (sf.smax() - sf.smin()) * j / 16, ylo, yhi)) maxChord = std::max(maxChord, yhi - ylo);
        }
        sf.thickness = sf.wing ? kWingThickness : maxChord < kNarrowChord ? kStrutThickness : kTailThickness;
        sf.camber = sf.wing ? kWingCamber : 0;
        buildSurface(b, sf);
    }

    // Propeller: Bauteile mit Schalter 0 (im Original Bogenstriche als Bewegungsunschaerfe). Radius:
    // weitester Punkt ihrer Striche von der Drehachse.
    double propRadius = 0;
    for (const Part& p : d.parts)
        if (p.switchId == 0)
            for (const Face& f : p.faces)
                for (auto i : f.indices) propRadius = std::max(propRadius, std::hypot(p.points.at(i).x - hub.x, p.points.at(i).z - hub.z));
    if (propRadius > 0) buildPropeller(b, hub, propRadius);
    note("Propeller: Radius " + std::to_string(int(propRadius)) + ", Nabe y" + std::to_string(int(hub.y)) + " z" + std::to_string(int(hub.z)));

    // Spanndraehte im Original (Eindecker): Linien, die an einer Tragflaeche ausserhalb des Rumpfs
    // enden und flacher als 1 : 2 verlaufen. Alle Linien dieser Farbe im selben Bauteil gelten als
    // Draht, auch in der Schadensvariante.
    auto onWing = [&](Vec3 v) {
        for (const auto& [k, sf] : surfaces) {
            if (!sf.wing || k.group != 0 || planeDist(sf, v) > 2 || std::abs(v.x) <= 60) continue;
            const auto [s, y] = to2(sf, v);
            for (const auto& q : sf.polys)
                if (insidePolygon2(q, s, y, 1)) return true;
        }
        return false;
    };
    std::vector<std::pair<std::size_t, std::uint8_t>> dataWires; // (Bauteil, Farbe)
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || p.switchId == 0) continue;
        for (const Face& f : p.faces) {
            if (f.indices.size() != 2 || f.group != 0) continue;
            const Vec3 a = pointOf(p, f.indices[0]), c = pointOf(p, f.indices[1]);
            if (std::abs(a.x - c.x) >= 2 * std::abs(a.z - c.z) && (onWing(a) || onWing(c)) &&
                std::find(dataWires.begin(), dataWires.end(), std::pair{pi, f.color1}) == dataWires.end())
                dataWires.push_back({pi, f.color1});
        }
    }

    // Schmaler Viereckstreifen (Pylon des Eindeckers): Strebe ueber die Mitten der kurzen Kanten.
    auto stripStrut = [&](const Part& p, const Face& f, const std::vector<Vec3>& poly) {
        if (poly.size() != 4) return false;
        auto len = [&](std::size_t i) {
            const Vec3 e = poly[(i + 1) % 4] - poly[i % 4];
            return std::sqrt(dot(e, e));
        };
        for (std::size_t i = 0; i < 2; ++i) {
            const double shortEdge = std::max(len(i), len(i + 2)), longEdge = std::min(len(i + 1), len(i + 3));
            if (shortEdge > kStrutChord || longEdge < 3 * shortEdge) continue;
            MeshFace st;
            st.color = f.color1;
            st.zone = f.zone;
            st.switchId = p.switchId;
            st.group = f.group;
            buildStrut(b, (poly[i] + poly[i + 1]) * 0.5, (poly[i + 2] + poly[(i + 3) % 4]) * 0.5, st);
            return true;
        }
        return false;
    };
    int strutCount = 0, wireCount = 0;
    for (std::size_t pi = 0; pi < d.parts.size(); ++pi) {
        const Part& p = d.parts[pi];
        if (isBody[pi] || pi == spinner || (p.switchId == 0 && propRadius > 0)) continue;
        for (const Face& f : p.faces) {
            Vec3 wc;
            double wr;
            if (wheelOf(p, f, wc, wr)) {
                note("Rad: Bauteil " + std::to_string(pi) + " x" + std::to_string(int(wc.x)) + " Radius " + std::to_string(int(wr)));
                buildWheel(b, wc, wr, f.color1);
                continue;
            }
            const std::vector<Vec3> poly = polyOf(p, f);
            Plane pl;
            if (f.indices.size() >= 3 && f.zone >= 0 && planeOf(poly, pl)) continue; // schon Flaeche
            if (std::find(roots.begin(), roots.end(), &f) != roots.end()) continue;
            if (f.indices.size() >= 3 && f.zone < 0) {
                if (const Surface* sf = surfaceUnder(poly)) { // Kreuz oder Abzeichen auf einer Flaeche
                    int sides[2] = {+1, -1};
                    int n = 2;
                    if (f.normal >= 0) {
                        const double a = dot(pointOf(p, static_cast<std::size_t>(f.normal)), sf->normalDir());
                        sides[0] = a >= 0 ? +1 : -1;
                        n = 1;
                    }
                    note("Abzeichen auf Flaeche: Bauteil " + std::to_string(pi) + " Farbe " + std::to_string(f.color1));
                    for (int k = 0; k < n; ++k) {
                        const int side = sides[k];
                        addDecal(b, poly, p, f, sf->normalDir() * side, [&](Vec3 v) {
                            const auto [s, y] = to2(*sf, v);
                            return sf->onSurface(s, y, side, kDecalLift);
                        });
                    }
                    continue;
                }
                if (onHull(poly)) { // Abzeichen am Rumpf
                    note("Abzeichen am Rumpf: Bauteil " + std::to_string(pi) + " Farbe " + std::to_string(f.color1));
                    addDecal(b, poly, p, f, outwardOf(poly), ontoBody);
                    continue;
                }
            }
            if (f.indices.size() == 2) {
                MeshFace st;
                st.color = f.color1;
                st.zone = f.zone;
                st.switchId = p.switchId;
                st.group = f.group;
                if (std::find(dataWires.begin(), dataWires.end(), std::pair{pi, f.color1}) != dataWires.end()) {
                    st.wire = true; // Spanndraht aus dem Original, 1 Pixel
                    st.v = {b.add(poly[0]), b.add(poly[1])};
                    b.m.faces.push_back(std::move(st));
                    ++wireCount;
                } else {
                    buildStrut(b, poly[0], poly[1], st);
                    ++strutCount;
                }
                continue;
            }
            if (stripStrut(p, f, poly)) {
                ++strutCount;
                continue;
            }
            note("unveraendert: Bauteil " + std::to_string(pi) + " Flaeche @" + std::to_string(f.offset) + " Ecken " +
                 std::to_string(f.indices.size()) + " Farbe " + std::to_string(f.color1) + " Zone " + std::to_string(f.zone));
            copyFace(b, p, f);
        }
        for (const Disc& c : p.discs) b.m.discs.push_back({b.add(pointOf(p, c.point)), double(c.radius), c.color, -1, 0});
    }
    note("Streben " + std::to_string(strutCount) + ", Draehte aus dem Original " + std::to_string(wireCount));

    // Spanndraehte (nicht in den Daten, Wunsch des Nutzers; ANNAHME nach dem ueblichen Muster eines
    // verspannten Doppeldeckers): Befestigungspunkte sind die Enden der Streben aus dem Original.
    // Je Seite laufen Tragdraehte von der Unterflaeche am Rumpf zu den oberen Enden der
    // Flaechenstreben, Landedraehte von den oberen Enden der Baldachinstreben zu den Fuessen der
    // Flaechenstreben; zwischen den vorderen Fahrwerksstreben ein Kreuz.
    double upper = -1e30, lower = 1e30;
    for (const auto& [k, sf] : surfaces)
        if (sf.wing && k.group == 0) upper = std::max(upper, sf.plane), lower = std::min(lower, sf.plane);
    if (cantilever || !dataWires.empty()) {
        note(cantilever ? "Draehte: keine (freitragend)" : "Draehte: aus dem Original");
    } else if (upper > lower) {
        struct End {
            Vec3 p;
            std::int16_t sw;
        };
        std::vector<End> strutTop, strutFoot, cabaneTop, gearTop, gearFoot;
        auto addEnd = [](std::vector<End>& list, End e) { // gemeinsame Enden (V-Streben) nur einmal
            for (const End& o : list)
                if (dot(o.p - e.p, o.p - e.p) < 0.25) return;
            list.push_back(e);
        };
        for (const Part& p : d.parts) {
            if (p.switchId == 0) continue;
            for (const Face& f : p.faces) {
                if (f.indices.size() != 2 || f.group != 0) continue;
                Vec3 a = pointOf(p, f.indices[0]), c = pointOf(p, f.indices[1]);
                if (a.z < c.z) std::swap(a, c); // a oben
                if (std::abs(a.z - upper) < 4 && std::abs(c.z - lower) < 4 && std::abs(a.x) > 60) {
                    addEnd(strutTop, {a, p.switchId});
                    addEnd(strutFoot, {c, p.switchId});
                } else if (std::abs(a.z - upper) < 4 && c.z < upper - 20 && std::abs(c.x) < 60) {
                    addEnd(cabaneTop, {a, p.switchId});
                } else if (c.z < bodyBottom - 20) {
                    gearTop.push_back({a, p.switchId});
                    gearFoot.push_back({c, p.switchId});
                }
            }
        }
        note("Draehte: Ebenen z" + std::to_string(int(lower)) + "/" + std::to_string(int(upper)) + ", Flaechenstreben " + std::to_string(strutTop.size()) +
             "/" + std::to_string(strutFoot.size()) + ", Baldachin " + std::to_string(cabaneTop.size()) + ", Fahrwerk " + std::to_string(gearTop.size()));
        auto wire = [&](Vec3 from, Vec3 to, std::int16_t sw) {
            MeshFace f;
            f.color = kWireColor;
            f.switchId = sw;
            f.wire = true;
            f.v = {b.add(from), b.add(to)};
            b.m.faces.push_back(std::move(f));
        };
        for (const End& t : strutTop) {
            const double side = t.p.x < 0 ? -1 : 1;
            wire(fuselageSide(pr, t.p.y, lower, side), t.p, t.sw);
        }
        for (const End& c : cabaneTop)
            for (const End& f : strutFoot)
                if ((c.p.x < 0) == (f.p.x < 0)) wire(c.p, f.p, f.sw);
        // vorderste Fahrwerksstrebe je Seite
        auto frontGear = [&](bool left) {
            int best = -1;
            for (std::size_t i = 0; i < gearTop.size(); ++i)
                if ((gearTop[i].p.x < 0) == left && (best < 0 || gearTop[i].p.y > gearTop[static_cast<std::size_t>(best)].p.y)) best = static_cast<int>(i);
            return best;
        };
        const int gl = frontGear(true), gr = frontGear(false);
        if (gl >= 0 && gr >= 0) {
            wire(gearTop[static_cast<std::size_t>(gl)].p, gearFoot[static_cast<std::size_t>(gr)].p, -1);
            wire(gearTop[static_cast<std::size_t>(gr)].p, gearFoot[static_cast<std::size_t>(gl)].p, -1);
        }
    }
    return b.finish();
}

} // namespace rb
