#include "osm.hpp"

#include <QBuffer>
#include <QFile>
#include <QtEndian>
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition, const char *why) {
    if (!condition)
        throw std::runtime_error(why);
}

QByteArray num(quint64 n) {
    QByteArray result;
    while (n >= 128) {
        result += char((n & 127) | 128);
        n >>= 7;
    }
    return result + char(n);
}
QByteArray integer(int tag, quint64 n) {
    return num(tag * 8) + num(n);
}
QByteArray field(int tag, const QByteArray &v) {
    return num(tag * 8 + 2) + num(v.size()) + v;
}
QByteArray packed(int tag, std::initializer_list<quint64> values) {
    QByteArray data;
    for (auto v : values)
        data += num(v);
    return field(tag, data);
}
QByteArray frame(const QByteArray &data, bool header = false, bool compressed = true) {
    auto blob = compressed ? integer(2, data.size()) + field(3, qCompress(data).sliced(4)) : field(1, data);
    auto info = field(1, header ? "OSMHeader" : "OSMData") + integer(3, blob.size());
    QByteArray size(4, Qt::Uninitialized);
    qToBigEndian(quint32(info.size()), size.data());
    return size + info + blob;
}
class SmallReads final : public QBuffer {
    qint64 readData(char *data, qint64 n) override { return QBuffer::readData(data, std::min<qint64>(n, 2)); }
};

void rejected(QByteArray data, const osm::Callbacks &cb) {
    QBuffer input(&data);
    input.open(QIODevice::ReadOnly);
    try {
        osm::read(input, cb);
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("accepted invalid PBF");
}

void synthetic() {
    auto header = frame(field(4, "OsmSchema-V0.6") + field(4, "DenseNodes"), true, false);
    QByteArray table;
    for (auto value : {"",       "type",  "multipolygon",    "outer",       "inner", "building", "yes",
                       "height", "12 m",  "building:levels", "2",           "width", "6.5 m",    "name",
                       "Łódź",   "area",  "highway",         "residential", "ref",   "A1",       "railway",
                       "tram",   "route", "landuse",         "industrial"})
        table += field(1, value);
    auto dense = packed(1, {20, 6}) + packed(8, {8, 1}) + packed(9, {3, 12});
    auto single = integer(1, 30) + integer(8, 3) + integer(9, 8);
    auto nodeData = frame(field(2, field(2, dense)) + field(2, field(1, single)) + field(1, table) +
                          integer(17, 50) + integer(19, -100) + integer(20, 250));
    auto way = integer(1, 50) + packed(2, {5, 7, 9, 11, 13, 15, 16, 18, 20}) +
               packed(3, {6, 8, 10, 12, 14, 6, 17, 19, 21}) + packed(8, {20, 6}) + integer(8, 3);
    auto untagged = integer(1, 51) + packed(8, {22, 1});
    auto wayData = frame(field(1, table) + field(2, field(3, way) + field(3, untagged)), false, false);
    auto members = packed(8, {3, 0, 4}) + packed(9, {100, 79, 82}) + packed(10, {1, 0, 1});
    auto rel = integer(1, 60) + integer(2, 1) + integer(3, 2) + members;
    auto building = integer(1, 61) + packed(2, {1, 5, 7, 13}) + packed(3, {2, 6, 8, 14}) + members;
    auto land = integer(1, 63) + packed(2, {1, 23}) + packed(3, {2, 24}) + members;
    auto route = integer(1, 62) + integer(2, 1) + integer(3, 22) + members;
    auto relationData = frame(
        field(1, table) + field(2, field(4, rel) + field(4, building) + field(4, route) + field(4, land)));
    auto data = header + nodeData + wayData + relationData;
    SmallReads input;
    input.setData(data);
    input.open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    std::vector<osm::Node> nodes;
    std::vector<osm::Way> ways;
    std::vector<osm::Relation> relations;
    std::vector<qint64> relationBlocks, wayBlocks, progress;
    osm::Callbacks callbacks{[&](auto n) { nodes.push_back(n); },
                             [&](const auto &w) { ways.push_back(w); },
                             [&](const auto &r) { relations.push_back(r); },
                             [&](qint64 v) { progress.push_back(v); },
                             [&](qint64 v) { relationBlocks.push_back(v); },
                             [&](qint64 v) { wayBlocks.push_back(v); }};
    osm::read(input, callbacks);
    require(nodes.size() == 3 && nodes[0].id == 10 && nodes[0].lon == 2 && nodes[0].lat == 1 &&
                nodes[1].id == 13 && nodes[1].lon == 5 && nodes[1].lat == 1 && nodes[2].id == 15 &&
                nodes[2].lon == 5 && nodes[2].lat == -2,
            "coordinates");
    require(ways.size() == 2 && ways[0].id == 50 && ways[0].nodes == std::vector<qint64>{10, 13, 11} &&
                ways[0].width == 6.5 && ways[0].floors == 2 && ways[0].name == "Łódź" && ways[0].area &&
                ways[0].building == "yes" && ways[0].railway == "tram" && ways[0].highway == "residential" &&
                ways[0].ref == "A1" && ways[1].nodes.size() == 2 && ways[1].building.isEmpty() &&
                !ways[1].area && !ways[1].floors && !ways[1].width,
            "ways");
    require(relations.size() == 3 && !relations[2].plain && relations[0].plain && !relations[1].plain &&
                relations[0].building.isEmpty() && relations[1].building == "yes" &&
                relations[1].name == "Łódź" && relations[1].floors == 4 && relations[0].members.size() == 2 &&
                relations[0].members[0].way == 50 && !relations[0].members[0].inner &&
                relations[0].members[1].way == 51 && relations[0].members[1].inner,
            "relations");
    require(progress.size() == 4 && progress.back() == data.size() &&
                relationBlocks == std::vector<qint64>{progress[2]} &&
                wayBlocks == std::vector<qint64>{progress[1]},
            "block offsets");
    callbacks.wayBlock = {};
    callbacks.relationBlock = {};
    osm::readBlocks(input, relationBlocks, callbacks);
    osm::readBlocks(input, wayBlocks, callbacks);
    require(nodes.size() == 3 && ways.size() == 4 && relations.size() == 6, "block reread");
    QBuffer all(&data);
    all.open(QIODevice::ReadOnly);
    osm::read(all, {});
    require(all.atEnd(), "null callbacks");
    rejected({}, callbacks);
    rejected(data.chopped(1), callbacks);
    rejected(frame(field(4, "HistoricalInformation"), true), callbacks);
    rejected(header + frame(field(1, table) + field(2, field(2, packed(1, {1})))), callbacks);
    rejected(header + frame(field(1, table) + field(2, field(3, way + integer(2, 999)))), callbacks);
    rejected(header + frame(field(1, table) + field(2, field(2, dense)) + integer(19, INT64_MAX)), callbacks);
    rejected(header + frame(field(1, table) + field(2, field(3, integer(1, 1) + packed(8, {UINT64_MAX, 1})))),
             callbacks);
    rejected(header + frame(QByteArray(11, char(255))), callbacks);
    rejected(header + QByteArray::fromHex("00010000"), callbacks);
}

void extract(const char *path) {
    QFile file(QString::fromLocal8Bit(path));
    require(file.open(QIODevice::ReadOnly), "open PBF");
    qint64 nodes = 0, ways = 0, relations = 0, buildings = 0, streets = 0, taggedRelations = 0;
    std::vector<qint64> w, r;
    osm::Callbacks cb{[&](auto) { ++nodes; },
                      [&](const auto &way) {
                          ++ways;
                          buildings += !way.building.isEmpty();
                          streets += !way.highway.isEmpty();
                      },
                      [&](const auto &rel) {
                          ++relations;
                          taggedRelations += !rel.building.isEmpty();
                      },
                      {},
                      [&](qint64 offset) { r.push_back(offset); },
                      [&](qint64 offset) { w.push_back(offset); }};
    osm::read(file, cb);
    require(nodes && ways && buildings && streets && relations && file.atEnd(), "expected populated extract");
    std::cout << nodes << " nodes, " << ways << " ways (" << buildings << " building tags, " << streets
              << " highway tags), " << relations << " multipolygons (" << taggedRelations
              << " building tags), " << w.size() << " way blocks, " << r.size() << " relation blocks\n";
    cb = {};
    cb.way = [&](const auto &) { --ways; };
    osm::readBlocks(file, w, cb);
    cb = {};
    cb.relation = [&](const auto &) { --relations; };
    osm::readBlocks(file, r, cb);
    require(ways == 0 && relations == 0, "extract indexed reread");
}
} // namespace

int main(int argc, char **argv) {
    try {
        synthetic();
        if (argc > 1)
            extract(argv[1]);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
