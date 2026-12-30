#include "territory/library.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <iostream>
#include <stdexcept>

// Exercise the same directory lookup as the map. A place can have sparse OSM
// coverage or a marker outside its built centre, so report gaps separately.
int main(int argc, char **argv) try {
    QCoreApplication app(argc, argv);
    if (argc != 2)
        throw std::runtime_error("Specify the game data directory.");
    territory::Library maps(app.arguments()[1]);
    QString problem;
    maps.error = [&](QString message) { problem = message; };
    QFile f(":/atlas/places.json");
    if (!f.open(QIODevice::ReadOnly))
        throw std::runtime_error("Missing atlas.");
    auto sites = QJsonDocument::fromJson(f.readAll()).array();
    QJsonObject data;
    int scanned = 0, withBuildings = 0, withStreets = 0, packs = 0;
    for (const auto &item : territory::catalogue()) {
        auto local = maps.status(item.id);
        if (!local.failure.isEmpty())
            throw std::runtime_error(local.failure.toStdString());
        if (!local.ready())
            continue;
        ++packs;
        int n = 0, buildings = 0, streets = 0;
        for (auto raw : sites) {
            auto site = raw.toObject();
            auto code = site["code"].toString();
            if (!item.countries.contains(code) && item.nearby.isEmpty())
                continue;
            QPointF ll(site["lon"].toDouble(), site["lat"].toDouble());
            if (territory::sourceFor(code, ll, code + "-" + site["id"].toString()) != item.id)
                continue;
            // Approximately one square kilometre around a catalogue anchor.
            const double half = .0045;
            const double dx = half / std::max(.1, std::cos(qDegreesToRadians(ll.y())));
            QRectF view(ll - QPointF(dx, half), ll + QPointF(dx, half));
            ++n;
            auto houses = maps.query(view, true);
            auto roads = maps.query(view, false);
            if (!problem.isEmpty())
                throw std::runtime_error(problem.toStdString());
            if (!houses.empty())
                ++buildings;
            if (!roads.empty())
                ++streets;
            for (const auto &b : houses)
                if (b.points.size() < 4 || !b.points.isClosed() || b.use.isEmpty())
                    throw std::runtime_error("Invalid imported building");
            for (const auto &road : roads)
                if (road.points.size() < 2 || road.width <= 0)
                    throw std::runtime_error("Invalid imported street");
        }
        if (n != item.places || !buildings || !streets)
            throw std::runtime_error((item.id + " missing sample coverage").toStdString());
        std::cerr << item.id.toStdString() << "  " << n << " centres, " << buildings << " with buildings, "
                  << streets << " with streets or rail\n";
        scanned += n;
        withBuildings += buildings;
        withStreets += streets;
        data[item.id] = QJsonObject{{"places", n}, {"buildingHits", buildings}, {"lineHits", streets}};
    }
    if (!packs)
        throw std::runtime_error("No installed regional packs to verify.");
    std::cerr << packs << " region packs, " << scanned << " centres, " << withBuildings << " with buildings, "
              << withStreets << " with roads or rail\n";
    std::cout << QJsonDocument(data).toJson().toStdString();
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
