#include "mvt.hpp"
#include "store.hpp"
#include <QCoreApplication>
#include <cmath>
#include <iostream>

#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        if (!(condition)) {                                                                                  \
            std::cerr << "Vector detail check failed at " << __LINE__ << ": " #condition << "\n";            \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
namespace {
QByteArray var(quint64 n) {
    QByteArray data;
    do {
        char byte = char(n & 127);
        n >>= 7;
        data.append(n ? char(byte | 128) : byte);
    } while (n);
    return data;
}
QByteArray field(int tag, quint64 n) {
    return var(tag * 8) + var(n);
}
QByteArray field(int tag, const QByteArray &data) {
    return var(tag * 8 + 2) + var(data.size()) + data;
}
QByteArray words(std::initializer_list<int> data) {
    QByteArray b;
    for (auto val : data)
        b += var(val);
    return b;
}
QByteArray layer(const QByteArray &name, const QByteArray &geom, quint64 type, const QByteArray &key,
                 const QByteArray &value) {
    auto f = field(1, 42) + field(2, words({0, 0})) + field(3, type) + field(4, geom);
    return field(3, field(15, 2) + field(1, name) + field(2, f) + field(3, key) + field(4, value) +
                        field(5, 1000));
}
} // namespace
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    using namespace citytile;
    // One clockwise MVT exterior, opposite winding courtyard and a line crossing two seams.
    auto ring =
        words({9, 200, 200, 26, 1600, 0, 0, 1600, 1599, 0, 15, 9, 200, 1399, 26, 0, 200, 200, 0, 0, 199, 15});
    auto road = words({9, 199, 600, 10, 2400, 0});
    auto building = layer("buildings", ring, 3, "building:levels", field(5, 7));
    auto street = layer("streets", road, 2, "kind", field(1, QByteArray("residential")));
    auto labels = layer("street_labels", road, 2, "name", field(1, QByteArray("Łąkowa")));
    Shapes shapes;
    CHECK(decode(building + street + labels, 8192, 8192, shapes));
    CHECK(shapes.buildings.size() == 1 && shapes.roads.size() == 1);
    auto &house = shapes.buildings.front().feature;
    CHECK(house.floors == 7 && house.points.isClosed() && house.holes.size() == 1 &&
          house.holes.front().isClosed());
    auto &line = shapes.roads.front().feature;
    CHECK(line.name == "Łąkowa" && line.use == "residential" && line.points.size() == 2);
    CHECK(std::abs(line.points.front().x()) < 1e-10);
    CHECK(std::abs(line.points.back().x() - 360. / grid) < 1e-10);
    auto shortData = building.chopped(1);
    CHECK(!decode(shortData, 8192, 8192, shapes));
    CHECK(!decode(QByteArray(12, char(0xff)), 1, 1, shapes));
    CHECK(!decode(layer("buildings", words({7}), 3, "kind", field(5, 1)), 2, 3, shapes));
    CHECK(!decode(layer("streets", words({9, 20, 20, 10}), 2, "kind", field(5, 1)), 2, 3, shapes));
    CHECK(!decode(street, grid, 0, shapes));
    CHECK(!decode(QByteArray(maxBytes + 1, 'a'), 0, 0, shapes));
    CHECK(shapes.buildings.size() == 1 && shapes.roads.size() == 1);
    // Two joined cached cells span the central strip. A second disjoint
    // cell ensures that a single live stroke can split into three pieces.
    const std::vector<QRectF> covered = {{3, 0, 1, 1}, {1, 0, .5, 1}, {1.5, 0, .5, 1}};
    GeoFeature localHouse;
    localHouse.points = {{1.8, .4}, {2.1, .4}, {2.1, .7}, {1.8, .7}, {1.8, .4}};
    localHouse.floors = 11;
    localHouse.use = "apartments";
    auto duplicate = localHouse;
    duplicate.floors = 0;
    duplicate.use = "yes";
    auto newHouse = duplicate;
    newHouse.points.translate(.5, 0);
    newHouse.holes = {QPolygonF{{2.4, .5}, {2.5, .5}, {2.5, .6}, {2.4, .5}}};
    std::vector<GeoFeature> houses = {localHouse};
    citytile::merge(houses, covered, {duplicate, newHouse}, true);
    CHECK(houses.size() == 2 && houses.front().floors == 11 && houses.front().use == "apartments");
    CHECK(houses.back().holes == newHouse.holes);
    GeoFeature crossing;
    crossing.points = {{0, .5}, {5, .5}};
    crossing.name = "Named";
    crossing.width = 7;
    auto inside = crossing;
    inside.points = {{1.1, .5}, {1.8, .5}};
    auto baseline = inside;
    baseline.width = 4;
    std::vector<GeoFeature> streets = {baseline};
    citytile::merge(streets, covered, {inside, crossing}, false);
    CHECK(streets.size() == 4 && streets.front().width == 4);
    for (int k = 1; k <= 3; ++k) {
        auto &piece = streets[k];
        CHECK(piece.name == "Named" && piece.width == 7 && piece.points.size() == 2);
        CHECK(piece.points.first().x() == 2 * k - 2 && piece.points.last().x() == 2 * k - 1);
    }
    auto vertical = crossing;
    vertical.points = {{1.2, 1.5}, {1.2, -.5}};
    std::vector<GeoFeature> lines;
    citytile::merge(lines, covered, {vertical}, false);
    CHECK(lines.size() == 2 && lines[0].points.back().y() == 1 && lines[1].points.front().y() == 0);
    // Disable network dispatch explicitly. This check never contacts a tile service.
    qputenv("WISLA_VECTOR_URL", "http://invalid.local/{z}/{x}/{y}.mvt");
    VectorCity store;
    bool warned = false;
    store.message = [&](QString) { warned = true; };
    CHECK(!store.enabled());
    store.setEnabled(true);
    CHECK(warned && !store.enabled());
    CHECK(store.query({0, 0, .001, .001}, true).empty());
    std::cout << "Vector street names, tile edges, building courtyards, levels, bounds and opt-in passed\n";
}
