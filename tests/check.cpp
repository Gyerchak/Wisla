#include "world.hpp"
#include <iostream>
#include <numeric>
#define CHECK(v)                                                                                             \
    do {                                                                                                     \
        if (!(v)) {                                                                                          \
            std::cerr << "Check failed, line " << __LINE__ << ": " #v "\n";                                  \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
int main() {
    QDir().mkpath("scratch");
    QElapsedTimer tm;
    tm.start();
    Terrain m;
    World w(m);
    auto print = [&](QString tag) {
        std::cout << tag.toStdString() << "  " << tm.restart() << "ms  pop " << w.pop << " trips "
                  << w.passengers << " tonnes " << w.cargo << " edges " << w.graph.edges.size() << std::endl;
    };
    print("load");
    CHECK(w.towns.size() == 3203 && w.pop == 37242958);
    CHECK(w.projects.size() == 4 && w.passengers > 0 && w.cargo > 0);
    housing::Stock national;
    int surveyed = 0, affected = 0;
    for (const auto &t : w.towns) {
        CHECK(t.statistical);
        CHECK(t.stockHomes.floors >= t.stockHomes.buildings);
        CHECK(t.stockHomes.capacity() == t.homes);
        CHECK(std::accumulate(t.occupancy.residents.begin(), t.occupancy.residents.end(),
                              t.occupancy.displaced) == qRound(t.pop));
        national += t.stockHomes;
        surveyed += t.surveyed;
        affected += t.occupancy.affectedTotal();
    }
    std::cout << "National dwellings " << national.dwellings() << " buildings " << national.buildings
              << " floors " << national.floors << " capacity " << national.capacity() << " affected "
              << affected << std::endl;
    CHECK(surveyed == 3203 && national.dwellings() == 16162234 && national.buildings == 7102211);
    CHECK(affected > 0 && affected < w.pop);
    for (auto &p : w.projects) {
        qInfo() << p.ref << length(p.line) << p.people << p.freight;
        CHECK(p.people > 0 && length(p.line) > 600000);
    }
    int kr = w.find("Kraków"), wa = w.find("Warszawa");
    P a = w.towns[wa].pos, b = w.towns[kr].pos;
    CHECK(m.inside(a) && m.inside(b) && !m.inside(P(100000, 100000)));
    CHECK(m.land(a).z > 60 && m.land(a).z < 220 && m.land(b).z > 150);
    CHECK(w.towns[wa].access > 0 && w.towns[kr].access > 0);
    CHECK(w.towns[wa].structures == 164825 && w.towns[wa].residentialArea > 0);
    double normal = w.projects[1].capacity;
    w.projects[1].service = 2;
    w.assess();
    CHECK(w.projects[1].capacity > normal);
    double natural = 0;
    for (auto &t : w.towns)
        natural += t.natural;
    w.tick();
    CHECK(std::abs(w.change - natural - w.netAbroad) < .001);
    for (int i = 0; i < 119; i++)
        w.tick();
    print("120 months");
    CHECK(std::isfinite(w.pop) && w.pop > 30000000 && w.pop < 50000000);
    CHECK(w.save("scratch/test.json"));
    auto saved = w.state();
    w.reset(false);
    CHECK(w.pop == 0 && w.passengers == 0);
    CHECK(std::all_of(w.towns.begin(), w.towns.end(), [](const Town &t) {
        return t.stockHomes.capacity() == 0 && t.stockHomes.buildings == 0;
    }));
    CHECK(w.load("scratch/test.json"));
    CHECK(saved == w.state());
    print("round trip");
    w.reset(false);
    Project sample;
    sample.line = {a};
    sample.kind = Housing;
    sample.style = 3;
    sample.floors = 9;
    CHECK(w.build(sample).isEmpty());
    int id = w.projects.back().owner;
    auto &district = w.towns[id];
    auto design = housing::design(3, 9);
    CHECK(district.homes == design.capacity() && district.stockHomes.floors == 9);
    district.pop = district.homes + 6;
    w.assess();
    CHECK(district.occupancy.affectedTotal() > 6 && district.occupancy.penalty > 0);
    CHECK(w.save("scratch/floors.json"));
    auto state = w.state();
    CHECK(w.load("scratch/floors.json") && w.state() == state && w.projects.back().storeys() == 9);
    CHECK(w.towns[id].stockHomes.capacity() == design.capacity());
    auto legacy = state;
    auto projects = legacy["projects"].toArray();
    auto rec = projects.last().toArray();
    rec[7] = 31;
    projects[0] = rec;
    legacy["projects"] = projects;
    auto saveFixture = [&] {
        QFile f("scratch/housing-version.json");
        return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(legacy).toJson()) > 0;
    };
    CHECK(saveFixture() && !w.load("scratch/housing-version.json") && w.state() == state);
    legacy["version"] = 2;
    rec.removeLast();
    projects[0] = rec;
    legacy["projects"] = projects;
    CHECK(saveFixture() && w.load("scratch/housing-version.json") && w.projects.back().storeys() == 2);
    CHECK(w.erase(4) && w.towns[id].occupancy.displaced > 0 && w.towns[id].homes == 0);
    w.reset(false);
    Project p;
    p.line = {a, b};
    p.kind = Road;
    CHECK(w.build(p).isEmpty());
    CHECK(w.projects.size() == 5);
    p.line = {a};
    p.kind = Housing;
    p.scale = 3;
    CHECK(w.build(p).isEmpty());
    p.line = {a + P(50, 0)};
    p.kind = Office;
    CHECK(w.build(p).isEmpty());
    p.line = {b};
    p.kind = Housing;
    CHECK(w.build(p).isEmpty());
    for (int i = 0; i < 12; i++)
        w.tick();
    print("empty start");
    CHECK(w.pop > 0 && w.passengers > 0);
    CHECK(w.move(6, a + P(100, 0)));
    CHECK(w.erase(6));
    CHECK(!w.erase(0));
    CHECK(w.build(p) != "");
    p.line = {P(1000, 1000)};
    CHECK(w.build(p) != "");
    CHECK(w.save("scratch/test-empty.json"));
    saved = w.state();
    CHECK(w.load("scratch/test-empty.json"));
    CHECK(saved == w.state());
    w.plan = 100;
    w.tick();
    CHECK(w.invest == 0);
    w.plan = 0;
    w.tick();
    CHECK(w.materials > 0);
    auto &capitalRegion = w.budgets[w.towns[wa].gov[Region]];
    auto before = capitalRegion.cash;
    p.kind = Power;
    p.line = {a + P(140, 0)};
    CHECK(w.build(p).isEmpty());
    CHECK(capitalRegion.cash < before && w.towns[wa].services[0] == 1);
    p.kind = Pump;
    p.line = {a + P(175, 0)};
    CHECK(w.build(p).isEmpty());
    CHECK(w.towns[wa].services[1] > .8);
    w.budgets[0].cash = 0;
    p.kind = Rail;
    p.line = {a, b};
    auto count = w.projects.size();
    CHECK(!w.build(p).isEmpty());
    CHECK(w.projects.size() == count);
    CHECK(!w.load("scratch/missing.json"));
    CHECK(w.projects.size() == count);
    print("success");
}
