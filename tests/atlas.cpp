#include "world.hpp"
#include <iostream>
#define CHECK(v)                                                                                             \
    do {                                                                                                     \
        if (!(v)) {                                                                                          \
            std::cerr << "Atlas check failed " << __LINE__ << ": " #v << "\n";                               \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
int main() {
    QElapsedTimer clock;
    clock.start();
    Terrain t;
    World w(t);
    CHECK(w.towns.size() == 3203 && w.pop == 37242958);
    auto warsaw = w.towns[0].pos;
    CHECK(dist(geo::project({21.0117, 52.2298}), warsaw) < 25);
    for (double lon = -31; lon < 192; lon += .71)
        for (double lat = 8.75; lat < 82; lat += .88) {
            P g(lon, lat);
            CHECK(dist(g, geo::degrees(geo::project(g))) < .00015);
        }
    w.reset(true, false, false, true);
    auto &a = *w.atlas;
    std::cout << "init " << clock.restart() << "ms, nations " << a.nations.size() << " hubs " << a.hubs.size()
              << " extra sites " << a.places.size() << " people " << qRound64(w.pop) << " budgets "
              << w.budgets.size() << std::endl;
    CHECK(t.reliefWindows.size() == 4719);
    CHECK(t.cityCover.size() == 4719 * 96 * 96);
    CHECK(t.land(geo::project({49.89201, 40.37767})).type == 50);
    CHECK(t.land(geo::project({49.90, 40.3575})).water > .5);
    CHECK(t.land(geo::project({7.42, 43.741})).type == 50);
    CHECK(t.land(geo::project({7.44, 43.729})).water > .5);
    CHECK(t.land(geo::project({106.88324, 47.90771})).z > 1230);
    CHECK(t.land(geo::project({13.41053, 52.52437})).z < 90);
    CHECK(a.nations.size() >= 76 && a.hubs.size() > 4600 && a.places.size() > 115000);
    int misplaced = 0;
    for (const auto &site : a.hubs) {
        CHECK(w.municipalCode(site.pos) == site.code && w.dryLand(site.pos));
        if (w.countryCode(site.pos) != site.country) {
            if (misplaced++ < 12)
                std::cerr << site.name.toStdString() << " expected " << site.country.toStdString() << " got "
                          << w.countryCode(site.pos).toStdString() << '\n';
        }
    }
    CHECK(misplaced == 0);
    for (auto &nation : a.nations) {
        CHECK(w.capitals.contains(nation.code));
        int id = w.budgetIndex.value(nation.code, -1);
        CHECK(id >= 0 && w.budgets[id].tier == State && w.budgets[id].residents == nation.population);
    }
    CHECK(w.playable(geo::project({179., 67.})));
    CHECK(!w.playable(geo::project({-27, 35})));
    CHECK(geo::distance(geo::project({2.35, 48.86}), geo::project({-.12, 51.51})) > 330000);
    auto city = [&](QString code) { return w.towns[w.capitals.value(code)].pos; };
    int berlin = w.districtByCode.value("DE-2950159"), de = w.budgetIndex.value("DE");
    double prior = w.towns[berlin].appeal, polish = w.towns[0].appeal;
    w.budgets[de].spending = 0;
    w.assess();
    CHECK(w.towns[berlin].appeal < prior && w.towns[0].appeal == polish);
    w.budgets[de].spending = 1;
    w.assess();
    Project lot;
    lot.kind = Housing;
    for (const auto &nation : a.nations) {
        const auto cc = nation.code;
        lot.line = {city(cc)};
        auto error = w.build(lot);
        if (!error.isEmpty())
            std::cerr << cc.toStdString() << " " << error.toStdString() << '\n';
        CHECK(error.isEmpty());
        CHECK(w.towns[w.projects.back().owner].nation == cc);
    }
    Project rail;
    rail.kind = Rail;
    rail.line = {city("DE"), warsaw};
    rail.style = 1;
    CHECK(w.international(rail) && w.build(rail).isEmpty());
    CHECK(w.projects.back().payer == 0 && w.projects.back().people > 0);
    CHECK(w.graph.connections.size() > 0);
    double sum = 0;
    for (auto &x : w.towns)
        sum += x.imports - x.shipments;
    CHECK(std::abs(sum) < 1e-5);
    std::cout << "before 12 months " << clock.restart() << "ms\n";
    for (int i = 0; i < 12; i++)
        w.tick();
    std::cout << "12 months " << clock.restart() << "ms\n";
    double moved = 0;
    sum = 0;
    for (auto &x : w.towns) {
        sum += x.crossMoves;
        moved += std::abs(x.crossMoves);
    }
    CHECK(std::abs(sum) < 1e-4 && moved > 0);
    CHECK(w.setAllocation("DE", 0) && w.setAllocation("PL", 100) && !w.setAllocation("missing", 10));
    CHECK(w.projectAllocation(rail) == 50 && w.allocation("MN") == 50);
    w.tick();
    CHECK(w.supply.countries["PL"].margin == 0 && w.supply.countries["DE"].materialsKt == 0);
    auto state = w.state();
    std::cout << "save bytes " << QJsonDocument(state).toJson(QJsonDocument::Compact).size() << "\n";
    const auto onDisk = QJsonDocument::fromJson(QJsonDocument(state).toJson(QJsonDocument::Compact)).object();
    CHECK(w.restore(onDisk) && w.state() == state);
    CHECK(w.budgetIndex.contains("RU.73.Bugul%27minskiy%20Rayon"));
    w.reset(false, false, false, true);
    CHECK(w.pop == 0 && w.projects.size() == 4);
    for (const auto &nation : a.nations) {
        const auto cc = nation.code;
        auto pos = city(cc);
        CHECK(w.playable(pos));
        lot.line = {pos};
        CHECK(w.build(lot).isEmpty());
        CHECK(w.towns[w.projects.back().owner].nation == cc);
    }
    w.tick();
    CHECK(w.pop > 0);
    std::cout << "Continental geography, connections and saves passed\n";
}
