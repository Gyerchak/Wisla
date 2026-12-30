#include "atlas.hpp"
#include "world.hpp"
#include <numbers>
#include <numeric>
namespace geo {
namespace {
constexpr double rad = std::numbers::pi / 180.;
double weight(double a, double edge, double span) {
    double t = clamp((edge + span - std::abs(a)) / span, 0., 1.);
    return t * t * (3 - 2 * t);
}
// Transverse Mercator series for the GRS80 ellipsoid with CS92 false offsets.
Point national(double lon, double lat) {
    constexpr double e = 0.00669438002290, e2 = e * e, e3 = e2 * e, ep = e / (1. - e), a = 6378137.,
                     k = .9993;
    const double phi = lat * rad;
    const double s = std::sin(phi), c = std::cos(phi), t = s / c, T = t * t, C = ep * c * c;
    const double A = c * (lon - 19) * rad, B = A * A;
    const double N = a / std::sqrt(1 - e * s * s);
    const double M =
        a * ((1 - e / 4 - 3 * e2 / 64 - 5 * e3 / 256) * phi -
             (3 * e / 8 + 3 * e2 / 32 + 45 * e3 / 1024) * std::sin(2 * phi) +
             (15 * e2 / 256 + 45 * e3 / 1024) * std::sin(4 * phi) - (35 * e3 / 3072) * std::sin(6 * phi));
    return {cx +
                k * N * A * (1 + (1 - T + C) * B / 6 + (5 - 18 * T + T * T + 72 * C - 58 * ep) * B * B / 120),
            -5300000 + k * (M + N * t * B *
                                    (.5 + (5 - T + 9 * C + 4 * C * C) * B / 24 +
                                     (61 - 58 * T + T * T + 600 * C - 330 * ep) * B * B / 720))};
}
qint64 key(int x, int y) {
    return qint64(x) * 100000 + y;
}
constexpr int slice = 20000;
} // namespace
Point project(Point g) {
    double lon = g.x(), lat = g.y();
    Point basic(cx + (lon - 19) * mx, cy + (lat - 52) * my);
    double f = weight(lon - 19, 7.3, 8) * weight(lat - 52, 4.7, 7);
    return f > 0 ? basic + (national(lon, lat) - basic) * f : basic;
}
Point degrees(Point p) {
    Point g(19 + (p.x() - cx) / mx, 52 + (p.y() - cy) / my);
    if (std::abs(g.x() - 19) > 15.31 || std::abs(g.y() - 52) > 11.71)
        return g;
    for (int i = 0; i < 13; ++i) {
        auto error = p - project(g);
        if (std::abs(error.x()) + std::abs(error.y()) < .005)
            break;
        g += Point(error.x() / mx, error.y() / my);
    }
    return g;
}
bool within(Point p) {
    return p.x() >= cx - 52 * mx && p.x() < cx + 176 * mx && p.y() >= cy - 46 * my && p.y() < cy + 32 * my;
}
double scaleX(Point p) {
    if (polishGrid(p))
        return 1.;
    auto g = degrees(p);
    auto dx = project(g + Point(.001, 0)) - p;
    return clamp(std::cos(g.y() * rad) * my * .001 / std::max(10., std::hypot(dx.x(), dx.y())), .15, 1.9);
}
double distance(Point a, Point b) {
    if (polishGrid(a) && polishGrid(b))
        return dist(a, b);
    auto r = degrees(a), s = degrees(b);
    double u = std::sin((s.x() - r.x()) * rad * .5), v = std::sin((s.y() - r.y()) * rad * .5);
    return 12742017.6 *
           std::asin(std::sqrt(clamp(v * v + std::cos(s.y() * rad) * std::cos(r.y() * rad) * u * u, 0., 1.)));
}
double length(const QPolygonF &line) {
    double total = 0;
    for (int i = 1; i < line.size(); ++i)
        total += distance(line[i - 1], line[i]);
    return total;
}
const Atlas &Atlas::get() {
    static const Atlas atlas;
    return atlas;
}
void Atlas::indexRing(const QPolygonF &ring, int nation) {
    for (int i = 1; i < ring.size(); ++i) {
        Point p = ring[i - 1], q = ring[i];
        if (p.y() > q.y())
            std::swap(p, q);
        if (p.y() == q.y())
            continue;
        Cut cut{p.x(), p.y(), q.y(), (q.x() - p.x()) / (q.y() - p.y()), nation};
        for (int j = int(std::floor(p.y() / slice)); j <= int(std::floor(q.y() / slice)); ++j)
            cuts[j].push_back(cut);
    }
}
int Atlas::countryAt(Point p) const {
    const auto it = cuts.constFind(int(std::floor(p.y() / slice)));
    if (it == cuts.cend())
        return -1;
    // Country interiors do not overlap. An even number of intersections
    // cancels out each other country's edges, including detached islands.
    std::array<bool, 128> contained{};
    for (const auto &edge : it.value())
        if (p.y() >= edge.y && p.y() < edge.y2 && p.x() < edge.x + (p.y() - edge.y) * edge.slope)
            contained[edge.country] = !contained[edge.country];
    for (int i = 0; i < int(nations.size()); i++)
        if (contained[i])
            return i;
    return -1;
}
int Atlas::nearestHub(int n, Point p) const {
    if (n < 0)
        return -1;
    const auto &group = nations.at(n);
    double scale = scaleX(p), best = 1e40;
    int selected = -1;
    for (int i : group.hubs) {
        Point d = hubs[i].pos - p;
        double test = d.x() * d.x() * scale * scale + d.y() * d.y();
        if (test < best) {
            best = test;
            selected = i;
        }
    }
    return selected;
}
int Atlas::hubAt(Point p) const {
    return nearestHub(countryAt(p), p);
}
void Atlas::append(Place p) {
    p.sortKey = searchable(p.name);
    gazetteer[key(int(std::floor(p.pos.x() / slice)), int(std::floor(p.pos.y() / slice)))].push_back(
        int(places.size()));
    places.push_back(std::move(p));
}
std::vector<int> Atlas::nearby(QRectF box) const {
    std::vector<int> ids;
    for (int y = int(std::floor(box.top() / slice)); y <= int(std::floor(box.bottom() / slice)); ++y)
        for (int x = int(std::floor(box.left() / slice)); x <= int(std::floor(box.right() / slice)); ++x) {
            auto it = gazetteer.constFind(key(x, y));
            if (it == gazetteer.cend())
                continue;
            for (int id : it.value())
                if (box.contains(places[id].pos))
                    ids.push_back(id);
        }
    return ids;
}
Atlas::Atlas() {
    const auto alternate = readJson(":/atlas/aliases.json").object();
    const auto totals = readJson(":/atlas/population.json").object();
    const auto admin = readJson(":/atlas/admin.json").object();
    const auto raw = readJson(":/atlas/countries.json").array();
    if (raw.size() > 128 || raw.isEmpty())
        throw std::runtime_error("Invalid atlas");
    for (auto entry : raw) {
        auto o = entry.toObject();
        int n = int(nations.size());
        Nation group;
        group.name = o["name"].toString();
        group.code = o["code"].toString();
        countryIndex.insert(group.code, n);
        names.insert(group.code, group.name);
        group.population = totals[group.code].toObject()["pop"].toInt();
        group.year = totals[group.code].toObject()["year"].toInt();
        for (auto ring : o["rings"].toArray()) {
            QPolygonF path, coarse;
            for (auto xy : ring.toArray()) {
                const auto a = xy.toArray();
                Point p = project({a[0].toDouble(), a[1].toDouble()});
                path << p;
                if (coarse.isEmpty() || dist(p, coarse.back()) > 4500)
                    coarse << p;
            }
            if (path.isEmpty())
                continue;
            if (path.first() != path.last())
                path << path.first();
            group.border.addPolygon(path);
            indexRing(path, n);
            if (coarse.size() < 4)
                coarse = path;
            if (coarse.first() != coarse.last())
                coarse << coarse.first();
            group.overview.addPolygon(coarse);
        }
        group.bounds = group.border.boundingRect();
        if (group.code != "PL")
            for (auto town : o["cities"].toArray()) {
                auto city = town.toObject();
                auto id = city["id"].toString();
                auto r = admin[id].toArray();
                Hub h;
                h.name = city["name"].toString();
                h.country = group.code;
                h.code = group.code + "-" + id;
                aliases[h.code] = searchable("|" + alternate[id].toString() + "|");
                if (id == "2028462" && aliases[h.code].contains("|ulaanbaatar|"))
                    h.name = "Ulaanbaatar";
                h.pos = project({city["lon"].toDouble(), city["lat"].toDouble()});
                // GeoNames gives São Roque and Corujeira de Dentro one point.
                // Use the parish position for São Roque (Wikidata Q2652635).
                if (h.code == "PT-2263228")
                    h.pos = project({-16.926805555556, 32.670027777778});
                h.people = h.population = city["pop"].toInt();
                // Region and county codes can include names. Keep the keys in saves
                // and LAN snapshots ASCII across Qt JSON encodings. Preserve display names.
                const auto region = r[0].toString(group.code + ".-");
                h.region = QString::fromLatin1(QUrl::toPercentEncoding(region));
                h.regionName = r[1].toString("Other regions");
                h.county = QString::fromLatin1(QUrl::toPercentEncoding(r[2].toString(region + ".-")));
                h.countyName = r[3].toString("Other areas");
                int idx = int(hubs.size());
                group.hubs.push_back(idx);
                hubIndex[h.code] = idx;
                hubs.push_back(h);
            }
        nations.push_back(std::move(group));
    }
    // Smaller towns use the nearest simulation centre within the same country.
    for (auto v : readJson(":/atlas/places.json").array()) {
        auto o = v.toObject();
        auto cc = o["code"].toString();
        auto code = cc + "-" + o["id"].toString();
        if (hubIndex.contains(code) || !countryIndex.contains(cc))
            continue;
        Point p = project({o["lon"].toDouble(), o["lat"].toDouble()});
        int i = nearestHub(countryIndex[cc], p);
        if (i < 0)
            continue;
        hubs[i].population += o["pop"].toInt();
        append({o["name"].toString(), code, cc, {}, p, o["pop"].toInt(), i});
    }
    for (auto v : readJson(":/atlas/polish.json").array()) {
        auto o = v.toObject();
        append({o["name"].toString(),
                o["teryt"].toString(),
                "PL",
                {},
                project({o["lon"].toDouble(), o["lat"].toDouble()}),
                0,
                -1});
    }
    // National totals are constraints, not populations added to the city figures.
    // Allocate by cumulative weight so rounding never creates extra residents.
    for (auto &nation : nations) {
        if (nation.code == "PL") {
            nation.population = 37242958;
            nation.year = 2026;
            continue;
        }
        qint64 weight = 0;
        for (int i : nation.hubs)
            weight += hubs[i].population;
        if (!weight)
            throw std::runtime_error(("No settlement in " + nation.name).toStdString());
        if (!nation.population)
            nation.population = int(weight);
        qint64 sum = 0, allocated = 0;
        for (int i : nation.hubs) {
            sum += hubs[i].population;
            qint64 target = (sum * nation.population + weight / 2) / weight;
            hubs[i].population = int(target - allocated);
            allocated = target;
        }
    }
}
} // namespace geo
