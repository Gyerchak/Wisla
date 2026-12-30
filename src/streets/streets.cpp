#include "streets.hpp"
#include <QFontMetricsF>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <unordered_map>

namespace streets {
namespace {
using P = QPointF;
using C = QColor;
using Poly = QPolygonF;
using std::clamp;
using std::vector;
constexpr double epsilon = 0.16;
constexpr double deg = 180. / std::numbers::pi;
double length(P p) {
    return std::hypot(p.x(), p.y());
}
double dot(P a, P b) {
    return P::dotProduct(a, b);
}
P rotate(P d) {
    return {-d.y(), d.x()};
}
double width(const Segment &s) {
    return clamp(s.width > 1 ? s.width : 6., 1.5, 25.);
}
quint64 bucket(int x, int y) {
    return (quint64(quint32(x)) << 32) | quint32(y);
}
struct Leg {
    P direction;
    int road, index, step;
    bool main = false;
};
struct Junction {
    P point;
    vector<Leg> legs;
    bool connected = false, signalized = false;
    double radius = 0;
};
struct Layout {
    const vector<Segment> &roads;
    const double mpp;
    const bool left, poland;
    QRectF frame;
    vector<Junction> junctions;
    vector<vector<int>> refs;
    std::unordered_map<quint64, int> buckets;

    Layout(const vector<Segment> &segments, double scale, const QString &country, QRectF viewport)
        : roads(segments), mpp(scale),
          left(country == "GB" || country == "IE" || country == "MT" || country == "CY" || country == "JE" ||
               country == "GG" || country == "IM"),
          poland(country == "PL"), frame(viewport.adjusted(-28 / scale, -28 / scale, 28 / scale, 28 / scale)),
          refs(segments.size()) {
        size_t points = 0;
        for (auto &r : roads)
            points += r.screen.size();
        buckets.reserve(points);
        junctions.reserve(points);
        for (int i = 0; i < int(roads.size()); i++)
            index(i);
        for (auto &j : junctions)
            classify(j);
    }

    int node(P p) {
        // Neighbour buckets avoid flickering at boundaries during a pan.
        int x = int(std::floor(p.x() * mpp / epsilon)), y = int(std::floor(p.y() * mpp / epsilon));
        for (int a = -1; a <= 1; a++)
            for (int b = -1; b <= 1; b++) {
                auto it = buckets.find(bucket(x + a, y + b));
                if (it != buckets.end() && length(junctions[it->second].point - p) * mpp < epsilon)
                    return it->second;
            }
        auto id = int(junctions.size());
        buckets[bucket(x, y)] = id;
        junctions.push_back({p, {}});
        return id;
    }
    void index(int i) {
        const auto &road = roads[i];
        const auto &line = road.screen;
        if (line.size() < 2 || !frame.intersects(line.boundingRect().adjusted(-1, -1, 1, 1)))
            return;
        auto &ids = refs[i];
        ids.resize(line.size(), -1);
        for (int j = 0; j < int(line.size()); j++) {
            if (!frame.contains(line[j]))
                continue;
            int id = node(line[j]);
            ids[j] = id;
            auto &hub = junctions[id];
            hub.radius = std::max(hub.radius, width(road) * .5);
            for (int step : {-1, 1}) {
                int k = j + step;
                if (k < 0 || k >= line.size())
                    continue;
                P dir = line[k] - line[j];
                double size = length(dir);
                if (size * mpp <= epsilon)
                    continue;
                dir /= size;
                bool duplicate = false;
                for (auto &next : hub.legs)
                    if (dot(next.direction, dir) > .995) {
                        if (width(road) > width(roads[next.road]))
                            next = {dir, i, j, step};
                        duplicate = true;
                        break;
                    }
                if (!duplicate)
                    hub.legs.push_back({dir, i, j, step});
            }
        }
    }
    void classify(Junction &j) {
        if (j.legs.size() < 3 || j.legs.size() > 10)
            return;
        int cars = 0, large = 0;
        for (auto &l : j.legs) {
            auto &r = roads[l.road];
            if (r.type == 2)
                return;
            if (r.type == 3 || width(r) < 3.5)
                continue;
            ++cars;
            if (r.type == 1 || width(r) >= 9.)
                ++large;
        }
        if (cars < 2)
            return;
        j.connected = true;
        j.signalized = large >= 3 && cars >= 4;
        // A major pair needs a continuous alignment, not just two wide corners.
        double best = -1;
        Leg *first = nullptr, *second = nullptr;
        for (auto &a : j.legs)
            for (auto &b : j.legs) {
                auto &ar = roads[a.road];
                auto &br = roads[b.road];
                double facing = -dot(a.direction, b.direction);
                if (facing < .76 || ar.type == 3 || br.type == 3)
                    continue;
                double score =
                    (width(ar) + width(br)) * .5 + facing * 3 + (ar.type == 1 && br.type == 1 ? 3 : 0);
                if (!ar.name.isEmpty() && ar.name == br.name)
                    score += 1.25;
                if (score > best) {
                    first = &a;
                    second = &b;
                    best = score;
                }
            }
        if (first && cars >= 3 && !j.signalized) {
            double minor = 1;
            for (auto &arm : j.legs)
                if (&arm != first && &arm != second && roads[arm.road].type != 3)
                    minor = std::max(minor, width(roads[arm.road]));
            if ((width(roads[first->road]) + width(roads[second->road])) * .5 > minor + 1. ||
                (roads[first->road].type == 1 && roads[second->road].type == 1))
                first->main = second->main = true;
        }
    }
    // Return the local centreline at a physical distance along an approach.
    // Stop at the next node, before any second crosswalk could conflict.
    bool at(const Leg &leg, double offset, P &position, P &tangent) const {
        const auto &line = roads[leg.road].screen;
        auto &ids = refs[leg.road];
        for (int i = leg.index;; i += leg.step) {
            int k = i + leg.step;
            if (k < 0 || k >= line.size())
                return false;
            P delta = line[k] - line[i];
            auto len = length(delta);
            bool node = ids[k] >= 0 && junctions[ids[k]].connected;
            if (len * mpp >= offset && len > .0001) {
                if (node && len * mpp - offset < junctions[ids[k]].radius + 3.4)
                    return false;
                tangent = delta / len;
                if (dot(tangent, leg.direction) < .82)
                    return false;
                position = line[i] + tangent * (offset / mpp);
                return true;
            }
            if (node)
                return false;
            offset -= len * mpp;
        }
    }
    void edges(QPainter &p, int idx) const;
    void crossing(QPainter &p, const Junction &j, const Leg &leg) const;
    void sign(QPainter &p, const Junction &j, const Leg &leg) const;
};

const C paint(253, 251, 232, 193);
const C curb(43, 54, 55, 162);
void stripe(QPainter &p, P a, P b, C color, double pixels) {
    p.setPen(QPen(color, pixels, Qt::SolidLine, Qt::FlatCap));
    p.drawLine(a, b);
}
void Layout::edges(QPainter &p, int idx) const {
    const auto &road = roads[idx];
    double half = width(road) * .5;
    if (half / mpp < 2.1)
        return;
    const auto &ids = refs[idx];
    if (ids.empty())
        return;
    const auto &line = road.screen;
    const bool divided = road.type == 2 || half >= 5.8;
    const int lanes = clamp(int(std::lround(half / 3.35)), 1, 4);
    double distance = 0;
    for (int k = 1; k < line.size(); ++k) {
        P a = line[k - 1], b = line[k];
        double d = length(b - a), metres = d * mpp;
        double phase = distance;
        distance += metres;
        if (d < 3 || !frame.intersects(QRectF(a, b).normalized().adjusted(-1, -1, 1, 1)))
            continue;
        auto trim = [&](int i) {
            return ids[i] >= 0 && junctions[ids[i]].connected ? junctions[ids[i]].radius + 1.35 : 0.;
        };
        double margin = trim(k - 1), end = trim(k);
        if (metres < margin + end + .3)
            continue;
        auto heading = (b - a) / d;
        P normal = rotate(heading) / mpp;
        a += heading * (margin / mpp);
        b -= heading * (end / mpp);
        for (int side : {-1, 1}) {
            auto shift = side * normal;
            // Width and the outside one-metre sidewalk are painted by the base pass.
            stripe(p, a + shift * (half - .04), b + shift * (half - .04), curb, std::max(.58, .14 / mpp));
            if (mpp < .50 && road.type != 3)
                stripe(p, a + shift * (half + .13), b + shift * (half + .13), C(250, 246, 229, 163),
                       .17 / mpp);
            if (road.type == 3 || half < 2.55)
                continue;
            if (divided)
                stripe(p, a + shift * (half - .30), b + shift * (half - .30), paint,
                       std::max(.57, .118 / mpp));
            if (divided && lanes > 1) {
                double pixels = std::max(.55, .115 / mpp);
                // Clip explicit dashes rather than letting the paint device restart
                // the pattern at its current clipping rectangle.
                p.setPen(QPen(C(254, 250, 231, 172), pixels, Qt::SolidLine, Qt::FlatCap));
                const double span = metres - margin - end;
                const double midpoint = dot(frame.center() - a, heading) * mpp;
                const double radius = .5 * std::hypot(frame.width(), frame.height()) * mpp;
                const double lo = std::max(0., midpoint - radius);
                const double hi = std::min(span, midpoint + radius);
                const double first = lo - std::fmod(lo + phase + margin, 8.2);
                for (int lane = 1; lane < lanes; lane++) {
                    const auto from = a + shift * (.08 + lane * (half - .4) / lanes);
                    for (double dx = first; dx < hi; dx += 8.2) {
                        double start = std::max(0., dx), stop = std::min(span, dx + 2.95);
                        if (stop > start)
                            p.drawLine(from + heading * (start / mpp), from + heading * (stop / mpp));
                    }
                }
            }
        }
        if (divided)
            stripe(p, a, b, C(249, 242, 207, 181), std::max(.8, .21 / mpp));
        if (mpp > .32 || road.type != 0 || half < 4.65 || half > 5.76 || metres - margin - end < 40)
            continue;
        // Parked cars have no effect on simulation. Distances are relative to the
        // line's own vertices, so panning never causes the layout to reseed.
        double first = std::max(14., margin + 9.);
        unsigned count = 0;
        for (double at = first; at < metres - std::max(13., end + 9.) && count < 90; at += 7.1, ++count) {
            unsigned key = quint32(k) * 18257u + count * 1691u + quint32(std::llround(metres)) * 81u;
            key ^= key >> 13;
            key *= 16547u;
            if ((key % 13) > 6)
                continue;
            int side = (key & 128) ? 1 : -1;
            P centre = line[k - 1] + heading * (at / mpp) + normal * ((half - 1.11) * side);
            if (!frame.contains(centre))
                continue;
            p.save();
            p.translate(centre);
            p.rotate(std::atan2(heading.y(), heading.x()) * deg);
            p.scale(1. / mpp, 1. / mpp);
            p.setPen(Qt::NoPen);
            p.setBrush(C(20, 37, 44, 91));
            p.drawRoundedRect(QRectF(-2.01, -.65, 4.32, 1.67), .39, .39);
            static const C palette[] = {C(213, 208, 198), C(67, 85, 96), C(146, 69, 55), C(175, 182, 183),
                                        C(194, 199, 192)};
            p.setBrush(palette[key % 5]);
            p.drawRoundedRect(QRectF(-2.10, -.82, 4.2, 1.64), .33, .33);
            p.setBrush(C(39, 66, 79, 197));
            p.drawRoundedRect(QRectF(-1.32, -.69, 2.77, 1.38), .21, .21);
            p.setBrush(palette[key % 5]);
            p.drawRoundedRect(QRectF(-.79, -.67, 1.61, 1.34), .16, .16);
            p.restore();
        }
    }
}

double clearance(const Junction &j, const Leg &leg, const vector<Segment> &roads) {
    auto h = width(roads[leg.road]) * .5;
    double result = 2.2;
    for (const auto &other : j.legs) {
        double cosine = dot(other.direction, leg.direction);
        if (cosine < -.74 || &other == &leg)
            continue;
        // Offset to account for the longer overlapping edge of a skewed junction.
        double sine = std::sqrt(std::max(.0001, 1. - cosine * cosine));
        double gap = (width(roads[other.road]) * .5 + std::max(0., cosine) * h) / sine;
        result = std::max(result, gap);
    }
    return result + .81;
}
void Layout::crossing(QPainter &p, const Junction &j, const Leg &leg) const {
    const auto &s = roads[leg.road];
    double half = width(s) * .5;
    if (s.type >= 2 || half < 1.75)
        return;
    double base = clearance(j, leg, roads);
    P front, back, a, b;
    if (!at(leg, base, front, a) || !at(leg, base + 2.9, back, b) || dot(a, b) < .994)
        return;
    if (half / mpp < 2.3)
        return;
    if (mpp > .77) {
        stripe(p, front, back, C(240, 237, 210, 120), 1.25 * half / mpp);
        return;
    }
    // Long stripes run parallel to vehicle movement. A gap at each kerb
    // separates the crossing paint from the bordering footpath.
    int n = clamp(int(std::round((2 * half - .7) / 1.07)), 3, 19);
    double step = (half * 2 - .75) / n;
    for (int i = 0; i < n; ++i) {
        double x = (i - (n - 1) * .5) * step / mpp;
        stripe(p, front + rotate(a) * x, back + rotate(b) * x, paint, step * .49 / mpp);
    }
    if (mpp < .28) {
        // Tactile paving sits within the one-metre verge of the base road.
        for (int edge : {-1, 1}) {
            const double tangent = edge * (half + .44) / mpp;
            stripe(p, front + rotate(a) * tangent, back + rotate(b) * tangent, C(205, 179, 111, 205),
                   .57 / mpp);
            if (mpp < .17)
                for (int j = 1; j <= 6; j++) {
                    double f = j / 7.;
                    auto point = (front + rotate(a) * tangent) * (1 - f) + (back + rotate(b) * tangent) * f;
                    stripe(p, point + rotate(a) * (.16 / mpp), point - rotate(a) * (.16 / mpp),
                           C(137, 118, 78, 130), .65);
                }
        }
    }
    if (mpp > .54)
        return;
    int side = left ? 1 : -1;
    P atStop, heading;
    if (at(leg, base + 4.25, atStop, heading)) {
        auto across = rotate(heading) * side / mpp;
        bool minor =
            !leg.main && std::any_of(j.legs.begin(), j.legs.end(), [](auto &arm) { return arm.main; });
        if (minor && mpp <= .27) {
            p.setBrush(paint);
            p.setPen(Qt::NoPen);
            for (double x = .62; x < half - .45; x += .82) {
                auto a = atStop + across * x;
                p.drawConvexPolygon(Poly{a + heading * (.38 / mpp), a - across * .31 - heading * (.25 / mpp),
                                         a + across * .31 - heading * (.25 / mpp)});
            }
        } else if (j.signalized || minor)
            stripe(p, atStop + across * .16, atStop + across * (half - .24), paint, .34 / mpp);
    }
    if (mpp > .42 || half < 2.52)
        return;
    bool ahead = false;
    for (auto &other : j.legs)
        if (roads[other.road].type < 2 && dot(other.direction, leg.direction) < -.85)
            ahead = true;
    if (!ahead)
        return;
    P tip, dir, tail, endDir;
    if (!at(leg, base + 8.5, tip, dir) || !at(leg, base + 13.2, tail, endDir) || dot(dir, endDir) < .992 ||
        length(tail - tip - dir * (4.7 / mpp)) * mpp > .25)
        return;
    P axis = rotate(dir) * side / mpp;
    tip += axis * (half >= 6 ? half * .26 : half * .48);
    auto along = dir / mpp;
    p.setPen(Qt::NoPen);
    p.setBrush(paint);
    p.drawConvexPolygon(Poly{tip, tip + along * 1.72 + axis * .68, tip + along * 1.72 - axis * .68});
    stripe(p, tip + along * 1.52, tip + along * 4.58, paint, .29 / mpp);
}

void Layout::sign(QPainter &p, const Junction &j, const Leg &leg) const {
    if (mpp > .39)
        return;
    const auto &s = roads[leg.road];
    double half = width(s) * .5;
    if (s.type >= 2 || half < 2)
        return;
    P origin, dir;
    double base = clearance(j, leg, roads);
    if (!at(leg, base + 4.56, origin, dir))
        return;
    int side = left ? 1 : -1;
    const double zoom = clamp(.19 / mpp, .53, 1.35);
    const auto normal = rotate(dir) * side;
    // Keep the entire upright silhouette inside the pavement even on the
    // far side, where vertical poles would otherwise spill onto adjacent land.
    const double inset = std::max(
        0., (6.6 * std::abs(normal.x()) + std::max(-15. * normal.y(), 2.2 * normal.y())) * zoom * mpp - .81);
    P anchor = origin + normal * ((half - inset) / mpp);
    if (!frame.contains(anchor))
        return;
    bool minor = !leg.main && std::any_of(j.legs.begin(), j.legs.end(), [](auto &arm) { return arm.main; });
    p.save();
    p.translate(anchor);
    // Keep symbols screen-upright, like the local viewer's posts. Schematic
    // designations are inferred only from the connected geometry.
    p.scale(zoom, zoom);
    stripe(p, {0, 0}, {5.4, 1.4}, C(21, 36, 39, 99), 1.55);
    stripe(p, {0, 0}, {0, -9}, C(51, 63, 68), 1.75);
    stripe(p, {.24, -1.2}, {.24, -8}, C(214, 221, 213), .68);
    if (j.signalized) {
        p.setPen(QPen(C(238, 232, 215), .68));
        p.setBrush(C(34, 43, 45));
        p.drawRoundedRect(QRectF(-3.17, -14.2, 6.34, 12.3), 1.2, 1.2);
        for (int i = 0; i < 3; i++) {
            // Neutral unlit lenses avoid claiming a real signal phase.
            p.setBrush(std::array{C(147, 60, 54), C(163, 122, 58), C(65, 118, 78)}[i]);
            p.setPen(Qt::NoPen);
            p.drawEllipse(P(0, -11.8 + 3.75 * i), 1.34, 1.34);
        }
    } else if (leg.main && !left) {
        p.setPen(QPen(C(37, 43, 35), .68));
        p.setBrush(C(251, 249, 241));
        p.drawPolygon(Poly{{0, -14.5}, {5.7, -8.8}, {0, -3.1}, {-5.7, -8.8}});
        p.setPen(Qt::NoPen);
        p.setBrush(C(248, 191, 46));
        p.drawPolygon(Poly{{0, -12.9}, {4.1, -8.8}, {0, -4.7}, {-4.1, -8.8}});
    } else if (minor) {
        p.setPen(QPen(C(131, 36, 26), .64));
        p.setBrush(C(209, 62, 43));
        p.drawPolygon(Poly{{-5.9, -13.1}, {5.9, -13.1}, {0, -3.1}});
        p.setPen(Qt::NoPen);
        p.setBrush(poland ? C(251, 212, 90) : C(251, 248, 232));
        p.drawPolygon(Poly{{-4.0, -11.95}, {4.0, -11.95}, {0, -5.35}});
    } else {
        p.setPen(QPen(C(254, 250, 241), .86));
        p.setBrush(C(41, 95, 160));
        p.drawRoundedRect(QRectF(-4.65, -13.5, 9.3, 9.3), .55, .55);
        p.setPen(Qt::NoPen);
        p.setBrush(C(255, 251, 237));
        p.drawPolygon(Poly{{0, -12.5}, {3.94, -5.32}, {-3.94, -5.32}});
        stripe(p, {-1.3, -6.1}, {.45, -9.6}, C(23, 36, 46), 1.02);
        stripe(p, {.1, -8.1}, {1.4, -6.1}, C(23, 36, 46), 1.);
        p.setPen(Qt::NoPen);
        p.setBrush(C(23, 36, 46));
        p.drawEllipse(P(.8, -10.65), .74, .74);
    }
    p.restore();
    // Name boards are optional, local to the approach, and never synthesized.
    if (mpp > .21 || s.name.isEmpty() || !leg.main || half < 4.5)
        return;
    QFont f("Noto Sans");
    f.setWeight(QFont::DemiBold);
    f.setPixelSize(9);
    auto label = QFontMetricsF(f).elidedText(s.name, Qt::ElideRight, 106);
    double w = QFontMetricsF(f).horizontalAdvance(label) + 9;
    double len = w * mpp;
    P centre, tangent, end, away;
    if (!at(leg, base + 16.5 + len * .5, centre, tangent) || !at(leg, base + 16.5 + len, end, away) ||
        dot(dir, tangent) < .995 || dot(tangent, away) < .995)
        return;
    if (leg.step < 0)
        return;
    centre += rotate(tangent) * side * ((half - .50) / mpp);
    if (tangent.x() < 0)
        tangent = -tangent;
    p.save();
    p.translate(centre);
    p.rotate(std::atan2(tangent.y(), tangent.x()) * deg);
    p.setPen(QPen(C(243, 241, 222), .83));
    p.setBrush(poland ? C(29, 78, 143) : C(40, 84, 86));
    p.drawRoundedRect(QRectF(-w * .5, -6, w, 12), 1.3, 1.3);
    if (poland)
        p.fillRect(QRectF(-w * .5 + 1, 3.8, w - 2, 1.83), C(202, 60, 52));
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(QRectF(-w * .5, -7, w, 12), Qt::AlignCenter, label);
    p.restore();
}
} // namespace
void detail(QPainter &painter, const vector<Segment> &segments, double mpp, bool lite, QString country) {
    if (lite || segments.empty() || !std::isfinite(mpp) || mpp <= 0 || mpp >= 1.7)
        return;
    if (painter.device() == nullptr)
        return;
    bool ok = false;
    auto inverse = painter.combinedTransform().inverted(&ok);
    if (!ok)
        return;
    QRectF viewport = inverse.mapRect(QRectF(0, 0, painter.device()->width(), painter.device()->height()));
    Layout layout(segments, mpp, country, viewport);
    painter.save();
    if (mpp < .95)
        for (int i = 0; i < int(segments.size()); i++)
            layout.edges(painter, i);
    for (const auto &node : layout.junctions)
        if (node.connected)
            for (const auto &leg : node.legs)
                layout.crossing(painter, node, leg);
    for (const auto &node : layout.junctions)
        if (node.connected)
            for (const auto &leg : node.legs)
                layout.sign(painter, node, leg);
    painter.restore();
}
} // namespace streets
