// Build from the project root using Qt 6 Core and Gui. Only reads prepared layers.
// Per TERYT, rows are [reported storeys, style, buildings, footprint m², units1, units2, units3, units5].
#include "housing.hpp"
#include "world.hpp"
#include <iostream>
#include <map>
#include <tuple>

namespace {
QJsonDocument parse(const QByteArray &data, const QString &name) {
    QJsonParseError err;
    auto doc = QJsonDocument::fromJson(data, &err);
    if (err.error)
        throw std::runtime_error((name + ": " + err.errorString()).toStdString());
    return doc;
}

QJsonDocument load(const QString &name) {
    QFile f(name);
    if (!f.open(QIODevice::ReadOnly))
        throw std::runtime_error(("Cannot read " + name).toStdString());
    return parse(f.readAll(), name);
}

struct Building {
    int reported, style;
    double footprint, distance;
    housing::Stock stock;
};

struct Municipality {
    QPainterPath area;
    QString id;
    P city;
    double total = 0, urban = 0;
    vector<Building> mixed;
};

struct Row {
    int buildings = 0;
    double footprint = 0;
    std::array<int, 4> units{};
};
using Group = std::tuple<QString, int, int>;
std::map<Group, Row> rows;

Municipality &locate(std::map<QString, Municipality> &districts, P centre, int &fallbacks) {
    Municipality *match = nullptr;
    for (auto &[key, district] : districts)
        if (district.area.contains(centre)) {
            match = &district;
            break;
        }
    // PRG edges are simplified. Resolve gaps by the closest edge in this layer.
    if (!match) {
        ++fallbacks;
        double best = 1e30;
        for (auto &[key, district] : districts)
            for (const auto &ring : district.area.toSubpathPolygons())
                for (int i = 1; i < ring.size(); ++i) {
                    double d = dist(project(centre, ring[i - 1], ring[i]), centre);
                    if (d < best) {
                        best = d;
                        match = &district;
                    }
                }
    }
    if (!match)
        throw std::runtime_error("Missing municipal geometry or TERYT marker");
    return *match;
}

void add(const QString &id, const Building &b) {
    auto &row = rows[{id, b.reported, b.style}];
    ++row.buildings;
    row.footprint += b.footprint;
    for (int i = 0; i < 4; ++i)
        row.units[i] += b.stock.units[i];
}

// PRG joins urban (4) and rural (5) parts of mixed municipalities. Estimate
// a city radius by matching the urban share of residents to the nearest
// whole-building share of capacity, measured outwards from the city marker.
void split(Municipality &district) {
    auto &houses = district.mixed;
    if (houses.empty())
        return;
    std::ranges::sort(houses, {}, &Building::distance);
    double capacity = 0;
    for (auto &h : houses)
        capacity += h.stock.capacity();
    double remaining = capacity * district.urban / district.total;
    double radius = -1;
    for (auto &h : houses) {
        if (remaining < h.stock.capacity() * .5)
            break;
        remaining -= h.stock.capacity();
        radius = h.distance;
    }
    for (auto &h : houses)
        add(district.id + (h.distance <= radius ? "4" : "5"), h);
    std::cerr << district.id.toStdString() << " urban radius "
              << QString::number(radius, 'g', 17).toStdString() << " m\n";
}

double area(const Line &ring) {
    double twice = 0;
    for (int i = 2; i < ring.size(); ++i) {
        P a = ring[i - 1] - ring.front(), b = ring[i] - ring.front();
        twice += a.x() * b.y() - b.x() * a.y();
    }
    return std::abs(twice) * .5;
}

void survey(const QString &path, const QSet<QString> &counties, const QJsonObject &areas,
            const QJsonArray &towns) {
    std::map<QString, Municipality> districts;
    for (auto v : towns) {
        auto o = v.toObject();
        auto id = o["teryt"].toString();
        if (!counties.contains(id.left(4)))
            continue;
        auto &district = districts[id.left(6)];
        district.id = id.endsWith('4') || id.endsWith('5') ? id.left(6) : id;
        district.total += o["pop"].toDouble();
        if (id.endsWith('4')) {
            district.city = {o["x"].toDouble(), o["y"].toDouble()};
            district.urban = o["pop"].toDouble();
        }
    }
    for (auto &[id, district] : districts) {
        for (auto ring : areas[id].toObject()["rings"].toArray())
            district.area.addPolygon(geometry(ring.toArray()));
        if (district.area.isEmpty())
            throw std::runtime_error(("Missing geometry for " + id).toStdString());
    }

    QFile stream(path);
    if (!stream.open(QIODevice::ReadOnly))
        throw std::runtime_error(("Cannot open " + path).toStdString());
    int count = 0, gaps = 0;
    while (!stream.atEnd()) {
        auto b = parse(stream.readLine(), path).object();
        if (b["use"] != "110")
            continue;
        ++count;
        auto ring = geometry(b["points"].toArray());
        double footprint = area(ring);
        for (auto hole : b["holes"].toArray())
            footprint -= area(geometry(hole.toArray()));
        if (!(footprint > 0))
            throw std::runtime_error(("Invalid footprint in " + path).toStdString());

        auto box = ring.boundingRect().adjusted(-.1, -.1, .1, .1);
        auto &district = locate(districts, box.center(), gaps);
        int reported = b["levels"].toInt();
        int levels = reported ? clamp(reported, 1, 80) : 2;
        int seed = int(box.x() + box.y());
        int style = levels < 4 && seed % 3 == 0 ? 0 : levels >= 9 ? 3 : seed % 2 ? 1 : 5;
        Building home{reported, style, footprint, 0, housing::surveyed(style, levels, footprint)};
        if (district.id.size() == 7)
            add(district.id, home);
        else {
            home.distance = dist(district.city, box.center());
            district.mixed.push_back(home);
        }
    }
    for (auto &[key, district] : districts)
        split(district);
    if (stream.error() != QFileDevice::NoError || !count)
        throw std::runtime_error(("Incomplete layer " + path).toStdString());
    std::cerr << path.toStdString() << ": " << count << " residential, " << gaps << " nearest boundary\n";
}
} // namespace

int main(int argc, char **argv) try {
    auto towns = load("settlements/cities.json").array();
    for (auto entry : load("settlements/rural.json").array())
        towns.append(entry);
    auto areas = load("government/areas.json").object();
    const auto pilot = load("geography/stock.json").object().keys();
    QSet<QString> counties(pilot.begin(), pilot.end());
    if (argc == 1)
        survey("settlements/buildings.ndjson", counties, areas, towns);
    for (const QString root : {"settlements/extra", "national/extra"}) {
        QDir extra(root);
        for (const auto &name : extra.entryList({"????"}, QDir::Dirs | QDir::NoSymLinks)) {
            if (argc > 1 && name != QString::fromLatin1(argv[1]))
                continue;
            auto path = extra.filePath(name + "/buildings.ndjson");
            if (!counties.contains(name) && QFile::exists(path)) {
                survey(path, {name}, areas, towns);
                counties.insert(name);
            }
        }
    }
    if (argc > 1 && rows.empty())
        throw std::runtime_error("No county layer");
    QJsonObject output;
    for (const auto &[key, row] : rows) {
        const auto &[id, levels, style] = key;
        auto list = output[id].toArray();
        auto [a, b, c, d] = row.units;
        list.append(
            QJsonArray{levels, style, row.buildings, std::round(row.footprint * 100) / 100, a, b, c, d});
        output[id] = list;
    }
    std::cout << QJsonDocument(output).toJson(QJsonDocument::Compact).toStdString() << '\n';
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
