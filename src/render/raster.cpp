#include "render/raster.h"

#include "render/mesh.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace rb {

constexpr double kNear = 1.0;

Raster::Raster(Framebuffer& fb, double focal, double pixelAspect, double cx, double cy)
    : fb_(fb), depth_(fb.px.size(), std::numeric_limits<float>::infinity()),
      owner_(fb.px.size(), 0), fx_(focal), fy_(focal / pixelAspect), cx_(cx < 0 ? fb.width * 0.5 : cx),
      cy_(cy < 0 ? fb.height * 0.5 : cy) {}

Vec3 normalized(Vec3 a) {
    const double l = std::sqrt(dot(a, a));
    return l > 1e-12 ? a * (1 / l) : a;
}

Raster::P2 Raster::project(Vec3 v, double b) const {
    return {cx_ + fx_ * v.x / v.y, cy_ - fy_ * v.z / v.y, 1.0 / v.y, b};
}

Rgb scaled(Rgb c, double f) {
    auto ch = [f](std::uint8_t v) { return static_cast<std::uint8_t>(std::clamp(std::lround(v * f), 0L, 255L)); };
    return {ch(c.r), ch(c.g), ch(c.b)};
}

Rgb mixed(Rgb a, Rgb b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto ch = [t](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(std::lround(x + (y - x) * t)); };
    return {ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b)};
}

void Raster::setTrueColor(const TrueColor* tc, Vec3 light, double haze) {
    tc_ = tc && tc->pal && tc->out && tc->out->px.size() == fb_.px.size() ? tc : nullptr;
    light_ = light;
    haze_ = haze;
    if (tc_) shaded_.assign(fb_.px.size(), 0);
}

void Raster::plot(int x, int y, double w, std::uint8_t c, double bias, double b) {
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
    if (!tc_) return;
    Rgb& out = tc_->out->px[i];
    if (shadowMode) {
        if (!shaded_[i]) out = scaled(out, tc_->shadow);
        shaded_[i] = 1;
        return;
    }
    const Rgb col = scaled(faceBase_, b);
    out = haze_ > 0 ? mixed(col, tc_->haze, tc_->hazeMax * (1 - std::exp(-z / haze_))) : col;
}

void Raster::polygon(const std::vector<Vec3>& in, std::uint8_t color, double bias, const std::vector<Vec3>* normals) {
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
    const Vec3 facing{n.x / len, n.y / len, n.z / len};
    owners_.push_back(facing);
    // Helligkeit je Ecke: eben aus der Flaechennormale, weich aus den Eckennormalen.
    std::vector<double> vb(in.size(), 1.0);
    if (tc_) {
        faceBase_ = (*tc_->pal)[color];
        const double flat = tc_->ambient + tc_->diffuse * std::max(0.0, dot(facing, light_));
        for (std::size_t i = 0; i < in.size(); ++i) {
            vb[i] = flat;
            if (normals && i < normals->size()) {
                Vec3 m = (*normals)[i];
                if (dot(m, facing) < 0) m = -m;
                vb[i] = tc_->ambient + tc_->diffuse * std::max(0.0, dot(m, light_));
            }
        }
    }

    // An der Nahebene abschneiden.
    std::vector<P2> p;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const std::size_t j = (i + 1) % in.size();
        const Vec3 a = in[i], b = in[j];
        if (a.y >= kNear) p.push_back(project(a, vb[i]));
        if ((a.y >= kNear) != (b.y >= kNear)) {
            const double t = (kNear - a.y) / (b.y - a.y);
            p.push_back(project({a.x + t * (b.x - a.x), kNear, a.z + t * (b.z - a.z)}, vb[i] + t * (vb[j] - vb[i])));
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
    struct Hit {
        double x, w, b; // x, 1/Tiefe, Helligkeit
        bool operator<(const Hit& o) const { return x < o.x; }
    };
    std::vector<Hit> hits;
    for (int y = std::max(y0, 0); y < y1; ++y) {
        const double yc = y + 0.5;
        hits.clear();
        for (std::size_t i = 0; i < p.size(); ++i) {
            const P2 &a = p[i], &b = p[(i + 1) % p.size()];
            if ((a.y <= yc) == (b.y <= yc)) continue;
            const double t = (yc - a.y) / (b.y - a.y);
            hits.push_back({a.x + t * (b.x - a.x), a.w + t * (b.w - a.w), a.b + t * (b.b - a.b)});
        }
        std::sort(hits.begin(), hits.end());
        for (std::size_t i = 0; i + 1 < hits.size(); i += 2) {
            const auto [xa, wa, ba] = hits[i];
            const auto [xb, wb, bb] = hits[i + 1];
            const int x0 = static_cast<int>(std::ceil(std::max(xa, 0.0) - 0.5));
            const int x1 = static_cast<int>(std::ceil(std::min(xb, double(fb_.width)) - 0.5));
            for (int x = x0; x < x1; ++x) {
                const double t = (x + 0.5 - xa) / (xb - xa);
                plot(x, y, wa + (wb - wa) * t, color, bias, ba + (bb - ba) * t);
            }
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
    if (tc_) faceBase_ = (*tc_->pal)[color];
    const double lb = tc_ ? tc_->lineLight : 1;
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
            for (int dx = 0; dx < thickness; ++dx) plot(x + dx, y + dy, w, color, bias, lb);
    }
}

void Raster::disc(Vec3 c, double radius, std::uint8_t color, double bias) {
    if (c.y < kNear) return;
    owners_.push_back({});
    if (tc_) faceBase_ = (*tc_->pal)[color];
    const double lb = tc_ ? tc_->lineLight : 1;
    const P2 p = project(c);
    const double rx = std::max(0.5, fx_ * radius / c.y), ry = std::max(0.5, fy_ * radius / c.y);
    const int x0 = std::max(0, static_cast<int>(p.x - rx)), x1 = std::min(fb_.width - 1, static_cast<int>(p.x + rx));
    const int y0 = std::max(0, static_cast<int>(p.y - ry)), y1 = std::min(fb_.height - 1, static_cast<int>(p.y + ry));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const double dx = (x + 0.5 - p.x) / rx, dy = (y + 0.5 - p.y) / ry;
            if (dx * dx + dy * dy <= 1.0) plot(x, y, p.w, color, bias, lb);
        }
}

namespace {

struct Style {
    std::array<int, 3> state{0, 0, 0};
    std::array<std::uint8_t, 6> zoneColors = kZonePlaceholder;
    bool wireframe = false;
    int thick = 1;
    double scale = 1; // Modelleinheit in Welteinheiten (fuer Kreise)
};

// Zeichnet die gewaehlten Alternativen aller Bauteile. place bildet Modellpunkte in
// Kamerakoordinaten ab, turn nur die Drehung (fuer Normalen).
template <class Place, class Turn>
void drawDetail(Raster& r, const Model& m, const Detail& d, const Style& st, Place place, Turn turn) {
    // ANNAHME: Tiefenversatz fuer deckungsgleiche Flaechen, spaetere in der Datei liegen oben.
    const double bias = 1.5; // Modelleinheiten; die Punkte sind auf ganze Einheiten gerundet
    r.decalBias = m.radius * st.scale * 0.04;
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
        for (const Disc& c : part.discs) r.disc(pts[c.point], c.radius * st.scale, c.color, bias);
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

// Landschaft mit eigener Kamera in Welteinheiten. Sie wird vor dem Flugzeug gezeichnet und von ihm
// immer verdeckt (eigener Tiefenpuffer).
// Die Kamera blickt waagerecht (belegt: der Fahnenmast bleibt im Bild senkrecht, bei freier Neigung
// ergibt die Anpassung an ps_075 0,004 rad). Beim Heben (tilt) steigt das Auge so, dass der Drehpunkt
// an seiner Stelle im Bild bleibt, wie beim Flugzeug. ANNAHME: Seitenverhaeltnis 1,2 wie beim
// Flugzeug; Brennweite eigens angepasst (L.focal).
// Richtung zur Sonne in der waagerechten Kamera des Flugzeugs (x rechts, y vorn, z oben), Laenge 1.
static Vec3 sunLight(const GroundView& v) {
    const double len = std::sqrt(dot(v.sun, v.sun));
    return len > 0 ? Vec3{-v.sun.x / len, -v.sun.y / len, -v.sun.z / len} : Vec3{0, 0, 1};
}

static void drawLandscape(Framebuffer& fb, const Landscape& L, const GroundView& v, double k) {
    const double focal = L.focal > 0 ? L.focal : v.focal;
    const double fy = focal / v.pixelAspect;
    const double yaw = L.yaw - L.turn; // ROTATE: die Kamera kreist um den Drehpunkt
    const double fx0 = std::cos(L.yaw), fy0 = std::sin(L.yaw);
    const double cx = L.eyeX + L.pivot * fx0, cyW = L.eyeY + L.pivot * fy0; // Drehpunkt
    const double fwx = std::cos(yaw), fwy = std::sin(yaw);
    const double ex = cx - L.pivot * fwx, ey = cyW - L.pivot * fwy, ez = L.eyeZ + L.pivot * std::tan(L.tilt);
    const double cp = std::cos(L.tilt), sp = std::sin(L.tilt);
    // Gleiche Horizontzeile wie Himmel und Boden des Aufrufers.
    const double centerY = horizonRow(v) + fy * std::tan(L.tilt);
    auto dir = [&](double x, double y, double z) { // Welt -> Kamera (x rechts, y vorn, z oben)
        const double r = x * fwy - y * fwx, d = x * fwx + y * fwy;
        return Vec3{r, d * cp - z * sp, d * sp + z * cp};
    };
    // ANNAHME: Bodenflaechen (Kennbyte 00 in der Detailtabelle) liegen unter allem anderen und
    // werden zuerst gezeichnet, ohne Tiefenvergleich mit dem Rest.
    Raster flat(fb, focal * k, v.pixelAspect, v.centerX * k, centerY * k);
    Raster r(fb, focal * k, v.pixelAspect, v.centerX * k, centerY * k);
    if (v.color) { // Sonne wie beim Flugzeug, relativ zur waagerechten Kamera
        const Vec3 l = sunLight(v);
        const Vec3 cam{l.x, l.y * cp - l.z * sp, l.y * sp + l.z * cp};
        flat.setTrueColor(v.color, cam, v.color->hazeDistance);
        r.setTrueColor(v.color, cam, v.color->hazeDistance);
    }
    for (int pass = 0; pass < 2; ++pass)
        for (const WorldObject& o : *L.world) {
            if (o.type >= L.objects->size()) throw FormatError("WLD: Objektnummer ohne Eintrag in der TBL");
            const Model& om = (*L.objects)[o.type];
            if (om.details.empty()) continue;
            const Detail& od = om.details.back(); // ANNAHME: immer die feinste Stufe
            if ((od.flags == 0) != (pass == 0)) continue;
            const double s = std::ldexp(1.0, om.shift);
            // ANNAHME: Ein Objekt entfaellt ganz, wenn sein Ursprung hinter dem Auge liegt oder wenn der
            // Kreis mit dem Kopfradius um den Ursprung, in der Tiefe Ursprung + Radius abgebildet, ganz
            // neben dem Bild liegt. Belegt durch ps_075/ps_006: Dort fehlt der Hangar bei 1224/-2048,
            // von dem sonst links ein Stueck im Bild laege; die Baeume bei -20772/3168 (Ursprung knapp
            // rechts ausserhalb) sind zu sehen. Widerspruch: ps_010 zeigt links ein schmales Stueck
            // des Hangars bei 1224/0, das hier entfaellt (siehe OFFEN.md).
            if (pass == 1) {
                const Vec3 c = dir(o.x - ex, o.y - ey, o.z - ez);
                if (c.y <= 0) continue;
                const double rad = om.radius * s, x = focal * c.x / c.y, half = focal * rad / (c.y + rad);
                if (x + half < -v.centerX || x - half > 320 - v.centerX) continue;
            }
            const double a = o.angle * (2 * 3.14159265358979323846 / 4294967296.0);
            const double ca = std::cos(a), sa = std::sin(a);
            auto place = [&](const Point3& p) {
                const double x = p.x * s, y = p.y * s;
                return dir(o.x + x * ca - y * sa - ex, o.y + x * sa + y * ca - ey, o.z + p.z * s - ez);
            };
            auto turnO = [&](const Point3& p) { return dir(p.x * ca - p.y * sa, p.x * sa + p.y * ca, p.z); };
            Style os;
            os.state = {L.side, 0, 0};
            os.thick = std::max(1, fb.width / 640);
            os.scale = s;
            drawDetail(pass == 0 ? flat : r, om, od, os, place, turnO);
        }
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
    auto worldV = [&](Vec3 p) {
        const double y = p.y * ct - p.z * stl, z = p.y * stl + p.z * ct;
        return Vec3{p.x * ch - y * sh, p.x * sh + y * ch, z};
    };
    auto world = [&](const Point3& p) { return worldV({double(p.x), double(p.y), double(p.z)}); };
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

    if (v.landscape && v.landscape->objects && v.landscape->world) drawLandscape(fb, *v.landscape, v, k);
    if (v.color) {
        const Vec3 l = sunLight(v);
        r.setTrueColor(v.color, {l.x, l.y * cp - l.z * sp, l.y * sp + l.z * cp}, 0);
    }

    const Mesh* mesh = v.mesh;
    auto meshChosen = [&](std::int16_t sw, std::uint8_t group) {
        const bool switched = sw >= 0 && sw < static_cast<int>(v.state.size());
        return group == (switched ? v.state[static_cast<std::size_t>(sw)] : 0);
    };
    auto onGround = [&](Vec3 w) {
        const double t = (w.z - ground) / -v.sun.z;
        return view({w.x + t * v.sun.x, w.y + t * v.sun.y, ground});
    };

    // Schatten: alle Flaechen der gewaehlten Alternativen, entlang des Lichts auf den Boden gelegt.
    // ANNAHME: einfarbig, ohne Ruecksicht auf die Blickrichtung.
    if (v.sun.z < 0) {
        r.beginPart();
        r.shadowMode = true;
        std::vector<Vec3> poly;
        if (mesh) {
            for (const MeshFace& f : mesh->faces) {
                if (!meshChosen(f.switchId, f.group) || f.bias == 1.0) continue; // Abzeichen werfen keinen eigenen Schatten
                poly.clear();
                for (auto i : f.v) poly.push_back(onGround(worldV(mesh->pos[i])));
                if (poly.size() == 2) r.line(poly[0], poly[1], v.shadowColor, 0, 1);
                else r.polygon(poly, v.shadowColor, 0);
            }
        } else {
            for (const Part& part : d.parts) {
                for (const Face& f : part.faces) {
                    if (!chosen(part, f)) continue;
                    poly.clear();
                    for (auto i : f.indices) poly.push_back(onGround(world(part.points[i])));
                    if (poly.size() == 2) r.line(poly[0], poly[1], v.shadowColor, 0, 1);
                    else r.polygon(poly, v.shadowColor, 0);
                }
            }
        }
        r.shadowMode = false;
    }

    Style st;
    st.state = v.state;
    st.zoneColors = v.zoneColors;
    st.thick = std::max(1, fb.width / 640);
    if (!mesh) {
        drawDetail(r, m, d, st, [&](const Point3& p) { return view(world(p)); }, turn);
        return;
    }
    // Verfeinertes Netz: Flaechen in der Reihenfolge des Netzes, Abzeichen liegen knapp ueber ihrer
    // Flaeche und haben einen eigenen Tiefenversatz (MeshFace::bias).
    auto turnV = [&](Vec3 p) {
        const Vec3 w = worldV(p);
        return Vec3{w.x, w.y * cp - w.z * sp, w.y * sp + w.z * cp};
    };
    std::vector<Vec3> cam(mesh->pos.size()), camN(mesh->nrm.size());
    for (std::size_t i = 0; i < cam.size(); ++i) cam[i] = view(worldV(mesh->pos[i]));
    for (std::size_t i = 0; i < camN.size(); ++i) camN[i] = turnV(mesh->nrm[i]);
    r.decalBias = 0;
    r.beginPart();
    std::vector<Vec3> poly, nrm;
    for (const MeshFace& f : mesh->faces) {
        if (!meshChosen(f.switchId, f.group) || f.v.size() < 2) continue;
        const std::uint8_t color = f.zone >= 0 ? st.zoneColors[static_cast<std::size_t>(f.zone)] : f.color;
        if (f.v.size() == 2) {
            r.line(cam[f.v[0]], cam[f.v[1]], color, f.bias, f.wire || f.thin ? 1 : st.thick);
            continue;
        }
        poly.clear();
        nrm.clear();
        for (auto i : f.v) {
            poly.push_back(cam[i]);
            nrm.push_back(camN[i]);
        }
        const bool twoSided = dot(f.facing, f.facing) == 0;
        if (!twoSided && dot(turnV(f.facing), poly[0]) >= 0) continue; // zeigt vom Betrachter weg
        r.polygon(poly, color, f.bias, f.smooth ? &nrm : nullptr);
        if (twoSided && r.isSliver(poly))
            for (std::size_t i = 0; i < poly.size(); ++i) r.line(poly[i], poly[(i + 1) % poly.size()], color, f.bias, 1);
    }
    for (const MeshDisc& c : mesh->discs)
        if (meshChosen(c.switchId, c.group)) r.disc(cam[c.center], c.radius, c.color, 1.5);
}

void paintSkyAndGround(const TrueColor& tc, const GroundView& v, int rows) {
    if (!tc.pal || !tc.out || tc.out->width <= 0) return;
    const Palette& pal = *tc.pal;
    RgbImage& out = *tc.out;
    const double k = out.width / 320.0;
    const double h = horizonRow(v);
    // Bodengeometrie der Landschaftskamera (siehe drawLandscape); ohne Landschaft deren Vorgaben.
    const Landscape* L = v.landscape;
    const double focal = L && L->focal > 0 ? L->focal : 132.3;
    const double tilt = L ? L->tilt : 0;
    const double fy = focal / v.pixelAspect;
    const double eyeZ = L ? L->eyeZ + L->pivot * std::tan(tilt) : 136.2;
    const double centerY = h + fy * std::tan(tilt);
    rows = std::min(rows, out.height);
    for (int y = 0; y < rows; ++y) {
        const double yc = (y + 0.5) / k; // Zeile im Raster 320x200
        Rgb c;
        if (yc < h) {
            // Mitte jedes Bandes des Originals (4 Zeilen) traegt genau dessen Farbe.
            const double t = std::clamp((h - yc - 2) / 4, 0.0, 15.0);
            const int i = static_cast<int>(std::floor(t));
            c = mixed(pal[static_cast<std::size_t>(63 - i)], pal[static_cast<std::size_t>(std::max(48, 62 - i))], t - i);
        } else {
            const double a = std::atan((yc - centerY) / fy) + tilt; // Blick unter die Waagerechte
            const double d = a > 1e-6 ? eyeZ / std::tan(a) : 1e12;
            const double far = std::clamp((d - tc.farGroundFrom) / (tc.farGroundTo - tc.farGroundFrom), 0.0, 1.0);
            c = mixed(pal[125], pal[119], far * far * (3 - 2 * far));
            c = mixed(c, tc.haze, tc.hazeMax * (1 - std::exp(-d / tc.hazeDistance)));
        }
        std::fill_n(out.px.begin() + static_cast<std::ptrdiff_t>(y) * out.width, out.width, c);
    }
}

} // namespace rb
