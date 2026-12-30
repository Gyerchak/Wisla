#include "cellpack/cellpack.hpp"
#include "territory/import.hpp"

#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <cstdio>
#include <stdexcept>

namespace {
void require(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}

// Build a small OSM PBF independently of the importer. Each entity type gets
// a separate block so selective rereads need the correct file offsets.
QByteArray varint(quint64 n) {
    QByteArray bytes;
    while (n >= 128) {
        bytes += char(128 | (n & 127));
        n >>= 7;
    }
    return bytes + char(n);
}
quint64 zig(qint64 n) {
    return (quint64(n) << 1) ^ quint64(-(n < 0));
}
QByteArray integer(int tag, quint64 n) {
    return varint(tag << 3) + varint(n);
}
QByteArray field(int tag, const QByteArray &v) {
    return varint((tag << 3) | 2) + varint(v.size()) + v;
}
QByteArray references(int tag, std::initializer_list<int> ids) {
    QByteArray bytes;
    int previous = 0;
    for (int id : ids) {
        bytes += varint(zig(id - previous));
        previous = id;
    }
    return field(tag, bytes);
}
QByteArray frame(const QByteArray &data, bool header = false) {
    auto blob = integer(2, data.size()) + field(3, qCompress(data).sliced(4));
    auto info = field(1, header ? "OSMHeader" : "OSMData") + integer(3, blob.size());
    QByteArray size(4, Qt::Uninitialized);
    qToBigEndian(quint32(info.size()), size.data());
    return size + info + blob;
}
QByteArray mapData(bool replacement) {
    QList<QByteArray> strings{""};
    auto index = [&](const QByteArray &s) {
        auto i = strings.indexOf(s);
        if (i < 0) {
            i = strings.size();
            strings.append(s);
        }
        return varint(i);
    };
    using Tags = std::initializer_list<std::pair<const char *, const char *>>;
    auto tags = [&](Tags tags) {
        QByteArray keys, values;
        for (auto [key, value] : tags) {
            keys += index(key);
            values += index(value);
        }
        return field(2, keys) + field(3, values);
    };

    // WGS84 positions, in 1e-7 degrees. The first rectangle straddles the date line.
    QByteArray nodes;
    int id = 0;
    for (auto [x, y] : std::initializer_list<std::pair<int, int>>{{1799990000, 660000000},
                                                                  {-1799990000, 660000000},
                                                                  {-1799990000, 660020000},
                                                                  {1799990000, 660020000},
                                                                  {1799995000, 660005000},
                                                                  {1799995000, 660015000},
                                                                  {-1799995000, 660015000},
                                                                  {-1799995000, 660005000},
                                                                  {-1799970000, 660000000},
                                                                  {-1799960000, 660000000},
                                                                  {-1799960000, 660010000},
                                                                  {-1799970000, 660010000},
                                                                  {1799980000, 659990000},
                                                                  {-1799950000, 659990000},
                                                                  {1799980000, 659980000},
                                                                  {-1799950000, 659980000}})
        nodes += field(1, integer(1, zig(++id)) + integer(8, zig(y)) + integer(9, zig(x)));

    QByteArray ways;
    auto way = [&](int id, std::initializer_list<int> refs, Tags properties = {}) {
        ways += field(3, integer(1, id) + tags(properties) + references(8, refs));
    };
    way(101, {1, 2, 3});
    way(102, {1, 4, 3}); // The same end node forces reversal when joining the outer ring.
    way(103, {5, 6, 7, 8, 5});
    way(104, {9, 10, 11, 12, 9},
        {{"building", "detached"}, {"height", "9 m"}, {"name", replacement ? "Other" : "Łąka"}});
    way(105, {13, 14}, {{"highway", "residential"}, {"name", "Śnieżna"}, {"ref", "R2"}, {"width", "5.25 m"}});
    way(106, {15, 16}, {{"railway", "rail"}, {"ref", "T-1"}});
    way(107, {13, 14}, {{"highway", "construction"}});
    way(108, {15, 16}, {{"railway", "abandoned"}});
    way(109, {13, 14, 16, 15, 13}, {{"highway", "pedestrian"}, {"area", "yes"}});
    way(110, {9, 10, 11, 12, 9}, {{"building", "no"}});
    auto properties = tags({{"type", "multipolygon"},
                            {"building", "apartments"},
                            {"building:levels", "5"},
                            {"height", "24 m"},
                            {"name", "Полюс"}});
    auto outer = index("outer"), inner = index("inner");
    auto relations = field(4, integer(1, 201) + properties + field(8, outer + outer + inner) +
                                  references(9, {101, 102, 103}) + field(10, QByteArray(3, char(1))));
    QByteArray table;
    for (const auto &s : strings)
        table += field(1, s);
    auto block = [&](const QByteArray &group) { return frame(field(1, table) + field(2, group)); };
    return frame(field(4, "OsmSchema-V0.6"), true) + block(nodes) + block(ways) + block(relations);
}

void save(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    require(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush(),
            "Cannot write fixture");
}
QByteArray content(const QString &path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Missing installed pack");
    return file.readAll();
}

void verify(const QString &path) {
    cellpack::Reader reader(path);
    require(reader.count(true) == 2 && reader.count(false) == 2,
            "Unexpected records or excluded tags imported");
    auto across = reader.query({180.0007, 66.0007, .0001, .0001}, true);
    require(across.size() == 1 && across[0].building, "Missing east side of split building");
    const auto &block = across[0].feature;
    require(block.name == "Полюс" && block.use == "apartments" && block.floors == 5,
            "Wrong relation attributes");
    require(block.points ==
                QPolygonF{{179.999, 66}, {180.001, 66}, {180.001, 66.002}, {179.999, 66.002}, {179.999, 66}},
            "Reversed outer ring failed to join");
    require(block.holes.size() == 1 && block.holes[0] == QPolygonF{{179.9995, 66.0005},
                                                                   {179.9995, 66.0015},
                                                                   {180.0005, 66.0015},
                                                                   {180.0005, 66.0005},
                                                                   {179.9995, 66.0005}},
            "Missing or distorted courtyard");
    auto detached = reader.query({180.0032, 66.0002, .0001, .0001}, true);
    require(detached.size() == 1 && detached[0].id == 104 && detached[0].feature.use == "detached" &&
                detached[0].feature.floors == 3 && detached[0].feature.name == "Łąka" &&
                detached[0].feature.holes.empty(),
            "Detached building lost its height estimate or name");
    auto roads = reader.query({179.9998, 65.9989, .0004, .0002}, false);
    require(roads.size() == 1 && roads[0].id == 105 && roads[0].feature.name == "Śnieżna" &&
                roads[0].feature.use == "residential" && roads[0].feature.width == 5.25 &&
                roads[0].feature.points == QPolygonF{{179.998, 65.999}, {180.005, 65.999}},
            "Invalid street");
    auto rail = reader.query({180.004, 65.9979, .0001, .0002}, false);
    require(rail.size() == 1 && rail[0].id == 106 && rail[0].feature.name == "T-1" &&
                rail[0].feature.use == "railway" && rail[0].feature.width == 4,
            "Invalid railway or missing reference");
    for (bool buildings : {false, true})
        require(reader.query({0, 65.99, .01, .02}, buildings).empty(), "Geometry stretches around the globe");
}

void run(const QString &root) {
    QTemporaryDir tmp(root + "/osm-import-XXXXXX");
    require(tmp.isValid(), "Cannot create scratch directory");
    const auto source = tmp.filePath("fixture.osm.pbf");
    const auto pack = tmp.filePath("fixture.cells");
    save(source, mapData(false));
    int latest = -1;
    auto result = territory::convert(source, pack, [&](const QString &stage, int value) {
        require(!stage.isEmpty() && value >= latest && value <= 1000, "Invalid import progress");
        latest = value;
    });
    require(latest == 1000 && result.nodes == 16 && result.ways == 10 && result.buildings == 2 &&
                result.courtyards == 1 && result.levels == 2 && result.streets == 1 && result.tracks == 1 &&
                result.incompleteBuildings == 0 && result.incompleteWays == 0,
            "Incorrect import totals");
    verify(pack);
    auto installed = content(pack);
    auto replacement = mapData(true);
    save(source, replacement);
    struct Cancel {};
    bool cancelled = false;
    try {
        territory::convert(source, pack, [](const QString &, int progress) {
            if (progress == 1000)
                throw Cancel{};
        });
    } catch (const Cancel &) {
        cancelled = true;
    }
    require(cancelled && content(pack) == installed, "Late cancellation replaced installed pack");

    save(source, replacement.chopped(1));
    bool failed = false;
    try {
        territory::convert(source, pack);
    } catch (const std::runtime_error &) {
        failed = true;
    }
    require(failed && content(pack) == installed, "Truncated input replaced installed pack");
    verify(pack);
}
} // namespace

int main(int argc, char **argv) {
    try {
        require(argc == 2, "Pass a scratch directory");
        run(QString::fromLocal8Bit(argv[1]));
        std::puts("OSM import checks passed");
        return 0;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
