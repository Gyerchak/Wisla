#include "flyover.hpp"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>
namespace flyover {
namespace {
using std::clamp;
using P = QPointF;
using Line = QPolygonF;
using std::array;
using std::vector;
constexpr double rad = std::numbers::pi / 180.;
struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V b) const { return {x + b.x, y + b.y, z + b.z}; }
    V operator-(V b) const { return {x - b.x, y - b.y, z - b.z}; }
    V operator*(float s) const { return {x * s, y * s, z * s}; }
};
V xyz(P p, double height) {
    return {float(p.x()), float(p.y()), float(height)};
}
float dot(V a, V b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
V unit(V n) {
    return n * (1.f / std::sqrt(std::max(.000001f, dot(n, n))));
}
float sat(float v) {
    return clamp(v, 0.f, 1.f);
}
V blend(V a, V b, float k) {
    return a + (b - a) * k;
}
float frac(float v) {
    return v - std::floor(v);
}
float norm(P p) {
    return float(std::hypot(p.x(), p.y()));
}
P normalized(P p) {
    return p / std::max(.001f, norm(p));
}
quint32 mix(quint32 s) {
    s ^= s >> 16;
    s *= 0x7feb352du;
    s ^= s >> 15;
    s *= 0x846ca68bu;
    return s ^ (s >> 16);
}
float noise(int x, int y) {
    return (mix(quint32(x) * 81221u + quint32(y) * 9157u) & 65535u) / 65535.f;
}
QRgb rgb(V c) {
    return qRgb(clamp(int(c.x + .5f), 0, 255), clamp(int(c.y + .5f), 0, 255), clamp(int(c.z + .5f), 0, 255));
}
V grass(int code) {
    switch (code) {
    case 10:
        return {83, 111, 72};
    case 30:
        return {151, 167, 102};
    case 40:
        return {185, 171, 105};
    case 50:
        return {178, 175, 161};
    case 60:
        return {194, 172, 140};
    case 70:
        return {208, 216, 215};
    case 80:
        return {55, 133, 159};
    case 90:
        return {104, 144, 115};
    default:
        return {146, 158, 105};
    }
}
enum Kind { Plain, Soil, Water, Street, Track, Wall, Roof, Pitched, Crown };
struct Material {
    V tint;
    int type = Plain, style = 0;
    unsigned seed = 0;
};
struct Vertex {
    V p;
    float u = 0, v = 0;
    Vertex between(Vertex b, float f) const {
        return {blend(p, b.p, f), u + (b.u - u) * f, v + (b.v - v) * f};
    }
};
struct Triangle {
    Vertex a, b, c;
    Material mat;
};
struct Group {
    int start, end;
    V centre;
    float radius;
};
constexpr V sun = {-.52f, -.41f, .75f};
V solar(V p) {
    return {p.x - p.z * (sun.x / sun.z), p.y - p.z * (sun.y / sun.z), p.z};
}
struct TextureBox {
    P origin, axis, side;
    double width = 1, height = 1;
    Vertex sample(P p, double z) const {
        return {xyz(p, z), float(P::dotProduct(p - origin, axis)), float(P::dotProduct(p - origin, side))};
    }
    P point(double u, double v) const { return origin + axis * u + side * v; }
    explicit TextureBox(const Line &line) {
        float longest = 0;
        for (int i = 1; i < line.size(); ++i) {
            auto e = line[i] - line[i - 1];
            if (float l = norm(e); l > longest) {
                longest = l;
                axis = normalized(e);
            }
        }
        if (axis.x() < 0)
            axis = -axis;
        side = {-axis.y(), axis.x()};
        double x0 = 1.e10, y0 = x0, x1 = -x0, y1 = -x0;
        for (auto p : line) {
            auto u = P::dotProduct(p, axis), v = P::dotProduct(p, side);
            x0 = std::min(x0, u);
            x1 = std::max(x1, u);
            y0 = std::min(y0, v);
            y1 = std::max(y1, v);
        }
        origin = axis * x0 + side * y0;
        width = x1 - x0;
        height = y1 - y0;
    }
};
double twiceArea(const Line &l) {
    if (l.size() < 3)
        return 0;
    double a = l.last().x() * l.first().y() - l.first().x() * l.last().y();
    for (int i = 1; i < l.size(); ++i)
        a += l[i - 1].x() * l[i].y() - l[i].x() * l[i - 1].y();
    return a;
}
V wallColor(int style, unsigned seed) {
    constexpr V base[6][4] = {{{242, 190, 130}, {229, 156, 135}, {237, 216, 177}, {182, 202, 183}},
                              {{239, 237, 230}, {238, 222, 193}, {202, 206, 201}, {245, 233, 206}},
                              {{183, 178, 162}, {167, 167, 158}, {184, 183, 179}, {161, 166, 159}},
                              {{207, 213, 204}, {230, 213, 199}, {214, 213, 200}, {213, 219, 207}},
                              {{91, 146, 171}, {104, 148, 159}, {136, 163, 173}, {100, 141, 163}},
                              {{243, 236, 215}, {220, 215, 203}, {224, 225, 222}, {207, 201, 187}}};
    return base[style][seed % 4];
}
V surface(const Material &m, float u, float v, float far, float sunlit) {
    V c = m.tint;
    if (m.type == Wall) {
        if (far > 870)
            return c * (m.style == 4 ? .85f : .87f);
        const float x = frac(u), y = frac(v);
        int i = int(std::floor(u)), j = int(std::floor(v));
        auto random = mix(m.seed + unsigned(i) * 7 + unsigned(j) * 431);
        float var = (random % 53) * .004f;
        V glass = {63 + 63 * var, 89 + 106 * var, 110 + 131 * var};
        if (m.style == 4) {
            float reflection = .78f + .014f * std::min(22, j) + .15f * (frac(.097f * u + .033f * v) > .55f);
            if (x < .052f || y < .075f)
                return c * .46f;
            if (y < .24f)
                return c * .64f;
            if (x > .96f || y > .96f)
                return c * 1.35f;
            return c * (reflection + var * .37f);
        }
        bool doorway = j == 0 && i % 7 == 2;
        if (m.style == 3) {
            if ((unsigned(i) + m.seed) % 5 == 0)
                c = blend(c, {198, 146, 96}, .58);
            if (x < .027f || y < .035f)
                c = c * .74f;
        }
        if (m.style == 5 && j == 0)
            c = {86, 81, 73};
        bool balcony = j > 0 && ((m.style == 5 && i % 3 != 1) || (m.style == 3 && i % 4 == 0));
        V base = c;
        if (balcony)
            c = c * .56f;
        if (m.style == 0) {
            if (j == 0)
                c = c * .92f;
            if (y < .06f)
                return c * 1.16f;
            if (y < .115f)
                return c * .82f;
        }
        if (m.style == 2 && x > .20f && y > .20f)
            c = c * .58f;
        float window = m.style == 1 ? .44f : m.style == 0 ? .185f : m.style == 2 ? .29f : .30f;
        float offset = x - (m.style == 2 ? .625f : .5f);
        float edge = window - std::abs(offset);
        float floor = doorway ? 0.f : balcony ? .08f : m.style == 0 ? .18f : .265f;
        if (edge > 0 && y >= floor && y < .843f) {
            if (far < 345 && (std::abs(offset) < .018f || edge < .024f || y < floor + .035f ||
                              (m.style == 0 && y > .60f && y < .64f)))
                c = base * 1.14f;
            else
                c = glass * (y > .736f ? .76f : 1.f);
        }
        if (m.style == 2 && x < .045f)
            c = base * 1.22f;
        if (doorway && y > .82f && y < .94f)
            c = {61, 76, 77};
        if (balcony && y < .36f) {
            c = m.style == 5 ? V{121, 154, 157} : base * .9f;
            if (y < .09f || y > .31f)
                c = base * 1.05f;
            else if (far < 270 && frac(x * 4) < .085f)
                c = c * .58f;
        }
        return c;
    }
    if (m.type == Street || m.type == Track) {
        float x = std::abs(u);
        if (m.type == Track) {
            // Four metres per track. Preserve a matching centreline for single track.
            int tracks = clamp(int(std::lround(m.style / 20.f)), 1, 3);
            if (tracks == 2)
                x = std::abs(x - 2.f);
            if (tracks == 3 && x > 2.f)
                x = std::abs(x - 4.f);
            if (std::abs(x - .72f) < .12f)
                return {180, 178, 166};
            if (x < 1.6f && frac(v / .84f) < .40f)
                return {84, 75, 66};
        } else {
            float halfWidth = m.style * .05f;
            if (x > halfWidth + .95f)
                return {154, 153, 140};
            if (x > halfWidth)
                return {194, 191, 173};
            if (far < 470 && halfWidth > 2.65f) {
                int lanes = clamp(qRound(halfWidth / 3.5f), 1, 6);
                float laneWidth = halfWidth / lanes;
                float paint = std::abs(x - std::round(x / laneWidth) * laneWidth);
                if ((x < halfWidth - .5f && paint < .103f && frac(v / 6) < .47f) ||
                    std::abs(x - halfWidth + .32f) < .09f)
                    return {235, 225, 191};
            }
        }
        return c;
    }
    if (m.type == Pitched && far < 170) {
        return c * (frac(v * 2.7f) < .11 ? .84f : .94f + .055f * frac(u * 3.2f));
    }
    if (m.type == Roof && far < 260) {
        if (frac(u * .31f) < .028f || frac(v * .22f) < .03f)
            c = c * .88f;
        return c;
    }
    if (m.type == Soil) {
        float gravel = noise(int(u * 1.6f), int(v * 1.6f)) - .5f;
        if (m.style == 50) {
            // Expansion joints and pavers become visible at street scale.
            if (far < 300 && (frac((u - v * .28f) / 6) < .027f || frac((v + u * .28f) / 6) < .027f))
                gravel -= .65f;
            return c * (1 + .047f * gravel);
        }
        return c * (1 + .07f * gravel);
    }
    if (m.type == Water) {
        float n = noise(int(u * .15f), int(v * 1.25f));
        return c * (.92f + n * .16f) + V{20, 29, 25} * sunlit;
    }
    return c;
}
} // namespace
struct Renderer::Impl {
    vector<Triangle> mesh;
    vector<Group> groups;
    vector<Ground> samples;
    vector<float> shadow;
    double radius = 1000, spacing = 15;
    int N = 0, shadowN = 2048;
    float shadowPx = 1;
    float originZ = 0;
    QImage tallest;
    vector<quint8> ambient;
    void tri(Vertex a, Vertex b, Vertex c, Material m) { mesh.push_back({a, b, c, m}); }
    void quad(Vertex a, Vertex b, Vertex c, Vertex d, Material m) {
        tri(a, b, c, m);
        tri(a, c, d, m);
    }
    Ground &cell(int x, int y) { return samples[y * (N + 1) + x]; }
    double ground(P p) const;
    V eyeAt(Camera camera) const;
    void closeGroup(int start);
    void box(const TextureBox &basis, P center, double w, double h, double base, double z, V color);
    void building(const Building &);
    void street(const Road &);
    void tree(P centre, unsigned seed);
    void vehicle(const Vehicle &v, unsigned seed);
    void buildShadows();
    explicit Impl(const Scene &);
    QImage render(QSize, Camera) const;
};
double Renderer::Impl::ground(P p) const {
    auto f = [&](double v) { return clamp((v + radius) / spacing, 0., N - .000001); };
    double x = f(p.x()), y = f(p.y());
    int i = int(x), j = int(y), k = j * (N + 1) + i;
    double u = x - i, v = y - j;
    return u > v
               ? samples[k].height * (1 - u) + samples[k + 1].height * (u - v) + samples[k + N + 2].height * v
               : samples[k].height * (1 - v) + samples[k + N + 1].height * (v - u) +
                     samples[k + N + 2].height * u;
}
void Renderer::Impl::closeGroup(int start) {
    if (start >= int(mesh.size()))
        return;
    V min = mesh[start].a.p, max = min;
    for (int i = start; i < int(mesh.size()); i++)
        for (auto p : {mesh[i].a.p, mesh[i].b.p, mesh[i].c.p}) {
            min.x = std::min(p.x, min.x);
            min.y = std::min(p.y, min.y);
            min.z = std::min(p.z, min.z);
            max.x = std::max(p.x, max.x);
            max.y = std::max(p.y, max.y);
            max.z = std::max(p.z, max.z);
        }
    groups.push_back({start, int(mesh.size()), (min + max) * .5,
                      norm({max.x - min.x, max.y - min.y}) * .5f + (max.z - min.z) * .5f});
}
void Renderer::Impl::box(const TextureBox &basis, P center, double w, double h, double base, double z,
                         V color) {
    P a = basis.axis * (w * .5), b = basis.side * (h * .5);
    P corners[] = {center - a - b, center + a - b, center + a + b, center - a + b};
    Material plain{color};
    for (int i = 0; i < 4; i++) {
        auto v = corners[i], u = corners[(i + 1) % 4];
        quad({xyz(v, base)}, {xyz(u, base)}, {xyz(u, z)}, {xyz(v, z)}, plain);
    }
    quad({xyz(corners[0], z)}, {xyz(corners[1], z)}, {xyz(corners[2], z)}, {xyz(corners[3], z)}, plain);
}
void Renderer::Impl::building(const Building &b) {
    if (b.foot.size() < 3)
        return;
    const int style = clamp(b.style, 0, 5), levels = clamp(b.levels, 1, 100);
    auto centre = b.foot.boundingRect().center();
    auto seed = mix(quint32(qRound(centre.x() * 10)) * 19u + quint32(qRound(centre.y() * 10)));
    double roof = ground(centre) + levels * 3.15;
    const auto walls = wallColor(style, seed);
    vector<double> ys;
    struct Edge {
        P a, b;
    };
    vector<Edge> edges;
    auto addRing = [&](Line line, bool inner) {
        if (line.size() < 3)
            return;
        if (line.front() != line.back())
            line << line.front();
        if ((twiceArea(line) < 0) != inner)
            std::reverse(line.begin(), line.end());
        for (int i = 1; i < line.size(); i++) {
            auto a = line[i - 1], bb = line[i];
            auto length = norm(bb - a);
            if (length < .002)
                continue;
            double footA = ground(a), footB = ground(bb);
            roof = std::max({roof, footA + 2., footB + 2.});
            ys.push_back(a.y());
            if (a.y() != bb.y())
                edges.push_back({a, bb});
        }
        return;
    };
    addRing(b.foot, false);
    for (auto &h : b.holes)
        addRing(h, true);
    auto sides = [&](Line line, bool inner) {
        if (line.size() < 3)
            return;
        if (line.front() != line.back())
            line << line.front();
        if ((twiceArea(line) < 0) != inner)
            std::reverse(line.begin(), line.end());
        for (int i = 1; i < line.size(); i++) {
            P a = line[i - 1], bb = line[i];
            float bays = clamp(std::round(norm(bb - a) / (style == 4 ? 2.f : 3.3f)), 1.f, 160.f);
            float floors = float(levels);
            double foundation = std::min({ground(a), ground(bb), roof - 3.15 * levels}) - .7;
            quad({xyz(a, foundation), 0, -.22f}, {xyz(bb, foundation), bays, -.22f},
                 {xyz(bb, roof), bays, floors}, {xyz(a, roof), 0, floors}, {walls, Wall, style, seed});
        }
    };
    sides(b.foot, false);
    for (auto &hole : b.holes)
        sides(hole, true);
    TextureBox basis(b.foot);
    double w = basis.width, h = basis.height;
    if (w < .05 || h < .05)
        return;
    int corners = int(b.foot.size()) - (b.foot.front() == b.foot.back());
    if (style == 0 && b.holes.empty() && corners == 4 && std::abs(twiceArea(b.foot)) > 1.96 * w * h &&
        w > 3 && h > 3) {
        double ridgeHeight = std::min({w * .23, h * .35, 5.});
        auto v = [&](double x, double y, double z) { return basis.sample(basis.point(x, y), z); };
        auto eave = [&](double u, double v) {
            auto point = basis.point(u, v);
            auto it = std::min_element(b.foot.cbegin(), b.foot.cend(),
                                       [&](P a, P b) { return norm(a - point) < norm(b - point); });
            return basis.sample(*it, roof);
        };
        auto a = eave(0, 0), b1 = eave(w, 0), c = eave(w, h), d = eave(0, h);
        auto l = v(w * .2, h * .5, roof + ridgeHeight), r = v(w * .8, h * .5, roof + ridgeHeight);
        Material tiles{V{171, 80, 54} * (.85f + .032f * (seed % 10)), Pitched};
        quad(a, b1, r, l, tiles);
        tri(b1, c, r, tiles);
        quad(c, d, l, r, tiles);
        tri(d, a, l, tiles);
        if (w > 12)
            box(basis, basis.point(w * .28, h * .5), .85, .89, roof + ridgeHeight - .8,
                roof + ridgeHeight + 1.1, {189, 140, 110});
        return;
    }
    // Slice polygon rings at each vertex ordinate. Pair crossings by parity,
    // so roof geometry follows concavity, interior courtyards and wings.
    std::sort(ys.begin(), ys.end());
    ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
    struct Crossing {
        double low, mid, high;
    };
    vector<Crossing> crossings;
    Material m = {style == 4   ? V{111, 135, 141}
                  : style == 0 ? V{161, 83, 59}
                               : V{174, 170, 157},
                  style == 0 ? Pitched : Roof};
    for (size_t i = 1; i < ys.size(); i++) {
        auto y = ys[i - 1], y2 = ys[i], mid = (y + y2) * .5;
        crossings.clear();
        for (const auto &edge : edges) {
            if ((edge.a.y() > mid) == (edge.b.y() > mid))
                continue;
            auto at = [&](double v) {
                return edge.a.x() + (edge.b.x() - edge.a.x()) * (v - edge.a.y()) / (edge.b.y() - edge.a.y());
            };
            crossings.push_back({at(y), at(mid), at(y2)});
        }
        std::sort(crossings.begin(), crossings.end(), [](auto &a, auto &b) { return a.mid < b.mid; });
        if (mesh.size() + crossings.size() > 1300000)
            return;
        for (size_t k = 1; k < crossings.size(); k += 2) {
            auto l = crossings[k - 1], r = crossings[k];
            quad(basis.sample({l.low, y}, roof), basis.sample({r.low, y}, roof),
                 basis.sample({r.high, y2}, roof), basis.sample({l.high, y2}, roof), m);
        }
    }
    if (style != 0 && w > 10 && h > 8 && b.holes.empty() && std::abs(twiceArea(b.foot)) > 1.8 * w * h) {
        auto center = basis.point(w * .34, h * .45);
        if (b.foot.containsPoint(center, Qt::OddEvenFill))
            box(basis, center, 4.2, 2.8, roof, roof + 1.4, {132, 142, 146});
        if ((style == 5 || style == 4) && w > 15)
            box(basis, basis.point(.71 * w, .5 * h), .24 * w, .68 * h, roof, roof + .35, {46, 73, 92});
    }
}
void Renderer::Impl::street(const Road &road) {
    // Clip ribbons to the same triangles that tessellate the ground. On an
    // incline, connecting just the two shoulders can bury half a carriageway.
    const double half = road.rail ? clamp(road.width * .5, 2., 6.) : clamp(road.width * .5, 1.1, 22.);
    const double width = half + (road.rail ? 0 : 1.55);
    Material mat = {road.rail ? V{149, 132, 108} : V{101, 107, 106}, road.rail ? Track : Street,
                    qRound(half * 10)};
    double v = 0;
    for (int i = 1; i < road.line.size(); ++i) {
        if (mesh.size() > 650000)
            break;
        P a = road.line[i - 1], b = road.line[i];
        double length = std::hypot(b.x() - a.x(), b.y() - a.y());
        if (length < .1)
            continue;
        P d = (b - a) / length, side(-d.y(), d.x());
        double start = 0, stop = length, extent = radius + width;
        auto trim = [&](double value, double delta) {
            if (std::abs(delta) < 1e-8)
                return std::abs(value) < extent;
            double low = (-extent - value) / delta, high = (extent - value) / delta;
            if (low > high)
                std::swap(low, high);
            start = std::max(start, low);
            stop = std::min(stop, high);
            return stop > start;
        };
        if (!trim(a.x(), d.x()) || !trim(a.y(), d.y()))
            continue;
        const double altitude = .18 + (road.rail ? .05 : half * .001);
        auto sample = [&](P point) {
            return Vertex{xyz(point, ground(point) + altitude), float(P::dotProduct(point - a, side)),
                          float(v + P::dotProduct(point - a, d))};
        };
        auto corner = [&](int i, int j) { return P(-radius + spacing * i, -radius + spacing * j); };
        auto cellIndex = [&](double x) { return clamp(int(std::floor((x + radius) / spacing)), 0, N - 1); };
        for (double at = start; at < stop; at += spacing * 2) {
            P p = a + d * at, q = a + d * std::min(stop, at + spacing * 2);
            int xlo = cellIndex(std::min(p.x(), q.x()) - width),
                xhi = cellIndex(std::max(p.x(), q.x()) + width);
            int ylo = cellIndex(std::min(p.y(), q.y()) - width),
                yhi = cellIndex(std::max(p.y(), q.y()) + width);
            for (int y = ylo; y <= yhi; ++y)
                for (int x = xlo; x <= xhi; ++x) {
                    for (int upper = 0; upper < 2; ++upper) {
                        array<P, 10> poly{corner(x, y), upper ? corner(x + 1, y + 1) : corner(x + 1, y),
                                          upper ? corner(x, y + 1) : corner(x + 1, y + 1)};
                        int count = 3;
                        auto clip = [&](P origin, P axis, double margin) {
                            if (count < 3)
                                return;
                            int n = 0;
                            array<P, 10> cut;
                            for (int k = 0; k < count; k++) {
                                P a = poly[k], b = poly[(k + 1) % count];
                                double da = P::dotProduct(a - origin, axis) + margin;
                                double db = P::dotProduct(b - origin, axis) + margin;
                                if (da >= 0)
                                    cut[n++] = a;
                                if ((da < 0) != (db < 0))
                                    cut[n++] = a + (b - a) * (da / (da - db));
                            }
                            poly = cut;
                            count = n;
                        };
                        clip(p, d, at == start ? .40 : 0);
                        clip(q, -d, at + 2 * spacing >= stop ? .40 : 0);
                        clip(p, side, width);
                        clip(p, -side, width);
                        if (count < 3)
                            continue;
                        auto base = sample(poly[0]), last = sample(poly[1]);
                        for (int j = 2; j < count; ++j) {
                            auto vertex = sample(poly[j]);
                            tri(base, last, vertex, mat);
                            last = vertex;
                        }
                    }
                }
        }
        v += length;
    }
}
void Renderer::Impl::vehicle(const Vehicle &v, unsigned seed) {
    const P c = v.centre;
    const P d = norm(v.direction) > .0001 ? normalized(v.direction) : P(1, 0);
    TextureBox basis(Line{c, c + d});
    const double level = ground(c) + .21;
    const V chassis = {40, 48, 55}, glass = {57, 94, 115};
    constexpr V paints[] = {{217, 211, 197}, {208, 149, 55},  {189, 79, 63},
                            {65, 97, 128},   {127, 140, 138}, {67, 66, 71}};
    const V paint = paints[mix(seed) % 6];
    auto part = [&](double offset, double length, double width, double bottom, double top, V color) {
        box(basis, c + d * offset, length, width, level + bottom, level + top, color);
    };
    if (v.kind == 3) {
        part(0, .27, .39, 0, .81, chassis);
        part(0, .37, .48, .81, 1.48, paint);
        part(.03, .24, .22, 1.48, 1.76, {185, 143, 110});
        return;
    }
    if (v.kind == 2) {
        for (double at : {-8.8, 8.8}) {
            part(at, 17.4, 2.52, 0, .65, chassis);
            part(at, 17.4, 2.96, .65, 1.53, {194, 202, 206});
            part(at, 17.4, 2.98, 1.53, 2.65, glass);
            part(at, 17.35, 2.96, 2.65, 2.89, {195, 69, 55});
            part(at, 17.35, 2.94, 2.89, 3.8, {212, 214, 208});
            part(at - 4., 4., 2., 3.8, 4.14, {131, 143, 146});
        }
    } else if (v.kind == 1) {
        part(0, 9.6, 2.3, .21, .76, chassis);
        part(-1.25, 7.3, 2.58, .76, 3.91, {213, 212, 204});
        part(3.75, 2.2, 2.52, .62, 1.81, paint);
        part(3.75, 2.18, 2.46, 1.81, 2.86, glass);
        part(3.75, 2.14, 2.5, 2.86, 3.25, paint);
    } else {
        part(0, 4.45, 1.77, .16, .48, chassis);
        part(0, 4.52, 1.9, .48, .96, paint);
        part(-.23, 2.96, 1.68, .96, 1.44, glass);
        part(-.24, 2.39, 1.67, 1.44, 1.56, paint);
        part(-2.27, .07, 1.77, .69, .8, {217, 43, 35});
    }
}
void Renderer::Impl::tree(P c, unsigned seed) {
    double z = ground(c), height = 6 + (seed % 70) * .1, r = height * .36;
    Material base{V{68, 113, 60} * (.85f + .027f * (seed % 16)), Crown};
    Vertex a{xyz(c, z + .23 * height)}, b{xyz(c + P(.3, -.4), z + height)};
    // Seasonal broadleaf canopies on two staggered irregular rings.
    auto edge = [&](int i, bool upper) {
        i %= 5;
        auto id = mix(seed + unsigned(i) * 7 + (upper ? 27 : 4));
        double t = (i + seed % 9 * .1 + (upper ? .3 : 0)) * std::numbers::pi * .4;
        double w = r * ((upper ? .76 : .93) + .009 * (id % 22));
        return Vertex{xyz(c + P(w * std::cos(t), w * std::sin(t)),
                          z + height * ((upper ? .70 : .41) + .014 * (id % 9)))};
    };
    Vertex lower = edge(0, false), upper = edge(0, true);
    for (int i = 1; i <= 5; ++i) {
        auto lo = edge(i, false), hi = edge(i, true);
        tri(upper, hi, b, base);
        tri(lo, lower, a, base);
        quad(lower, lo, hi, upper, base);
        lower = lo;
        upper = hi;
    }
    V top = xyz(c, z + .4 * height);
    for (P d : {P(.22, 0), P(0, .22)})
        tri({xyz(c + d, z - .1)}, {xyz(c - d, z - .1)}, {top}, {V{81, 66, 43}});
}
Renderer::Impl::Impl(const Scene &scene) {
    radius = clamp(scene.radius, 150., 3800.);
    N = clamp(int(radius / 7.), 45, 236);
    spacing = 2 * radius / N;
    samples.resize((N + 1) * (N + 1));
    auto pos = [&](int i, int j) { return P(-radius + spacing * i, -radius + spacing * j); };
    for (int j = 0; j <= N; ++j)
        for (int i = 0; i <= N; ++i) {
            Ground value = scene.sample ? scene.sample(pos(i, j)) : Ground{};
            if (!std::isfinite(value.height))
                value.height = 0;
            cell(i, j) = value;
        }
    // Smooth DSM canopy and rooftop returns without flattening the regional slope.
    for (int k = 0; k < 2; k++) {
        vector<Ground> next = samples;
        for (int j = 1; j < N; ++j)
            for (int i = 1; i < N; ++i) {
                if (cell(i, j).cover == 80)
                    continue;
                double sum = 0;
                for (int y = -1; y <= 1; ++y)
                    for (int x = -1; x <= 1; ++x)
                        sum += cell(i + x, j + y).height * (x == 0 ? 2 : 1) * (y == 0 ? 2 : 1);
                next[j * (N + 1) + i].height = sum / 16;
            }
        samples.swap(next);
    }
    mesh.reserve(210000);
    auto grid = [&](int i, int j) {
        auto p = pos(i, j);
        return Vertex{xyz(p, cell(i, j).height), float(p.x()), float(p.y())};
    };
    for (int sy = 0; sy < N; sy += 8)
        for (int sx = 0; sx < N; sx += 8) {
            int start = int(mesh.size());
            for (int j = sy; j < std::min(N, sy + 8); ++j)
                for (int i = sx; i < std::min(N, sx + 8); ++i) {
                    auto code = cell(i, j).cover;
                    V c = grass(code) * .45f +
                          (grass(cell(i + 1, j).cover) + grass(cell(i, j + 1).cover)) * .20f +
                          grass(cell(i + 1, j + 1).cover) * .15f;
                    quad(grid(i, j), grid(i + 1, j), grid(i + 1, j + 1), grid(i, j + 1),
                         {c, code == 80 ? Water : Soil, code});
                }
            closeGroup(start);
        }
    QImage occupied(1024, 1024, QImage::Format_RGB32);
    occupied.fill(Qt::black);
    QPainter mask(&occupied);
    mask.translate(512, 512);
    mask.scale(512. / radius, 512. / radius);
    for (const auto &road : scene.roads) {
        if (mesh.size() > 650000)
            break;
        int start = int(mesh.size());
        street(road);
        closeGroup(start);
        mask.setPen(QPen(Qt::white, road.width + 3.));
        mask.drawPolyline(road.line);
    }
    mask.setPen(QPen(Qt::white, 4.));
    mask.setBrush(Qt::white);
    vector<const Building *> sorted;
    for (const auto &building : scene.buildings)
        sorted.push_back(&building);
    std::sort(sorted.begin(), sorted.end(), [](auto a, auto b) {
        return norm(a->foot.boundingRect().center()) < norm(b->foot.boundingRect().center());
    });
    size_t accepted = 0;
    for (auto b : sorted) {
        if (mesh.size() > 1270000)
            break;
        auto vertices = b->foot.size();
        for (const auto &ring : b->holes)
            vertices += ring.size();
        if (vertices > 2500 || b->foot.size() < 3)
            continue;
        int start = int(mesh.size());
        building(*b);
        closeGroup(start);
        mask.drawPolygon(b->foot);
        sorted[accepted++] = b;
    }
    sorted.resize(accepted);
    mask.end();
    // Model roadside planting only in unoccupied urban verges, away from mapped footprints.
    // These are illustrative street trees, not a surveyed tree inventory.
    int roadside = 0;
    for (const auto &road : scene.roads) {
        if (road.rail || road.width < 4.2 || road.line.size() < 2)
            continue;
        float remainder = 9.f;
        for (int i = 1; i < road.line.size(); ++i) {
            P a = road.line[i - 1], b = road.line[i];
            double length = norm(b - a);
            if (length < .1 || length > radius * 5)
                continue;
            P forward = (b - a) / length, side(-forward.y(), forward.x());
            while (remainder < length) {
                P middle = a + forward * remainder;
                remainder += 22.f;
                if (std::abs(middle.x()) > radius - 24 || std::abs(middle.y()) > radius - 24 ||
                    roadside > 2700)
                    continue;
                for (int sign : {-1, 1}) {
                    P at = middle + side * (sign * (road.width * .5 + 4.0));
                    int x = int((at.x() / radius + 1) * 512), y = int((at.y() / radius + 1) * 512);
                    unsigned seed = mix(unsigned(x) * 7193u + unsigned(y) * 9277u);
                    if (x < 0 || x >= 1024 || y < 0 || y >= 1024 || seed % 4 == 0 ||
                        qRed(occupied.pixel(x, y)))
                        continue;
                    if (cell(x * N / 1024, y * N / 1024).cover != 50)
                        continue;
                    int start = int(mesh.size());
                    tree(at, seed - seed % 70 + seed % 26);
                    closeGroup(start);
                    ++roadside;
                }
            }
            remainder -= length;
        }
    }
    // A conservative roof height lookup lifts the eye out of nearby buildings.
    tallest = QImage(1024, 1024, QImage::Format_RGB32);
    tallest.fill(Qt::black);
    QPainter tops(&tallest);
    tops.translate(512, 512);
    tops.scale(512. / radius, 512. / radius);
    tops.setPen(Qt::NoPen);
    std::sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return a->levels < b->levels; });
    for (auto b : sorted) {
        QPainterPath outline;
        outline.addPolygon(b->foot);
        for (auto &ring : b->holes)
            outline.addPolygon(ring);
        tops.fillPath(outline, QColor(clamp(b->levels, 1, 100), 0, 0));
    }
    tops.end();
    // Two perpendicular box filters estimate contact shade beside walls.
    ambient.assign(1024 * 1024, 0);
    vector<quint8> diffuse(1024 * 1024, 0);
    for (int y = 0; y < 1024; ++y) {
        int sum = 0;
        for (int x = -4; x < 1024; ++x) {
            if (x + 4 < 1024)
                sum += std::min(5, qRed(tallest.pixel(x + 4, y)));
            if (x >= 5)
                sum -= std::min(5, qRed(tallest.pixel(x - 5, y)));
            if (x >= 0)
                diffuse[y * 1024 + x] = quint8(sum);
        }
    }
    for (int x = 0; x < 1024; ++x) {
        int sum = 0;
        for (int y = -4; y < 1024; ++y) {
            if (y + 4 < 1024)
                sum += diffuse[(y + 4) * 1024 + x];
            if (y >= 5)
                sum -= diffuse[(y - 5) * 1024 + x];
            if (y >= 0)
                ambient[y * 1024 + x] = quint8(std::min(255, sum));
        }
    }
    int trees = 0;
    const int steps = clamp(int(radius / 7), 35, 175);
    for (int j = 0; j < steps; ++j)
        for (int i = 0; i < steps; i++) {
            unsigned seed = mix(unsigned(j * steps + i));
            double x = (i + (seed % 511) / 511.) / steps, y = (j + ((seed >> 9) % 511) / 511.) / steps;
            int type = cell(int(x * N), int(y * N)).cover;
            if (type != 10 && !(type == 30 && seed % 19 == 0))
                continue;
            if (qRed(occupied.pixel(int(x * 1024), int(y * 1024))) != 0)
                continue;
            P at((2 * x - 1) * radius, (2 * y - 1) * radius);
            if (trees > 11000)
                continue;
            int start = int(mesh.size());
            tree(at, seed);
            closeGroup(start);
            ++trees;
        }
    unsigned vehicleSeed = 1;
    for (const auto &v : scene.vehicles) {
        if (std::abs(v.centre.x()) > radius || std::abs(v.centre.y()) > radius)
            continue;
        int start = int(mesh.size());
        vehicle(v, vehicleSeed++);
        closeGroup(start);
    }
    buildShadows();
}

namespace {
struct Screen {
    float x, y;
    V texture, shadow;
};
template <class F>
void raster(const Screen &a, const Screen &b, const Screen &c, int width, int height, F pixel) {
    float x0 = std::min({a.x, b.x, c.x}), x1 = std::max({a.x, b.x, c.x});
    float y0 = std::min({a.y, b.y, c.y}), y1 = std::max({a.y, b.y, c.y});
    if (x1 < 0 || y1 < 0 || x0 >= width || y0 >= height)
        return;
    float dx = b.x - a.x, dy = b.y - a.y, ex = c.x - a.x, ey = c.y - a.y;
    float det = dx * ey - dy * ex;
    if (std::abs(det) < .01f)
        return;
    int l = std::max(0, int(x0)), r = std::min(width - 1, int(x1));
    int t = std::max(0, int(y0)), bottom = std::min(height - 1, int(y1));
    float bu = ey / det, bv = -ex / det, cu = -dy / det, cv = dx / det;
    V ab = b.texture - a.texture, ac = c.texture - a.texture;
    V db = b.shadow - a.shadow, dc = c.shadow - a.shadow;
    for (int y = t; y <= bottom; y++) {
        float bx = bu * (l + .5f - a.x) + bv * (y + .5f - a.y),
              cx = cu * (l + .5f - a.x) + cv * (y + .5f - a.y);
        for (int x = l; x <= r; x++, bx += bu, cx += cu) {
            if (bx < -.00001f || cx < -.00001f || bx + cx > 1.00001f)
                continue;
            pixel(y * width + x, a.texture + ab * bx + ac * cx, a.shadow + db * bx + dc * cx);
        }
    }
}
} // namespace
void Renderer::Impl::buildShadows() {
    originZ = float(ground({0, 0}));
    shadowPx = (shadowN - 1) / (float(2 * radius) + 512.f);
    shadow.resize(shadowN * shadowN, -1.e6f);
    auto project = [&](Vertex v) {
        V q = solar(v.p - V{0, 0, originZ});
        return Screen{q.x * shadowPx + shadowN * .5f, q.y * shadowPx + shadowN * .5f, {0, 0, q.z}, {}};
    };
    for (const auto &f : mesh) {
        if (f.mat.type == Soil || f.mat.type == Water || f.mat.type == Street || f.mat.type == Track)
            continue;
        raster(project(f.a), project(f.b), project(f.c), shadowN, shadowN,
               [&](int idx, V attr, V) { shadow[idx] = std::max(shadow[idx], attr.z); });
    }
}
V Renderer::Impl::eyeAt(Camera camera) const {
    float yaw = float(camera.yaw * rad), pitch = float(camera.pitch * rad);
    V forward = V{std::sin(yaw), std::cos(yaw), 0} * std::cos(pitch) + V{0, 0, -std::sin(pitch)};
    V eye = xyz(camera.target, ground(camera.target) + camera.height) - forward * float(camera.distance);
    int ix = int((eye.x / radius + 1) * 512), iy = int((eye.y / radius + 1) * 512);
    int floors = (ix < 0 || ix >= 1024 || iy < 0 || iy >= 1024) ? 0 : qRed(tallest.pixel(ix, iy));
    eye.z = std::max(eye.z, float(ground({eye.x, eye.y})) + floors * 3.15f + 2.f);
    return eye;
}
QImage Renderer::Impl::render(QSize size, Camera camera) const {
    const int w = size.width(), h = size.height();
    if (w <= 0 || h <= 0)
        return {};
    QImage image(size, QImage::Format_RGB32);
    QRgb *destination = reinterpret_cast<QRgb *>(image.bits());
    vector<float> depth(w * h, 0.f);
    float yaw = float(camera.yaw * rad), pitch = float(camera.pitch * rad);
    V ahead = {std::sin(yaw), std::cos(yaw), 0}, right = {ahead.y, -ahead.x, 0};
    V forward = ahead * std::cos(pitch) + V{0, 0, -std::sin(pitch)};
    V up = ahead * std::sin(pitch) + V{0, 0, std::cos(pitch)};
    V eye = eyeAt(camera);
    float focal = h * .94f;
    const V horizon = {199, 219, 229};
    for (int j = 0; j < h; ++j) {
        float elevation = (h * .5f - j) / focal;
        float t = std::sqrt(sat((forward.z + up.z * elevation) * 1.25f));
        V sky = blend(horizon, {75, 150, 206}, t);
        std::fill_n(destination + j * w, w, rgb(sky));
    }
    auto project = [&](Vertex v) {
        V pos = v.p - eye;
        float d = std::max(.9f, dot(pos, forward));
        float inv = 1 / d;
        return Screen{w * .5f + dot(pos, right) * focal * inv,
                      h * .5f - dot(pos, up) * focal * inv,
                      {v.u * inv, v.v * inv, inv},
                      solar(v.p - V{0, 0, originZ}) * inv};
    };
    // Sort broad groups front to back so nearby walls reject hidden shading work.
    vector<std::pair<float, int>> order;
    float fx = .5f * w / focal, fy = .5f * h / focal;
    for (int i = 0; i < int(groups.size()); i++) {
        const auto &g = groups[i];
        auto pos = g.centre - eye;
        float z = dot(pos, forward);
        if (z + g.radius < 1 || std::abs(dot(pos, right)) > fx * z + g.radius * (fx + 1) ||
            std::abs(dot(pos, up)) > fy * z + g.radius * (fy + 1))
            continue;
        order.emplace_back(z, i);
    }
    std::sort(order.begin(), order.end());
    for (auto [distance, id] : order) {
        const auto &g = groups[id];
        for (int i = g.start; i < g.end; ++i) {
            const auto &t = mesh[i];
            auto rawNormal = cross(t.b.p - t.a.p, t.c.p - t.a.p);
            if (t.mat.type != Crown && t.mat.type != Plain && dot(rawNormal, eye - t.a.p) < 0)
                continue;
            auto normal = unit(rawNormal);
            float light = sat(dot(normal, sun));
            V lit = blend({.58f, .64f, .72f}, {1.17f, 1.135f, 1.075f}, light);
            auto draw = [&](Vertex a, Vertex b, Vertex c) {
                raster(project(a), project(b), project(c), w, h, [&](int idx, V texture, V projected) {
                    if (texture.z <= depth[idx])
                        return;
                    depth[idx] = texture.z;
                    float d = 1 / texture.z;
                    V sunPt = projected * d;
                    float sx = sunPt.x * shadowPx + shadowN * .5f - .5f,
                          sy = sunPt.y * shadowPx + shadowN * .5f - .5f;
                    int x = int(sx), y = int(sy);
                    float blockage = 0;
                    if (light > 0 && x >= 0 && y >= 0 && x + 1 < shadowN && y + 1 < shadowN) {
                        float bias = (.7f + 1.4f * (1 - light)) / shadowPx;
                        auto hit = [&](int k) { return shadow[k] > sunPt.z + bias ? 1.f : 0.f; };
                        int j = y * shadowN + x;
                        float u = sat(sx - x), v = sat(sy - y);
                        blockage = (1 - v) * ((1 - u) * hit(j) + u * hit(j + 1)) +
                                   v * ((1 - u) * hit(j + shadowN) + u * hit(j + shadowN + 1));
                    }
                    float detailDepth = d * 790.f / h;
                    V color = surface(t.mat, texture.x * d, texture.y * d, detailDepth, light);
                    if (t.mat.type == Wall) {
                        float mip = sat((detailDepth - 220) / 620);
                        color = blend(color, t.mat.tint * (t.mat.style == 4 ? .85f : .87f), mip);
                    }
                    V illumination = blend(lit, {.57f, .635f, .70f}, blockage);
                    V rgbValue = {color.x * illumination.x, color.y * illumination.y,
                                  color.z * illumination.z};
                    float atmospheric = sat((d - 35.f) / float(radius * 1.65));
                    auto pos = sunPt + V{sunPt.z * (sun.x / sun.z), sunPt.z * (sun.y / sun.z), 0};
                    if (t.mat.type == Soil || t.mat.type == Street || t.mat.type == Track) {
                        int ax = int((pos.x / radius + 1) * 512), ay = int((pos.y / radius + 1) * 512);
                        if (ax >= 0 && ax < 1024 && ay >= 0 && ay < 1024)
                            rgbValue = rgbValue * (1.f - .001f * ambient[ay * 1024 + ax]);
                    }
                    if (t.mat.type == Wall && t.mat.style == 4) {
                        float reflection = sat(-dot(normal, forward));
                        rgbValue = blend(rgbValue, horizon, .27f * (1.f - reflection) * (1.f - reflection));
                    }
                    float boundary =
                        sat((std::max(std::abs(pos.x), std::abs(pos.y)) / float(radius) - .67f) * 3.04f);
                    float mist = std::max(atmospheric * .47f, boundary * boundary * (3 - 2 * boundary));
                    destination[idx] = rgb(blend(rgbValue, horizon, mist));
                });
            };
            Vertex input[] = {t.a, t.b, t.c};
            float z[] = {dot(t.a.p - eye, forward), dot(t.b.p - eye, forward), dot(t.c.p - eye, forward)};
            if (z[0] >= 1 && z[1] >= 1 && z[2] >= 1) {
                draw(t.a, t.b, t.c);
                continue;
            }
            if (z[0] < 1 && z[1] < 1 && z[2] < 1)
                continue;
            Vertex clipped[4];
            int count = 0;
            for (int j = 0; j < 3; j++) {
                int k = (j + 1) % 3;
                if (z[j] >= 1)
                    clipped[count++] = input[j];
                if ((z[j] >= 1) != (z[k] >= 1))
                    clipped[count++] = input[j].between(input[k], (1 - z[j]) / (z[k] - z[j]));
            }
            if (count >= 3)
                draw(clipped[0], clipped[1], clipped[2]);
            if (count == 4)
                draw(clipped[0], clipped[2], clipped[3]);
        }
    }
    return image;
}
Renderer::Renderer(Scene scene) : data(std::make_unique<Impl>(scene)) {}
Renderer::~Renderer() = default;
QImage Renderer::render(QSize s, Camera c) const {
    return data->render(s, c);
}
double Renderer::eyeHeight(Camera c) const {
    return data->eyeAt(c).z;
}
double Renderer::elevation(P p) const {
    return data->ground(p);
}
double Renderer::radius() const {
    return data->radius;
}
qsizetype Renderer::triangles() const {
    return qsizetype(data->mesh.size());
}
namespace {
const QStringList controls = {"−", "+", "↶", "↷", "↑", "↓", "Home", "?", "Back", "Pan"};
QRectF controlRect(int id, int width, int height) {
    double span = std::min(57., (width - 20.) / controls.size());
    return QRectF(width * .5 + (id - controls.size() * .5) * span + 1, height - 51, span - 2, 37);
}
} // namespace
Flyover::Flyover(Scene scene, QWidget *parent)
    : QDialog(parent), name(scene.name), renderer(std::move(scene)) {
    setWindowTitle("Wisła  /  Flyover");
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    if (parent) {
        resize(parent->size());
        move(parent->mapToGlobal(QPoint(0, 0)));
    } else
        resize(1280, 780);
    settle.setSingleShot(true);
    connect(&settle, &QTimer::timeout, this, [this] {
        if (!dragging)
            update();
    });
    view.distance = std::min(315., renderer.radius() * .56);
}
void Flyover::redraw() {
    view.distance = clamp(view.distance, 18., renderer.radius() * .92);
    view.pitch = clamp(view.pitch, 3., 86.);
    view.yaw = std::remainder(view.yaw, 360.);
    view.height = clamp(view.height, 0., 250.);
    auto edge = std::min(renderer.radius() * .58,
                         renderer.radius() * .96 - view.distance * std::cos(view.pitch * rad));
    view.target.setX(clamp(view.target.x(), -edge, edge));
    view.target.setY(clamp(view.target.y(), -edge, edge));
    frame = {};
    if (!dragging)
        settle.start(150);
    update();
}
void Flyover::moveTarget(double right, double forward) {
    double a = view.yaw * rad;
    view.target += P(std::cos(a), -std::sin(a)) * right + P(std::sin(a), std::cos(a)) * forward;
}
void Flyover::action(int id) {
    switch (id) {
    case 0:
        view.distance *= 1.24;
        break;
    case 1:
        view.distance /= 1.24;
        break;
    case 2:
        view.yaw -= 16;
        break;
    case 3:
        view.yaw += 16;
        break;
    case 4:
        view.height += 8;
        break;
    case 5:
        view.height -= 8;
        break;
    case 6:
        view = {};
        view.distance = std::min(315., renderer.radius() * .56);
        break;
    case 7:
        showHelp = !showHelp;
        update();
        return;
    case 8:
        accept();
        return;
    case 9:
        panMode = !panMode;
        update();
        return;
    }
    redraw();
}
void Flyover::paintEvent(QPaintEvent *) {
    QPainter p(this);
    bool quick = dragging || settle.isActive();
    int target = quick ? 680 : 1990;
    const auto full = (size() * 1.5).boundedTo(QSize(2990, 1990));
    auto s = size().scaled(QSize(target, quick ? 430 : 1290).boundedTo(full), Qt::KeepAspectRatio);
    if (frame.isNull() || frame.size() != s)
        frame = renderer.render(s, view);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(rect(), frame);
    p.setRenderHint(QPainter::Antialiasing);
    QFont f("Noto Sans");
    f.setPixelSize(13);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    QColor ink("#112534"), mint("#aaead0");
    auto badge = [&](QRectF r, QString label, bool active) {
        p.setPen(Qt::NoPen);
        p.setBrush(active ? mint : ink);
        p.drawRoundedRect(r, 8, 8);
        p.setPen(active ? ink : mint);
        p.drawText(r, Qt::AlignCenter, p.fontMetrics().elidedText(label, Qt::ElideRight, int(r.width() - 6)));
    };
    double left = std::min(335., width() * .46);
    badge({14, 14, left, 37}, "WISŁA    /    " + name + "    /    FLYOVER", false);
    auto h = renderer.eyeHeight(view);
    auto altitude = QString("%1 m ASL   ·   %2° pitch   ·   %3° bearing")
                        .arg(qRound(h))
                        .arg(qRound(view.pitch))
                        .arg(qRound(view.yaw + 360) % 360);
    double span = std::min(355., width() - left - 42.);
    if (span > 80)
        badge({width() - span - 14., 14, span, 37}, altitude, false);
    for (int id = 0; id < controls.size(); id++)
        badge(controlRect(id, width(), height()), controls[id], id == 8 || (id == 9 && panMode));
    if (showHelp) {
        QRectF box(14, 60, std::min(382., width() - 28.), 164);
        p.setBrush(ink);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(box, 10, 10);
        p.setPen(Qt::white);
        p.drawText(box.adjusted(16, 12, -16, -12), Qt::AlignLeft | Qt::TextWordWrap,
                   "Drag to orbit. Right-drag or Shift-drag to pan. Scroll to zoom. Double-click to move "
                   "closer.\n\nW A S D   Move   ·   Arrows   Orbit\nQ / E   Height   ·   Home   Reset\nEsc   "
                   "Return to map");
    }
}
void Flyover::keyPressEvent(QKeyEvent *e) {
    int key = e->key();
    auto step = view.distance * ((e->modifiers() & Qt::ShiftModifier) ? .22 : .07);
    switch (key) {
    case Qt::Key_A:
        moveTarget(-step, 0);
        break;
    case Qt::Key_D:
        moveTarget(step, 0);
        break;
    case Qt::Key_W:
        moveTarget(0, step);
        break;
    case Qt::Key_S:
        moveTarget(0, -step);
        break;
    case Qt::Key_Left:
        view.yaw -= 5;
        break;
    case Qt::Key_Right:
        view.yaw += 5;
        break;
    case Qt::Key_Up:
        view.pitch += 4;
        break;
    case Qt::Key_Down:
        view.pitch -= 4;
        break;
    case Qt::Key_Q:
        view.height -= 5;
        break;
    case Qt::Key_E:
        view.height += 5;
        break;
    case Qt::Key_Home:
        action(6);
        return;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        action(1);
        return;
    case Qt::Key_Minus:
        action(0);
        return;
    case Qt::Key_F1:
    case Qt::Key_Question:
        action(7);
        return;
    case Qt::Key_Escape:
    case Qt::Key_F:
        accept();
        return;
    default:
        QDialog::keyPressEvent(e);
        return;
    }
    redraw();
}
void Flyover::mousePressEvent(QMouseEvent *e) {
    for (int id = 0; id < controls.size(); id++)
        if (controlRect(id, width(), height()).contains(e->position())) {
            action(id);
            return;
        }
    dragging = true;
    pan = panMode || e->button() != Qt::LeftButton || bool(e->modifiers() & Qt::ShiftModifier);
    last = e->position();
}
void Flyover::mouseMoveEvent(QMouseEvent *e) {
    if (!dragging)
        return;
    auto delta = e->position() - last;
    last = e->position();
    if (pan)
        moveTarget(-delta.x() * view.distance / height(), delta.y() * view.distance / height());
    else {
        view.yaw -= delta.x() * .30;
        view.pitch += delta.y() * .22;
    }
    redraw();
}
void Flyover::mouseReleaseEvent(QMouseEvent *) {
    if (dragging) {
        dragging = false;
        redraw();
    }
}
void Flyover::mouseDoubleClickEvent(QMouseEvent *e) {
    if (e->position().y() > height() - 60)
        return;
    auto delta = e->position() - QPointF(width() / 2., height() / 2.);
    double f = height() * .94, up = -delta.y() / f;
    double sin = std::sin(view.pitch * rad), cos = std::cos(view.pitch * rad);
    double d = std::min(view.distance * 3., view.distance * sin / std::max(.03, sin - up * cos));
    moveTarget(delta.x() / f * d, (cos + sin * up) * d - cos * view.distance);
    action(1);
}
void Flyover::wheelEvent(QWheelEvent *e) {
    view.distance *= std::pow(.84, e->angleDelta().y() / 120.);
    redraw();
}
} // namespace flyover
