#include "store.hpp"
#include <QCoreApplication>
#include <QDir>
#include <iostream>

#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        if (!(condition)) {                                                                                  \
            std::cerr << "Neighbourhood check failed at " << __LINE__ << ": " #condition << "\n";            \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    NeighbourhoodStore store;
    QString status;
    store.finished = [&](QString text) { status = text; };
    CHECK(store.query({0, 0, 180, 90}, true).empty());
    store.request({0, 125});
    CHECK(!status.isEmpty() && !store.busy());
    const auto files = QDir(":/src/neighbourhood/samples").entryList({"*.json"}, QDir::Files);
    CHECK(files.size() >= 10);
    int homes = 0, roads = 0, withLevels = 0, withNames = 0;
    for (const auto &file : files) {
        auto parts = file.chopped(5).split('_');
        CHECK(parts.size() == 2);
        double x = parts.first().toInt() / 50., y = parts.last().toInt() / 100.;
        QRectF box(x + 1e-8, y + 1e-8, .02 - 2e-8, .01 - 2e-8);
        for (bool buildings : {true, false}) {
            std::vector<QRectF> coverage;
            auto features = store.query(box, buildings, &coverage);
            CHECK(coverage.size() == 1 && coverage.front().contains(box));
            CHECK(features.size() == store.query(box, buildings).size());
            CHECK(!features.empty());
            for (const auto &feat : features) {
                CHECK(!feat.use.isEmpty());
                CHECK(feat.points.size() >= (buildings ? 4 : 2));
                CHECK(!buildings || feat.points.isClosed());
                if (buildings)
                    homes++;
                else
                    roads++;
                if (feat.floors > 0)
                    withLevels++;
                if (!feat.name.isEmpty())
                    withNames++;
            }
        }
        // Trigger only on a known cached resource. This must not start a request.
        status.clear();
        store.request(box.center());
        CHECK(!store.busy() && status.contains("available"));
    }
    // The two Liberec samples touch at 50.77 N. They remain independently
    // covered even when a larger live viewport surrounds them.
    for (bool buildings : {true, false}) {
        std::vector<QRectF> coverage;
        auto atSeam = store.query({15.0401, 50.769, 0.0198, 0.002}, buildings, &coverage);
        CHECK(!atSeam.empty() && coverage.size() == 2);
        CHECK(coverage[0].contains(QPointF(15.05, 50.7695)));
        CHECK(coverage[1].contains(QPointF(15.05, 50.7705)));
    }
    CHECK(withLevels > 0 && withNames > 0 && homes > 10000 && roads > 8000);
    std::cout << files.size() << " OSM cells, " << homes << " footprints, " << roads << " roads and paths, "
              << withLevels << " level tags, " << withNames << " names.\n";
}
