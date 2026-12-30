#include "atlas.hpp"
#include "territory/library.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTemporaryDir>
#include <iostream>

#define CHECK(v)                                                                                             \
    do {                                                                                                     \
        if (!(v)) {                                                                                          \
            std::cerr << "Territory check failed at " << __LINE__ << ": " #v << "\n";                        \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    CHECK(argc == 2);
    QTemporaryDir root(QDir(app.arguments()[1]).filePath("check-atlas-XXXXXX"));
    CHECK(root.isValid() && QDir(root.path()).mkpath("territory/installed"));
    QSet<QString> codes, ids;
    int count = 0;
    qint64 transfer = 0;
    for (const auto &item : territory::catalogue()) {
        CHECK(!ids.contains(item.id));
        ids.insert(item.id);
        count += item.places;
        transfer += item.bytes;
        CHECK(item.dated.startsWith("https://download.geofabrik.de/") && item.md5.size() == 32);
        for (auto &cc : item.countries)
            codes.insert(cc);
    }
    CHECK(ids.size() == 69 && codes.size() == 75 && count == 72848 && transfer == 37180498649LL);
    CHECK(!codes.contains("PL"));
    int packed = 0;
    for (const auto &item : territory::catalogue()) {
        if (item.packed > 0)
            ++packed;
        CHECK(item.downloadSize() > 0 && item.downloadSize() <= item.bytes);
    }
    CHECK(packed == 45);
    QFile f(":/atlas/places.json");
    CHECK(f.open(QIODevice::ReadOnly));
    const auto sites = QJsonDocument::fromJson(f.readAll()).array();
    CHECK(sites.size() == 72848);
    for (auto raw : sites) {
        auto city = raw.toObject();
        auto cc = city["code"].toString();
        auto ll = QPointF(city["lon"].toDouble(), city["lat"].toDouble());
        auto key = territory::sourceFor(cc, ll, cc + "-" + city["id"].toString());
        CHECK(ids.contains(key) && territory::region(key).bounds.contains(ll));
    }
    CHECK(territory::sourceFor("ES", {-15, 28}) == "canary-islands");
    CHECK(territory::sourceFor("ES", {-3.7, 40.4}) == "spain");
    CHECK(territory::sourceFor("VA", {12.45, 41.9}) == "italy");
    CHECK(territory::sourceFor("AX", {20., 60.}) == "finland");
    CHECK(territory::sourceFor("RU", {188, 67}) == "russia");
    auto area = QRectF(13.403, 52.51, .02, .02);
    auto install = [&](QString key, double west) {
        cellpack::Writer output(territory::packFile(root.path(), key));
        GeoFeature f;
        f.name = "Wohnhaus";
        f.use = "apartments";
        f.floors = 6;
        f.points = {
            {west, 52.511}, {west + .0001, 52.511}, {west + .0001, 52.5112}, {west, 52.5112}, {west, 52.511}};
        output.add({135, true, f});
        GeoFeature road;
        road.points = {{west, 52.51}, {west, 52.53}};
        road.use = "residential";
        road.width = 6;
        output.add({137, false, road});
        output.finish();
    };
    territory::Library library(root.path());
    CHECK(library.query(area, true).empty());
    install("germany", 13.41);
    library.refresh();
    CHECK(library.ready("germany") && library.status("germany").buildings == 1);
    auto buildings = library.query(area, true);
    CHECK(buildings.size() == 1 && buildings[0].floors == 6 && buildings[0].name == "Wohnhaus");
    CHECK(library.query(area, false).size() == 1 &&
          library.query(QRectF(2.35, 48.85, .01, .01), true).empty());
    // Simulate overlapping border extracts with the same OSM way.
    QTemporaryDir extra(QDir(root.path()).filePath("overlap-XXXXXX"));
    CHECK(extra.isValid());
    QDir(extra.path()).mkpath("territory/installed");
    for (QString key : {"germany", "france"}) {
        cellpack::Writer output(territory::packFile(extra.path(), key));
        auto b = buildings.front();
        b.points.translate(-5.65, -4);
        output.add({135, true, b});
        const quint64 relation = (quint64(1) << 63) | (quint64(87) << 16);
        auto part = b;
        if (key == "france") {
            part.points.translate(.001, 0);
            output.add({relation, true, part});
            part.points.translate(-.001, 0);
        }
        part.points.translate(.002, 0);
        output.add({relation + quint64(key == "france"), true, part});
        b.points.removeLast();
        output.add({136, false, b});
        output.finish();
    }
    territory::Library border(extra.path());
    CHECK(border.query(QRectF(7.75, 48.505, .03, .03), true).size() == 3);
    CHECK(border.query(QRectF(7.75, 48.505, .03, .03), false).size() == 1);
    QFile bad(territory::packFile(extra.path(), "austria"));
    CHECK(bad.open(QIODevice::WriteOnly));
    bad.write("bad");
    bad.close();
    border.refresh();
    CHECK(!border.ready("austria") && !border.status("austria").failure.isEmpty() && border.ready("germany"));
    std::cout
        << "All 72848 sites assigned, 69 extracts, 75 country groups, duplicate border suppression passed.\n";
}
