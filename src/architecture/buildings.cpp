#include "buildings.hpp"
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>

namespace architecture {
namespace {
using P = QPointF;
using Line = QPolygonF;
using R = QRectF;
using C = QColor;
using std::clamp;
using std::vector;

quint32 hash(quint32 s) {
    s ^= s >> 16;
    s *= 0x7feb352du;
    s ^= s >> 15;
    s *= 0x846ca68bu;
    return s ^ (s >> 16);
}
C lit(C c, double factor) {
    return C(clamp(int(c.red() * factor), 0, 255), clamp(int(c.green() * factor), 0, 255),
             clamp(int(c.blue() * factor), 0, 255));
}
C color(int style, unsigned seed) {
    static constexpr unsigned walls[6][4] = {
        {0xf6d399, 0xe9a890, 0xebdebf, 0xc0cfb6}, {0xf6f2e7, 0xf2e5d3, 0xe0e0d6, 0xfaf5e9},
        {0xb7b5a8, 0xc4bfb4, 0xbfb9ab, 0xa8acaa}, {0xdad7ca, 0xd7d3c7, 0xe2ded4, 0xd1d3cb},
        {0x779fae, 0x6792a2, 0x849ca6, 0x758e97}, {0xe5dfcf, 0xe2e1d9, 0xf4eee2, 0xd9d3c7}};
    return C::fromRgb(walls[style][seed % 4]);
}
int ringSize(const Line &line) {
    return int(line.size()) - (line.size() >= 2 && line.first() == line.last());
}
double winding(const Line &line) {
    double total = 0;
    int n = ringSize(line);
    for (int j = 1; j + 1 < n; j++) {
        auto a = line[j] - line[0], b = line[j + 1] - line[0];
        total += a.x() * b.y() - a.y() * b.x();
    }
    return total;
}
struct Facade {
    P left, right;
    bool court;
    double yAt(double x) const {
        return left.y() + (right.y() - left.y()) * (x - left.x()) / (right.x() - left.x());
    }
};
void collect(vector<Facade> &faces, const Line &line, bool court) {
    bool reverse = (winding(line) > 0) != court;
    int n = ringSize(line);
    for (int j = 0; j < n; j++) {
        P a = line[j], b = line[(j + 1) % n];
        if (reverse)
            std::swap(a, b);
        if (b.x() - a.x() > .04)
            faces.push_back({a, b, court});
    }
}
// Visible wall edges cannot cross on a simple footprint. Only overlapping
// spans constrain paint order. Sort those pairs at their shared abscissa.
void order(vector<Facade> &faces) {
    if (faces.size() < 2)
        return;
    if (faces.size() > 64) {
        std::stable_sort(faces.begin(), faces.end(), [](auto &a, auto &b) {
            return a.left.y() + a.right.y() < b.left.y() + b.right.y();
        });
        return;
    }
    std::array<quint64, 64> deps{};
    for (unsigned i = 0; i < faces.size(); i++)
        for (unsigned j = 0; j < i; j++) {
            auto &a = faces[i], &b = faces[j];
            double l = std::max(a.left.x(), b.left.x()), r = std::min(a.right.x(), b.right.x());
            if (l >= r)
                continue;
            double x = (l + r) / 2;
            if (a.yAt(x) > b.yAt(x))
                deps[i] |= quint64(1) << j;
            else
                deps[j] |= quint64(1) << i;
        }
    vector<Facade> sorted;
    sorted.reserve(faces.size());
    quint64 done = 0;
    while (sorted.size() < faces.size()) {
        size_t last = sorted.size();
        for (unsigned i = 0; i < faces.size(); i++) {
            auto mask = quint64(1) << i;
            if (!(mask & done) && !(deps[i] & ~done)) {
                sorted.push_back(faces[i]);
                done |= mask;
            }
        }
        if (last == sorted.size())
            return;
    }
    faces.swap(sorted);
}

// A small atlas per render thread prevents per-window draw calls at medium zoom.
// One 8 × 8 texel tile represents a single bay on one storey.
const QBrush &facadeTexture(unsigned seed, int style, double light) {
    static thread_local std::array<QBrush, 6 * 4 * 12> textures;
    int shade = clamp(int(light * 12 + .5) - 4, 0, 11);
    int variant = seed % 4;
    auto &brush = textures[(style * 4 + variant) * 12 + shade];
    if (brush.style() != Qt::NoBrush)
        return brush;
    const double balance = (shade + 4) / 12.;
    auto base = lit(color(style, seed), balance);
    auto dark = lit(base, .60);
    auto trim = lit(base, 1.12);
    QImage tile(64, 32, QImage::Format_RGB32);
    tile.fill(base);
    QPainter q(&tile);
    for (int col = 0; col < 8; col++)
        for (int row = 0; row < 4; row++) {
            int x = col * 8, y = row * 8;
            C glint = lit(C(78, 100, 115), balance * (.75 + (hash(col + row * 8 + variant) % 6) * .08));
            if (style == 0) {
                q.fillRect(x, y, 8, 1, trim);
                q.fillRect(x + 2, y + 2, 4, 5, trim);
                q.fillRect(x + 3, y + 2, 2, 4, glint);
            } else if (style == 1) {
                q.fillRect(x, y + 1, 8, 5, dark);
                q.fillRect(x + 1, y + 2, 7, 4, glint);
            } else if (style == 2) {
                q.fillRect(x + 2, y, 6, 6, dark);
                q.fillRect(x + 3, y + 2, 5, 3, glint);
                q.fillRect(x, y + 6, 8, 1, trim);
            } else if (style == 3) {
                if (col % 4 == 0)
                    q.fillRect(x, y, 8, 8, lit(C(187, 151, 117), balance));
                q.fillRect(x, y, 8, 1, lit(base, .85));
                q.fillRect(x + 2, y + 2, 4, 4, glint);
            } else if (style == 4) {
                q.fillRect(x, y, 8, 8, dark);
                q.fillRect(x + 1, y + 1, 7, 5, lit(base, 1.22 - .044 * row));
            } else {
                q.fillRect(x + 1, y + 1, 6, 6, glint);
                if (col % 3 != 2) {
                    q.fillRect(x, y + 5, 8, 2, dark);
                    q.fillRect(x, y + 7, 8, 1, trim);
                }
            }
        }
    q.end();
    brush = QBrush(tile);
    brush.setTransform(QTransform::fromScale(.125, .125));
    return brush;
}

void face(QPainter &p, const Facade &f, int floors, int style, double lift, double scale, bool lite,
          quint32 seed) {
    const P delta = f.right - f.left, top(0, -lift);
    const double tilt = clamp(1. - lift * scale / (3.15 * 1.6 * floors), .55, 1.);
    double length = std::hypot(delta.x(), delta.y() / tilt);
    double facing = delta.y() / tilt / length;
    const double intensity = (.84 + .23 * facing) * (f.court ? .81 : 1.);
    C base = lit(color(style, seed), intensity);
    const double h = lift / floors, w = delta.x();
    int bays = clamp(int(std::round(length * scale /
                                    (style == 4   ? 1.95
                                     : style == 2 ? 4.7
                                     : style == 3 ? 3.7
                                                  : 3.25))),
                     1, 96);
    if (w < 2.5 || h < 1.25 || lite) {
        p.setBrush(base);
        p.setPen(Qt::NoPen);
        p.drawConvexPolygon(Line{f.left, f.right, f.right + top, f.left + top});
        return;
    }
    p.save();
    // Coordinates within a facade are window bays and storeys from the eaves.
    p.setTransform(QTransform(delta.x() / bays, delta.y() / bays, 0, h, f.left.x(), f.left.y() - lift), true);
    auto fill = [&](double x, double y, double dx, double dy, const QBrush &brush) {
        p.fillRect(R(x, y, dx, dy), brush);
    };
    if (scale > .25 || w / bays < 5) {
        if (w / bays < 2.1 || h < 1.61 || w < 4.2)
            fill(0, 0, bays, floors, lit(base, .88));
        else {
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            fill(0, 0, bays, floors, facadeTexture(seed, style, intensity));
        }
        p.restore();
        return;
    }
    C recess = lit(base, .46), glass = lit(C("#496070"), intensity), trim = lit(base, 1.14);
    fill(-.22 * bays / w, -.2 / h, bays + .44 * bays / w, floors + .35 / h, base);
    const bool fine = h > 6 && w / bays > 7;
    const C charcoal = lit(C("#413f3d"), intensity);
    const C accents[] = {C("#adb6a1"), C("#d9aa70"), C("#a5c6cb"), C("#c28066")};
    if (style == 4) {
        QLinearGradient reflection(0, 0, bays * .65, floors * .76);
        reflection.setColorAt(0, base.lighter(153));
        reflection.setColorAt(.32, base.lighter(116));
        reflection.setColorAt(.34, base.lighter(132));
        reflection.setColorAt(.67, base);
        reflection.setColorAt(.68, base.darker(110));
        reflection.setColorAt(1, glass);
        fill(0, 0, bays, floors, reflection);
        for (int i = 1; i < bays; i++)
            fill(i - .049, 0, .098, floors, C(20, 41, 57, 163));
        for (int j = 0; j < floors; j++) {
            fill(0, j + .8, bays, .2, C(21, 46, 57, 165));
            fill(0, j, bays, .055, C(208, 236, 250, 184));
            if (fine)
                for (int i = 0; i < bays; ++i)
                    if (hash(seed + 71 * j + i) % 15 == 3)
                        fill(i + .13, j + .05, .74, .72, C(237, 246, 244, 67));
        }
        fill(0, 0, .07, floors, C("#c3d6d5"));
    } else {
        if (style == 3) {
            for (int i = 0; i < bays; i++) {
                if ((i + seed) % 5 == 0)
                    fill(i, 0, 1, floors, lit(accents[(seed >> 4) % 4], intensity));
                fill(i, 0, .036, floors, base.darker(128));
            }
        }
        if (style == 5)
            fill(0, floors - 1, bays, 1, charcoal);
        for (int j = 0; j < floors; j++) {
            bool ground = j == floors - 1;
            switch (style) {
            case 0:
                if (ground)
                    fill(0, j, bays, 1, base.darker(110));
                fill(0, j, bays, .10, base.darker(118));
                fill(0, j, bays, .052, trim);
                break;
            case 1:
                fill(.09, j + .17, bays - .18, .54, recess);
                break;
            case 2:
                fill(0, j + .055, bays, .70, recess);
                fill(0, j + .79, bays, .055, trim);
                break;
            case 3:
                fill(0, j, bays, .045, base.darker(122));
                break;
            default:
                break;
            }
            for (int i = 0; i < bays; ++i) {
                auto v = hash(seed + quint32(j) * 73 + i);
                const double x = i, y = j;
                bool lobby = ground && i == bays / 2 && bays >= 3;
                bool balcony = !ground && (style == 5 ? i % 3 != 1 : style == 3 && (i + seed) % 4 == 2);
                if (style == 2) {
                    fill(x, y, .19, 1, base);
                    fill(x + .19, y, .12, .76, base.darker(161));
                    if (fine)
                        fill(x + .166, y, .03, 1, trim);
                }
                if (balcony)
                    fill(x + .02, y + .035, .96, .93, recess);
                double off = style == 2 ? .35 : style == 1 ? .11 : style == 0 ? .33 : style == 5 ? .185 : .23;
                double n = style == 2 ? .56 : 1. - 2 * off;
                double start = style == 0 ? .22 : style == 1 ? .245 : .18;
                double height = lobby ? 1 - start : style == 5 ? .69 : style == 0 ? .60 : .48;
                const P a(x + off, y + start);
                if (fine && (style == 0 || style == 3 || style == 5))
                    fill(a.x() - .045, a.y() - .05, n + .09, height + .085, style == 5 ? charcoal : trim);
                auto glazing = (v % 29 == 0 && style != 2) ? lit(C("#e0c797"), intensity)
                                                           : lit(glass, .80 + (v % 9) * .053);
                fill(a.x(), a.y(), n, height, glazing);
                if (fine) {
                    fill(a.x(), a.y(), n, .09, C(17, 24, 33, 96));
                    fill(a.x() + n * .46, a.y(), .036, height, style == 2 ? recess : trim);
                    if (style == 0) {
                        fill(a.x(), a.y() + .18, n, .035, trim);
                        fill(a.x() - .085, y + .83, n + .17, .075, trim);
                    }
                    if (style == 1 || style == 3)
                        fill(a.x() + n * .76, a.y(), .03, height, trim);
                }
                if (balcony) {
                    fill(x + .025, y + .62, .95, .31, style == 5 ? C(114, 155, 163, 196) : base.darker(115));
                    fill(x + .025, y + .59, .95, .062, trim);
                    fill(x, y + .91, 1, .09, style == 5 ? trim : base);
                    if (fine)
                        for (double rail : {.18, .5, .82})
                            fill(x + rail, y + .62, .025, .29, charcoal);
                }
                if (lobby)
                    fill(x + .08, y + .105, .84, .098, style == 0 ? C("#5b7560") : charcoal);
            }
        }
    }
    fill(0, 0, bays, .095, C(22, 25, 30, 77));
    fill(0, floors - .076, bays, .076, C(23, 26, 28, 119));
    p.restore();
}

void roofDetails(QPainter &p, const Line &roof, const QPainterPath &area, int style, quint32 seed,
                 double tilt, double scale, C cap) {
    double best = 0;
    P axis(1, 0);
    for (int i = 0; i < ringSize(roof); ++i) {
        auto edge = roof[(i + 1) % ringSize(roof)] - roof[i];
        edge.ry() /= tilt;
        auto d = std::hypot(edge.x(), edge.y());
        if (d > best) {
            best = d;
            axis = edge / d;
        }
    }
    if (best < 7)
        return;
    if (axis.x() < 0)
        axis = -axis;
    const P cross(-axis.y(), axis.x());
    double u0 = 1e12, u1 = -u0, v0 = u0, v1 = u1;
    for (P point : roof) {
        point.ry() /= tilt;
        double u = P::dotProduct(point, axis), v = P::dotProduct(point, cross);
        u0 = std::min(u0, u);
        u1 = std::max(u1, u);
        v0 = std::min(v0, v);
        v1 = std::max(v1, v);
    }
    const double w = u1 - u0, h = v1 - v0;
    if (w < 8 || h < 7)
        return;
    p.save();
    p.setClipPath(area, Qt::IntersectClip);
    auto origin = axis * u0 + cross * v0;
    p.setTransform(
        QTransform(axis.x(), axis.y() * tilt, cross.x(), cross.y() * tilt, origin.x(), origin.y() * tilt),
        true);
    p.setPen(Qt::NoPen);
    auto box = [&](double x, double y, double dx, double dy, C c) { p.fillRect(R(x, y, dx, dy), c); };
    const bool fine = scale < .28 && w > 16 && h > 13;
    const double unit = 1. / scale;
    if (style == 0) {
        double end = std::min(w * .33, h * .39);
        double ridge = h * .39;
        P left(end, ridge), right(w - end, ridge);
        auto facet = [&](Line line, C c) {
            p.setBrush(c);
            p.drawConvexPolygon(line);
        };
        facet({{0, 0}, {w, 0}, right, left}, cap.lighter(123));
        facet({{w, 0}, {w, h}, right}, cap.darker(147));
        facet({{0, 0}, left, {0, h}}, cap.lighter(109));
        facet({{0, h}, left, right, {w, h}}, cap.darker(115));
        if (fine) {
            for (double y = unit * .4; y < h; y += unit * .52)
                box(0, y, w, .10 * unit, C(76, 31, 20, 50));
            for (double x = end + unit; x < w - end - unit; x += 3.8 * unit) {
                box(x, ridge + .29 * h, 1.3 * unit, unit, C("#65473e"));
                box(x + .16 * unit, ridge + .29 * h, .94 * unit, .76 * unit, C("#55717d"));
                box(x - .2 * unit, ridge + .29 * h - .23 * unit, 1.7 * unit, .33 * unit, cap.lighter(123));
            }
            for (double x = end; x < w - end; x += 9 * unit) {
                box(x + .6 * unit, ridge, .98 * unit, 1.1 * unit, C(37, 32, 28, 116));
                box(x, ridge - unit, unit, 1.2 * unit, cap.darker(128));
                box(x, ridge - unit, unit, .5 * unit, C("#e6d3ac"));
            }
        }
        box(end, ridge - .13 * unit, w - 2 * end, .28 * unit, cap.lighter(135));
    } else {
        if (fine) {
            for (double x = 2 * unit; x < w; x += 3.1 * unit)
                box(x, 0, .10 * unit, h, C(18, 23, 26, 40));
            for (double y = 3 * unit; y < h; y += 5 * unit)
                box(0, y, w, .10 * unit, C(18, 23, 26, 27));
        }
        const double a = std::min(5.2 * unit, .29 * w), b = std::min(3.7 * unit, .28 * h);
        double x = w * .29 + (seed % 11) * .018 * w, y = h * .35;
        box(x + unit, y + unit * .68, a, b, cap.darker(142));
        box(x, y, a, b, cap.lighter(114));
        box(x, y + b, a, unit * .62, cap.darker(136));
        if (fine) {
            for (int i = 0; i < 2; ++i) {
                double dx = x + a * .1 + a * .42 * i;
                box(dx, y + b * .13, .33 * a, .70 * b, cap.darker(122));
                p.setBrush(cap.darker(180));
                p.drawEllipse(R(dx + .03 * a, y + b * .25, .27 * a, .46 * b));
            }
            if ((style == 4 || style == 5 || style == 1) && seed % 4 != 3)
                for (double v = 1.5 * unit; v < h - 1.6 * unit; v += 1.85 * unit)
                    for (double u = .68 * w; u < w - 2.7 * unit; u += 2.24 * unit) {
                        box(u, v, 2.1 * unit, 1.35 * unit, C("#455d6d"));
                        box(u, v, 2.1 * unit, .14 * unit, C("#a2b3b0"));
                    }
            else
                for (double u = 1.7 * unit; u < w - 1.5 * unit; u += 5 * unit) {
                    box(u, h * .78, unit, unit, cap.darker(154));
                    box(u, h * .78, unit, .35 * unit, cap.lighter(116));
                }
        }
    }
    p.restore();
}
} // namespace
void shadow(QPainter &p, const Line &foot, const vector<Line> &holes, double lift, bool lite) {
    if (lift < (lite ? 3.5 : .7) || foot.size() < 3)
        return;
    auto shift = P(lift * .66, lift * .29);
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(C(15, 35, 46, lite ? 54 : 69));
    QPainterPath cast;
    cast.setFillRule(Qt::WindingFill);
    auto add = [&](const Line &line, bool hole) {
        int n = ringSize(line);
        if (n < 3)
            return;
        bool reverse = (winding(line) > 0) == hole;
        if (reverse) {
            auto copy = line;
            std::reverse(copy.begin(), copy.end());
            cast.addPolygon(copy);
        } else
            cast.addPolygon(line);
        cast.closeSubpath();
        for (int i = 0; i < n; ++i) {
            P a = line[i], b = line[(i + 1) % n];
            if (reverse)
                std::swap(a, b);
            if ((b.x() - a.x()) * shift.y() < (b.y() - a.y()) * shift.x()) {
                cast.moveTo(b);
                cast.lineTo(a);
                cast.lineTo(a + shift);
                cast.lineTo(b + shift);
                cast.closeSubpath();
            }
        }
    };
    add(foot, false);
    for (const auto &hole : holes)
        add(hole, true);
    if (!lite && lift > 48) {
        // Cast once in a single winding fill to avoid dark strips at overlapping projections.
        p.setBrush(C(5, 22, 32, 24));
        p.drawPath(cast.translated(.72, .67));
        p.setBrush(C(15, 35, 46, 66));
    }
    p.drawPath(cast);
    p.restore();
}

void structure(QPainter &p, const Line &foot, const vector<Line> &holes, int levels, int style, double lift,
               double scale, bool lite, quint32 variation) {
    if (foot.size() < 3 || !std::isfinite(scale) || scale <= 0 || !std::isfinite(lift))
        return;
    p.save();
    style = clamp(style, 0, 5);
    levels = clamp(levels, 1, 80);
    lift = std::max(lift, 0.);
    quint32 seed = hash(variation);
    if (lite && holes.empty()) {
        p.setPen(Qt::NoPen);
        p.setRenderHint(QPainter::Antialiasing, false);
        if (lift > 1.3) {
            p.setBrush(lit(color(style, seed), .74));
            bool reverse = winding(foot) > 0;
            int n = ringSize(foot);
            for (int i = 0; i < n; ++i) {
                auto a = foot[i], b = foot[(i + 1) % n];
                if ((a.x() > b.x()) != reverse)
                    continue;
                const P pts[] = {a, b, b - P(0, lift), a - P(0, lift)};
                p.drawConvexPolygon(pts, 4);
            }
        }
        p.setBrush(style == 0 ? C(172, 103, 78) : lit(color(style, seed), .91));
        p.translate(0, -lift);
        p.drawPolygon(foot);
        p.restore();
        return;
    }
    if (lift > .25) {
        vector<Facade> walls;
        walls.reserve(foot.size() + 4);
        collect(walls, foot, false);
        for (auto &hole : holes)
            collect(walls, hole, true);
        order(walls);
        for (auto &wall : walls)
            face(p, wall, levels, style, lift, scale, lite, seed);
    }
    const P up(0, -lift);
    auto ring = foot.translated(up);
    QPainterPath roof;
    roof.addPolygon(ring);
    for (auto &hole : holes)
        roof.addPolygon(hole.translated(up));
    const C tiles[] = {C("#b76443"), C("#aa5340"), C("#9e553b"), C("#b77150")};
    const C flat[] = {C("#a99e8e"), C("#c3c0af"), C("#a5a099"), C("#a8a8a0"), C("#79949b"), C("#b6b7b2")};
    C cap = lit(style == 0 ? tiles[seed % 4] : flat[style], .95 + ((seed >> 4) % 15) * .007);
    p.fillPath(roof, cap);
    R bounds = roof.boundingRect();
    bool nearby = !lite && scale < .8 && bounds.width() > 7 && bounds.height() > 5;
    if (nearby)
        roofDetails(p, ring, roof, style, seed, clamp(1. - lift * scale / (3.15 * 1.6 * levels), .55, 1.),
                    scale, cap);
    p.setBrush(Qt::NoBrush);
    if (nearby && scale < .27 && style != 0) {
        p.save();
        p.setClipPath(roof, Qt::IntersectClip);
        p.setPen(QPen(cap.darker(137), 1.25 / scale));
        p.drawPath(roof);
        p.setPen(QPen(cap.lighter(133), .63 / scale));
        p.drawPath(roof);
        p.restore();
    }
    p.setPen(
        QPen(C(42, 54, 51, 134), clamp(.19 / scale, .52, 1.35), Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
    p.drawPath(roof);
    p.restore();
}
} // namespace architecture
