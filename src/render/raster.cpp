#include "render/raster.h"

#include "render/mesh.h"
#include "render/textured.h"

#include <algorithm>
#include <cmath>
#include <future>
#include <limits>
#include <thread>

namespace rb {

constexpr double kNear = 1.0;
constexpr int kHorizonBand = 3; // rows of color 119 at the horizon (see paintBands)

Raster::Raster(Framebuffer& fb, double focal, double pixelAspect, double cx, double cy, int rowFrom, int rowTo)
    : fb_(fb), fx_(focal), fy_(focal / pixelAspect), cx_(cx < 0 ? fb.width * 0.5 : cx),
      cy_(cy < 0 ? fb.height * 0.5 : cy), row0_(std::clamp(rowFrom, 0, fb.height)),
      row1_(std::clamp(rowTo, row0_, fb.height)), first_(fb.index(0, row0_)) {
    const std::size_t n = fb.index(0, row1_) - first_;
    depth_.assign(n, std::numeric_limits<float>::infinity());
    owner_.assign(n, 0);
}

bool Raster::misses(Vec3 a, Vec3 b, Vec3 c) const {
    if (a.y < kNear && b.y < kNear && c.y < kNear) return true;
    if (a.y < kNear || b.y < kNear || c.y < kNear) return false;
    const auto [lo, hi] = std::minmax({cy_ - fy_ * a.z / a.y, cy_ - fy_ * b.z / b.y, cy_ - fy_ * c.z / c.y});
    return hi < row0_ - 1 || lo > row1_ + 1;
}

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
    if (tc_) shaded_.assign(depth_.size(), 0);
}

void Raster::plot(int x, int y, double w, std::uint8_t c, double bias, double b) {
    if (x < 0 || y < row0_ || x >= fb_.width || y >= row1_) return;
    const auto i = fb_.index(x, y);
    const auto z = static_cast<float>(1.0 / w);
    if (z > depth_[i - first_] + static_cast<float>(bias)) {
        const auto o = owner_[i - first_];
        const bool decal = o >= partStart_ && dot(owners_[o], owners_.back()) > 0.95 &&
                           z <= depth_[i - first_] + static_cast<float>(decalBias);
        if (!decal) return;
    }
    depth_[i - first_] = std::min(depth_[i - first_], z);
    owner_[i - first_] = static_cast<std::uint32_t>(owners_.size() - 1);
    fb_.px[i] = c;
    if (!tc_) return;
    Rgb& out = tc_->out->px[i];
    if (shadowMode) {
        if (!shaded_[i - first_]) out = scaled(out, tc_->shadow);
        shaded_[i - first_] = 1;
        return;
    }
    const Rgb col = scaled(faceBase_, b);
    out = haze_ > 0 ? mixed(col, tc_->haze, tc_->hazeMax * (1 - std::exp(-z / haze_))) : col;
}

void Raster::polygon(const std::vector<Vec3>& in, std::uint8_t color, double bias, const std::vector<Vec3>* normals) {
    // Normal after Newell: copes with points on a straight line.
    Vec3 n;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const Vec3 a = in[i], b = in[(i + 1) % in.size()];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    double len = std::sqrt(dot(n, n));
    if (len < 1e-9) len = 1;
    if (dot(n, in[0]) > 0) len = -len; // turn toward the viewer
    const Vec3 facing{n.x / len, n.y / len, n.z / len};
    owners_.push_back(facing);
    // Brightness per corner: flat from the normal of the face, smooth from the corner normals.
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

    // Clip at the near plane.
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
    // Row by row with the even-odd rule: also works for concave polygons.
    struct Hit {
        double x, w, b; // x, 1/depth, brightness
        bool operator<(const Hit& o) const { return x < o.x; }
    };
    std::vector<Hit> hits;
    for (int y = std::max(y0, row0_); y < std::min(y1, row1_); ++y) {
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

void Raster::triangle(const std::array<Corner, 3>& in, const Texture* tex, Rgb color, const ColorMatch& index, double alpha) {
    if (alpha <= 0) return;
    if (misses(in[0].p, in[1].p, in[2].p)) return;
    // Clip at the near plane: at most four corners.
    std::array<Corner, 4> c;
    std::size_t n = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        const Corner &a = in[i], &b = in[(i + 1) % 3];
        if (a.p.y >= kNear) c[n++] = a;
        if ((a.p.y >= kNear) != (b.p.y >= kNear)) {
            const double t = (kNear - a.p.y) / (b.p.y - a.p.y);
            Corner q{a.p + (b.p - a.p) * t, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t, a.b + (b.b - a.b) * t};
            q.p.y = kNear;
            c[n++] = q;
        }
    }
    for (std::size_t k = 2; k < n; ++k) {
        const std::array<const Corner*, 3> e{&c[0], &c[k - 1], &c[k]};
        std::array<P2, 3> p;
        for (std::size_t i = 0; i < 3; ++i) p[i] = project(e[i]->p, e[i]->b);
        const double area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
        if (std::abs(area) < 1e-9) continue;
        const int y0 = std::max(row0_, static_cast<int>(std::ceil(std::min({p[0].y, p[1].y, p[2].y}) - 0.5)));
        const int y1 = std::min(row1_, static_cast<int>(std::ceil(std::max({p[0].y, p[1].y, p[2].y}) - 0.5)));
        int level = 0;
        if (tex) {
            const double uv = (e[1]->u - e[0]->u) * (e[2]->v - e[0]->v) - (e[2]->u - e[0]->u) * (e[1]->v - e[0]->v);
            level = tex->levelFor(std::abs(uv), std::abs(area));
        }
        for (int y = y0; y < y1; ++y) {
            // Horizontal span from the edges, pixel centers as in polygon.
            double xa = std::numeric_limits<double>::infinity(), xb = -xa;
            const double yc = y + 0.5;
            for (std::size_t i = 0; i < 3; ++i) {
                const P2 &a = p[i], &b = p[(i + 1) % 3];
                if ((a.y <= yc) == (b.y <= yc)) continue;
                const double x = a.x + (yc - a.y) / (b.y - a.y) * (b.x - a.x);
                xa = std::min(xa, x);
                xb = std::max(xb, x);
            }
            if (xa > xb) continue;
            const int x0 = std::max(0, static_cast<int>(std::ceil(std::max(xa, -1.0) - 0.5)));
            const int x1 = std::min(fb_.width, static_cast<int>(std::ceil(std::min(xb, fb_.width + 1.0) - 0.5)));
            for (int x = x0; x < x1; ++x) {
                const double xc = x + 0.5;
                const double g1 = ((xc - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (yc - p[0].y)) / area;
                const double g2 = ((p[1].x - p[0].x) * (yc - p[0].y) - (xc - p[0].x) * (p[1].y - p[0].y)) / area;
                const double g0 = 1 - g1 - g2;
                const double w = g0 * p[0].w + g1 * p[1].w + g2 * p[2].w;
                const auto z = static_cast<float>(1.0 / w);
                const auto i = fb_.index(x, y);
                if (!(z <= depth_[i - first_])) continue;
                if (alpha >= 1) {
                    depth_[i - first_] = z;
                    owner_[i - first_] = 0;
                }
                Rgb q = color;
                if (tex) { // correct in perspective: divide the shares by the depth
                    const double a0 = g0 * p[0].w / w, a1 = g1 * p[1].w / w, a2 = g2 * p[2].w / w;
                    q = tex->sample(a0 * e[0]->u + a1 * e[1]->u + a2 * e[2]->u, a0 * e[0]->v + a1 * e[1]->v + a2 * e[2]->v, level);
                }
                q = scaled(q, g0 * p[0].b + g1 * p[1].b + g2 * p[2].b);
                if (alpha >= 1 || ColorMatch::covers(alpha, x, y)) fb_.px[i] = index.dithered(q, x, y);
                if (!tc_) continue;
                Rgb& out = tc_->out->px[i];
                if (haze_ > 0) q = mixed(q, tc_->haze, tc_->hazeMax * (1 - std::exp(-z / haze_)));
                out = alpha >= 1 ? q : mixed(out, q, alpha);
            }
        }
    }
}

void Raster::line(Vec3 a, Vec3 b, Rgb color, const ColorMatch& index, int thickness, double bias) {
    faceBase_ = color;
    lineBody(a, b, index(color), bias, thickness);
}

void Raster::line(Vec3 a, Vec3 b, std::uint8_t color, double bias, int thickness) {
    if (tc_) faceBase_ = (*tc_->pal)[color];
    lineBody(a, b, color, bias, thickness);
}

void Raster::lineBody(Vec3 a, Vec3 b, std::uint8_t color, double bias, int thickness) {
    if (a.y < kNear && b.y < kNear) return;
    owners_.push_back({}); // without a normal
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
    double scale = 1; // model unit in world units (for circles)
};

// Draws the chosen alternatives of all parts. place maps model points to camera coordinates, turn only the rotation
// (for normals).
template <class Place, class Turn>
void drawDetail(Raster& r, const Model& m, const Detail& d, const Style& st, Place place, Turn turn) {
    // ASSUMPTION: depth offset for coincident faces, later ones in the file lie on top.
    const double bias = 1.5; // model units; the points are rounded to whole units
    r.decalBias = m.radius * st.scale * 0.04;
    std::vector<Vec3> pts, poly;
    for (const Part& part : d.parts) {
        pts.clear();
        r.beginPart();
        for (const auto& p : part.points) pts.push_back(place(p));
        const bool switched = part.switchId >= 0 && part.switchId < static_cast<int>(st.state.size());
        const int wanted = switched ? st.state[static_cast<std::size_t>(part.switchId)] : 0;
        for (const Face& f : part.faces) {
            // ASSUMPTION: if the chosen alternative is missing, the part is left out.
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
                if (dot(n, pts[f.indices[0]]) >= 0) continue; // faces away from the viewer
            }
            if (f.indices.size() == 2) {
                r.line(pts[f.indices[0]], pts[f.indices[1]], color, bias, st.thick);
            } else {
                poly.clear();
                for (auto i : f.indices) poly.push_back(pts[i]);
                r.polygon(poly, color, bias);
                // ASSUMPTION: struts and wings seen edge-on stay visible as a line.
                if (f.normal < 0 && r.isSliver(poly))
                    for (std::size_t i = 0; i < poly.size(); ++i) r.line(poly[i], poly[(i + 1) % poly.size()], color, bias, 1);
            }
        }
        for (const Disc& c : part.discs) r.disc(pts[c.point], c.radius * st.scale, c.color, bias);
    }
}

const Detail& pickDetail(const Model& m, std::size_t detail) {
    if (m.details.empty()) throw FormatError("Model without detail levels");
    return m.details[std::min(detail, m.details.size() - 1)];
}

} // namespace

void renderModel(Framebuffer& fb, const Model& m, const ModelView& v) {
    const Detail& d = pickDetail(m, v.detail);
    const double dist = v.distance * m.radius;
    // A model with radius 1 at distance 2.5 roughly fills the height of the image.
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
    st.thick = std::max(1, fb.width / 640); // ASSUMPTION: lines 2 pixels wide at 4 times the resolution
    drawDetail(r, m, d, st, [&](const Point3& p) { auto q = rotate(p); q.y += dist; return q; }, rotate);
}

double horizonRow(const GroundView& v) {
    return v.centerY - v.focal / v.pixelAspect * std::tan(v.pitch);
}

// Landscape with its own camera in world units. It is drawn before the airplane and always hidden by it (separate depth
// buffer). The camera looks horizontally (confirmed: the flagpole stays vertical in the image; with the tilt left free
// the fit to ps_075 yields 0.004 rad). When raising it (tilt) the eye rises so that the pivot stays in its place in the
// image, as with the airplane. ASSUMPTION: aspect ratio 1.2 as for the airplane; focal length fitted separately
// (L.focal). Direction to the sun in the horizontal camera of the airplane (x right, y forward, z up), length 1.
static Vec3 sunLight(const GroundView& v) {
    const double len = std::sqrt(dot(v.sun, v.sun));
    return len > 0 ? Vec3{-v.sun.x / len, -v.sun.y / len, -v.sun.z / len} : Vec3{0, 0, 1};
}

// Brightness of the textured models, also in 256 colors (then in their color steps). ASSUMPTION: values chosen by eye;
// darker than for the plain-colored models because the light covering would burn out otherwise.
constexpr double kTexturedAmbient = 0.60, kTexturedDiffuse = 0.40;
// In the landscape as bright as the plain-colored objects next to it (defaults of TrueColor).
constexpr double kSceneryAmbient = 0.82, kSceneryDiffuse = 0.38;

// Textured object of the landscape. place maps model points to camera coordinates, turn only the rotation; light:
// direction to the sun in the camera.
template <class Place, class Turn>
static void drawScenery(Raster& r, const TexturedMesh& t, const ColorMatch& index, Vec3 light, Place place, Turn turn) {
    std::vector<Raster::Corner> c(t.pos.size());
    for (std::size_t i = 0; i < c.size(); ++i)
        c[i] = {place(t.pos[i]), t.uv[i][0], t.uv[i][1],
                t.light[i] * (kSceneryAmbient + kSceneryDiffuse * std::max(0.0, dot(turn(t.nrm[i]), light)))};
    for (const auto& g : t.groups)
        for (std::size_t i = g.first; i < g.first + g.count; i += 3) {
            const std::array<Raster::Corner, 3> q{c[t.index[i]], c[t.index[i + 1]], c[t.index[i + 2]]};
            if (dot(cross(q[1].p - q[0].p, q[2].p - q[0].p), q[0].p) >= 0) continue; // back side
            r.triangle(q, g.textured ? &t.texture : nullptr, g.color, index);
            // Our choice: bars narrower than a pixel (legs and braces of the tower from afar) stay visible as a line
            // along the longest edge, as the original draws them as lines; otherwise they fall apart into dots.
            if (!r.isSliver({q[0].p, q[1].p, q[2].p})) continue;
            std::size_t e = 0;
            double longest = -1;
            for (std::size_t k = 0; k < 3; ++k) {
                const Vec3 d = q[(k + 1) % 3].p - q[k].p;
                if (dot(d, d) > longest) longest = dot(d, d), e = k;
            }
            const double b = (q[0].b + q[1].b + q[2].b) / 3;
            // color of the bar: texture at the center, at a level of about 8 texels per meter (1024 for 16 m)
            const Rgb bar = g.textured ? t.texture.sample((q[0].u + q[1].u + q[2].u) / 3, (q[0].v + q[1].v + q[2].v) / 3,
                                                          std::max(0, t.texture.levels() - 8))
                                       : g.color;
            r.line(q[e].p, q[(e + 1) % 3].p, scaled(bar, b), index, 1, 0.1 * kSceneryUnitsPerMeter);
        }
}

static void drawLandscape(Framebuffer& fb, const Landscape& L, const GroundView& v, double k) {
    const double focal = L.focal > 0 ? L.focal : v.focal;
    const double fy = focal / v.pixelAspect;
    const double yaw = L.yaw - L.turn; // ROTATE: the camera orbits the pivot
    const double fx0 = std::cos(L.yaw), fy0 = std::sin(L.yaw);
    const double cx = L.eyeX + L.pivot * fx0, cyW = L.eyeY + L.pivot * fy0; // pivot
    const double fwx = std::cos(yaw), fwy = std::sin(yaw);
    const double ex = cx - L.pivot * fwx, ey = cyW - L.pivot * fwy, ez = L.eyeZ + L.pivot * std::tan(L.tilt);
    const double cp = std::cos(L.tilt), sp = std::sin(L.tilt);
    // Same horizon row as sky and ground of the caller.
    const double centerY = horizonRow(v) + fy * std::tan(L.tilt);
    auto dir = [&](double x, double y, double z) { // world -> camera (x right, y forward, z up)
        const double r = x * fwy - y * fwx, d = x * fwx + y * fwy;
        return Vec3{r, d * cp - z * sp, d * sp + z * cp};
    };
    // ASSUMPTION: ground areas (tag byte 00 in the detail table) lie below everything else and are drawn first, without
    // depth comparison with the rest.
    Raster flat(fb, focal * k, v.pixelAspect, v.centerX * k, centerY * k, v.rowFrom, v.rowTo);
    Raster r(fb, focal * k, v.pixelAspect, v.centerX * k, centerY * k, v.rowFrom, v.rowTo);
    // sun as for the airplane, relative to the horizontal camera
    const Vec3 l = sunLight(v);
    const Vec3 cam{l.x, l.y * cp - l.z * sp, l.y * sp + l.z * cp};
    if (v.color) {
        flat.setTrueColor(v.color, cam, v.color->hazeDistance);
        r.setTrueColor(v.color, cam, v.color->hazeDistance);
    }
    for (int pass = 0; pass < 2; ++pass)
        for (const WorldObject& o : *L.world) {
            if (o.type >= L.objects->size()) throw FormatError("WLD: object number without an entry in the TBL");
            const Model& om = (*L.objects)[o.type];
            if (om.details.empty()) continue;
            const Detail& od = om.details.back(); // ASSUMPTION: always the finest level
            if ((od.flags == 0) != (pass == 0)) continue;
            const double s = std::ldexp(1.0, om.shift);
            // ASSUMPTION: an object is left out completely if its origin lies behind the eye or if the circle with the
            // header radius around the origin, projected at the depth origin + radius, lies completely beside the
            // image. Confirmed by ps_075/ps_006: the hangar at 1224/-2048 is missing there, of which a piece would
            // otherwise be in the image on the left; the trees at -20772/3168 (origin just outside on the right) are
            // visible. Contradiction: ps_010 shows a narrow piece of the hangar at 1224/0 on the left, which is left
            // out here (see OPEN.md).
            if (pass == 1 && L.originalCulling) {
                const Vec3 c = dir(o.x - ex, o.y - ey, o.z - ez);
                if (c.y <= 0) continue;
                const double rad = om.radius * s, x = focal * c.x / c.y, half = focal * rad / (c.y + rad);
                if (x + half < -v.centerX || x - half > 320 - v.centerX) continue;
            }
            const double a = o.angle * (2 * 3.14159265358979323846 / 4294967296.0);
            const double ca = std::cos(a), sa = std::sin(a);
            auto place = [&](const auto& p) {
                const double x = p.x * s, y = p.y * s;
                return dir(o.x + x * ca - y * sa - ex, o.y + x * sa + y * ca - ey, o.z + p.z * s - ez);
            };
            auto turnO = [&](const auto& p) { return dir(p.x * ca - p.y * sa, p.x * sa + p.y * ca, p.z); };
            if (L.textured && L.index && o.type < L.textured->size() && !(*L.textured)[o.type].pos.empty()) {
                // our models are already in world units (64 per meter): without the scale of the original object
                auto placeWorld = [&](const auto& p) {
                    return dir(o.x + p.x * ca - p.y * sa - ex, o.y + p.x * sa + p.y * ca - ey, o.z + p.z - ez);
                };
                drawScenery(pass == 0 ? flat : r, (*L.textured)[o.type], *L.index, cam, placeWorld, turnO);
                continue;
            }
            Style os;
            os.state = {L.side, 0, 0};
            os.thick = std::max(1, fb.width / 640);
            os.scale = s;
            drawDetail(pass == 0 ? flat : r, om, od, os, place, turnO);
        }
}

// ASSUMPTION: the airplane stands on wheels and tail skid. Raising the nose in radians until the first point behind the
// lowest one touches the ground.
static double restTilt(const std::vector<Vec3>& shape, double radius) {
    const Vec3 low = *std::min_element(shape.begin(), shape.end(), [](auto& a, auto& b) { return a.z < b.z; });
    double best = -1;
    for (const auto& p : shape)
        if (p.y < low.y - radius * 0.1) {
            const double t = std::atan2(p.z - low.z, low.y - p.y);
            if (best < 0 || t < best) best = t;
        }
    return std::max(best, 0.0);
}

GroundView cockpitView(const TexturedMesh& t, const Model& m, const CockpitLook& look, const GroundView& outside, Landscape& land) {
    if (!t.eye || t.pos.empty()) throw FormatError("Model without an eye point for the pilot");
    GroundView v = outside;
    const double tilt = v.restOnTail ? restTilt(t.restPos(), m.radius) : 0, ct = std::cos(tilt), st = std::sin(tilt);
    // Tilt the viewing direction with the airplane, then split it into heading and tilt against the horizontal.
    const double cp = std::cos(look.pitch), fwd = std::cos(look.yaw) * cp, up = std::sin(look.pitch);
    const double yaw = std::atan2(std::sin(look.yaw) * cp, fwd * ct - up * st);
    // When looking sideways the head moves along: up to 20 cm across and 10 cm higher. Only this way the pilot sees the
    // compass in the right wing root over the edge (checked on the model). ASSUMPTION.
    const double side = std::abs(look.yaw) < 1.5707963 ? std::sin(look.yaw) : std::copysign(1.0, look.yaw);
    v.eye = *t.eye + Vec3{-0.20 * side, 0, 0.10 * std::abs(side)} * t.unitsPerMeter;
    v.heading = -yaw;
    v.pitch = -std::asin(std::clamp(fwd * st + up * ct, -1.0, 1.0));
    v.focal = look.focal;
    v.centerX = 160;
    v.centerY = 100;
    const double turn = v.heading - outside.heading, c = std::cos(turn), s = std::sin(turn);
    v.sun = {outside.sun.x * c - outside.sun.y * s, outside.sun.x * s + outside.sun.y * c, outside.sun.z};
    if (!outside.landscape) return v;
    const Landscape& o = *outside.landscape;
    land = o;
    const double nose = o.yaw - o.turn + outside.heading; // direction of the nose in the landscape
    double ground = std::numeric_limits<double>::infinity();
    for (const auto& p : t.restPos()) ground = std::min(ground, p.y * st + p.z * ct);
    const double ex = v.eye->x, ey = v.eye->y * ct - v.eye->z * st;
    land.eyeX = o.eyeX + o.pivot * std::cos(o.yaw) + ey * std::cos(nose) + ex * std::sin(nose);
    land.eyeY = o.eyeY + o.pivot * std::sin(o.yaw) + ey * std::sin(nose) - ex * std::cos(nose);
    land.eyeZ = v.eye->y * st + v.eye->z * ct - ground;
    land.yaw = nose + yaw;
    land.tilt = v.pitch;
    land.focal = look.focal;
    land.pivot = land.turn = 0;
    land.originalCulling = false;
    v.landscape = &land;
    return v;
}

void renderGroundScene(Framebuffer& fb, const Model& m, const GroundView& v) {
    const Detail& d = pickDetail(m, v.detail);
    const double k = fb.width / 320.0, R = m.radius;
    Raster r(fb, v.focal * k, v.pixelAspect, v.centerX * k, v.centerY * k, v.rowFrom, v.rowTo);
    // Ground = lowest point of the drawn faces. The list of points also contains normals, which are not part of the
    // shape.
    auto chosen = [&](const Part& part, const Face& f) {
        const bool switched = part.switchId >= 0 && part.switchId < static_cast<int>(v.state.size());
        return f.group == (switched ? v.state[static_cast<std::size_t>(part.switchId)] : 0);
    };
    const TexturedMesh* tex = v.index ? v.textured : nullptr;
    std::vector<Vec3> own; // points of the drawn faces
    if (!tex)
        for (const Part& part : d.parts)
            for (const Face& f : part.faces)
                if (chosen(part, f))
                    for (auto i : f.indices) own.push_back({double(part.points[i].x), double(part.points[i].y), double(part.points[i].z)});
    const std::vector<Vec3>& shape = tex ? tex->restPos() : own;
    if (shape.empty()) return;
    const double tilt = v.restOnTail ? restTilt(shape, R) : 0; // nose up, radians
    const double ct = std::cos(tilt), stl = std::sin(tilt);
    const double ch = std::cos(v.heading), sh = std::sin(v.heading), cp = std::cos(v.pitch), sp = std::sin(v.pitch);
    auto worldV = [&](Vec3 p) {
        const double y = p.y * ct - p.z * stl, z = p.y * stl + p.z * ct;
        return Vec3{p.x * ch - y * sh, p.x * sh + y * ch, z};
    };
    auto world = [&](const Point3& p) { return worldV({double(p.x), double(p.y), double(p.z)}); };
    double ground = worldV(shape.front()).z;
    for (const auto& p : shape) ground = std::min(ground, worldV(p).z);
    const Vec3 eye = v.eye ? worldV(*v.eye) : Vec3{v.side * R, -v.distance * R, ground + v.height * R};
    auto view = [&](Vec3 w) { // world -> camera, camera tilted down by pitch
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

    // Shadow: all faces of the chosen alternatives, laid onto the ground along the light. ASSUMPTION: one color,
    // regardless of the viewing direction.
    if (v.sun.z < 0) {
        r.beginPart();
        r.shadowMode = true;
        std::vector<Vec3> poly;
        if (tex) {
            std::vector<Vec3> flat(tex->pos.size());
            for (std::size_t i = 0; i < flat.size(); ++i) flat[i] = onGround(worldV(tex->pos[i]));
            for (const auto& g : tex->groups)
              for (std::size_t i = g.first; i < g.first + g.count; i += 3) {
                if (g.rotor && tex->rotorBlur > 0.5) break; // fast turning blades hardly cast a shadow
                poly = {flat[tex->index[i]], flat[tex->index[i + 1]], flat[tex->index[i + 2]]};
                if (r.misses(poly[0], poly[1], poly[2])) continue;
                r.polygon(poly, v.shadowColor, 0);
            }
            for (const auto& w : tex->wires) r.line(onGround(worldV(w.a)), onGround(worldV(w.b)), v.shadowColor, 0, 1);
        } else if (mesh) {
            for (const MeshFace& f : mesh->faces) {
                if (!meshChosen(f.switchId, f.group) || f.bias == 1.0) continue; // markings cast no shadow of their own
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

    if (tex) {
        constexpr double ambient = kTexturedAmbient, diffuse = kTexturedDiffuse;
        const Vec3 l = sunLight(v);
        std::vector<Raster::Corner> c(tex->pos.size());
        for (std::size_t i = 0; i < c.size(); ++i) {
            c[i] = {view(worldV(tex->pos[i])), tex->uv[i][0], tex->uv[i][1],
                    tex->light[i] * (ambient + diffuse * std::max(0.0, dot(worldV(tex->nrm[i]), l)))};
        }
        auto drawGroup = [&](const TexturedMesh::Group& g, double alpha) {
            for (std::size_t i = g.first; i < g.first + g.count; i += 3) {
                const std::array<Raster::Corner, 3> t{c[tex->index[i]], c[tex->index[i + 1]], c[tex->index[i + 2]]};
                if (dot(cross(t[1].p - t[0].p, t[2].p - t[0].p), t[0].p) >= 0) continue; // back side
                r.triangle(t, g.textured ? &tex->texture : nullptr, g.color, *v.index, alpha);
            }
        };
        const double blur = tex->rotorBlur;
        for (const auto& g : tex->groups)
            if (!g.rotor || blur <= 0) drawGroup(g, 1);
        // Wires: 1 pixel from the outside. In the cockpit they are so close that their thickness counts, there they are
        // a band across the line of sight. ASSUMPTION: all cables and wires 3.5 mm thick (the file does not know a
        // thickness).
        const double half = 0.5 * 0.0035 * tex->unitsPerMeter;
        for (const auto& w : tex->wires) {
            const Vec3 a = view(worldV(w.a)), b = view(worldV(w.b));
            r.line(a, b, w.color, *v.index, 1);
            if (!v.eye) continue;
            const Vec3 across = normalized(cross(b - a, a)) * half;
            const Raster::Corner a0{a - across}, a1{a + across}, b0{b - across}, b1{b + across};
            r.triangle({a0, a1, b1}, nullptr, w.color, *v.index);
            r.triangle({a0, b1, b0}, nullptr, w.color, *v.index);
        }
        // Translucent things last: rotor in transition and its disc. The muzzle flash lies behind it, so seen from the
        // front it comes first.
        auto drawFlash = [&] {
            for (const auto& f : tex->flash) {
                std::array<Raster::Corner, 3> t;
                for (std::size_t i = 0; i < 3; ++i) t[i].p = view(worldV(f.p[i])), t[i].b = 1;
                r.triangle(t, nullptr, f.color, *v.index, f.alpha);
            }
        };
        bool fromFront = false;
        if (!tex->flash.empty()) {
            const Vec3 at = tex->flash[0].p[0];
            fromFront = view(worldV(at + tex->flash[0].normal)).y < view(worldV(at)).y;
        }
        if (fromFront) drawFlash();
        if (blur > 0) {
            for (const auto& g : tex->groups)
                if (g.rotor) drawGroup(g, 1 - blur);
            for (const auto& f : tex->swept) {
                std::array<Raster::Corner, 3> t;
                for (std::size_t i = 0; i < 3; ++i) t[i].p = view(worldV(f.p[i]));
                const Vec3 n = worldV(f.normal);
                const Vec3 camera = view(worldV(f.p[0] + f.normal)) - t[0].p; // normal in camera coordinates
                const double b = ambient + diffuse * std::max(0.0, dot(dot(camera, t[0].p) < 0 ? n : -n, l));
                for (auto& q : t) q.b = b;
                r.triangle(t, nullptr, f.color, *v.index, blur * f.alpha);
            }
        }
        if (!fromFront) drawFlash();
        return;
    }

    Style st;
    st.state = v.state;
    st.zoneColors = v.zoneColors;
    st.thick = std::max(1, fb.width / 640);
    if (!mesh) {
        drawDetail(r, m, d, st, [&](const Point3& p) { return view(world(p)); }, turn);
        return;
    }
    // Refined mesh: faces in the order of the mesh, markings lie just above their surface and have their own depth
    // offset (MeshFace::bias).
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
        if (!twoSided && dot(turnV(f.facing), poly[0]) >= 0) continue; // faces away from the viewer
        r.polygon(poly, color, f.bias, f.smooth ? &nrm : nullptr);
        if (twoSided && r.isSliver(poly))
            for (std::size_t i = 0; i < poly.size(); ++i) r.line(poly[i], poly[(i + 1) % poly.size()], color, f.bias, 1);
    }
    for (const MeshDisc& c : mesh->discs)
        if (meshChosen(c.switchId, c.group)) r.disc(cam[c.center], c.radius, c.color, 1.5);
}

void renderGroundSceneParallel(Framebuffer& fb, const Model& m, const GroundView& v) {
    // Every thread computes all corners itself. At 320x200 that dominates: measured, 8 threads are hardly faster than 2
    // but take 2 to 3 times the computing time.
    const int n = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, fb.width < 640 ? 2 : 8);
    std::vector<std::future<void>> jobs;
    // Every strip has its own depth buffers and writes only to its rows of fb and v.color->out.
    for (int i = 0; i < n; ++i) {
        GroundView part = v;
        part.rowFrom = fb.height * i / n;
        part.rowTo = fb.height * (i + 1) / n;
        jobs.push_back(std::async(std::launch::async, [&fb, &m, part] { renderGroundScene(fb, m, part); }));
    }
    for (auto& j : jobs) j.wait();
    for (auto& j : jobs) j.get(); // pass on the error of a strip
}

void paintBands(Framebuffer& fb, int horizon, int rows) {
    const int k = fb.width / 320;
    // Sky: bands of 4 rows from color 63 at the horizon up to 49, above that 48 (ps_004).
    for (int y = 0; y < rows; ++y) {
        std::uint8_t col;
        if (y < horizon) col = static_cast<std::uint8_t>(std::max(48, 63 - (horizon - 1 - y) / 4));
        // Ground at the horizon: 3 rows of color 119, confirmed in all backgrounds (horizon 72 to 78) at the left edge,
        // where there is no scenery. ASSUMPTION: fixed number of rows, no haze by distance; plain 125 below. The
        // landscape is drawn over it.
        else if (y < horizon + kHorizonBand) col = 119;
        else col = 125;
        fb.fillRect(0, y * k, 320 * k, k, col);
    }
}

void paintSkyAndGround(const TrueColor& tc, const GroundView& v, int rows) {
    if (!tc.pal || !tc.out || tc.out->width <= 0) return;
    const Palette& pal = *tc.pal;
    RgbImage& out = *tc.out;
    const double k = out.width / 320.0;
    const double h = horizonRow(v);
    // ground geometry of the landscape camera (see drawLandscape); without a landscape its defaults.
    const Landscape* L = v.landscape;
    const double focal = L && L->focal > 0 ? L->focal : 132.3;
    const double tilt = L ? L->tilt : 0;
    const double fy = focal / v.pixelAspect;
    const double eyeZ = L ? L->eyeZ + L->pivot * std::tan(tilt) : 136.2;
    const double centerY = h + fy * std::tan(tilt);
    rows = std::min(rows, out.height);
    for (int y = 0; y < rows; ++y) {
        const double yc = (y + 0.5) / k; // row in the 320x200 grid
        Rgb c;
        if (yc < h) {
            // The middle of every band of the original (4 rows) carries exactly its color.
            const double t = std::clamp((h - yc - 2) / 4, 0.0, 15.0);
            const int i = static_cast<int>(std::floor(t));
            c = mixed(pal[static_cast<std::size_t>(63 - i)], pal[static_cast<std::size_t>(std::max(48, 62 - i))], t - i);
        } else {
            const double a = std::atan((yc - centerY) / fy) + tilt; // view below the horizontal
            const double d = a > 1e-6 ? eyeZ / std::tan(a) : 1e12;
            const double far = std::clamp((d - tc.farGroundFrom) / (tc.farGroundTo - tc.farGroundFrom), 0.0, 1.0);
            c = mixed(pal[125], pal[119], far * far * (3 - 2 * far));
            c = mixed(c, tc.haze, tc.hazeMax * (1 - std::exp(-d / tc.hazeDistance)));
        }
        std::fill_n(out.px.begin() + static_cast<std::ptrdiff_t>(y) * out.width, out.width, c);
    }
}

} // namespace rb
