#include "simulation.hpp"
#include <iostream>
#define CHECK(v)                                                                                             \
    do {                                                                                                     \
        if (!(v)) {                                                                                          \
            std::cerr << "City simulation check failed " << __LINE__ << " " #v "\n";                         \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
int main() {
    Terrain terrain;
    World world(terrain);
    const int first = world.find("Warszawa"), second = world.find("Kraków");
    CHECK(first >= 0 && second >= 0);
    auto &a = world.towns[first];
    auto &b = world.towns[second];
    const int id = a.gov[Local], other = b.gov[Local];
    CitySimulation sim, control;
    CHECK(!sim.advance(world, -1) && !sim.advance(world, a.gov[Region]));
    CHECK(sim.restore(sim.state()));
    const auto initial = world.state();
    CHECK(sim.advance(world, id));
    CHECK(initial == world.state());
    auto one = sim.state();
    CHECK(!sim.advance(world, id) && one == sim.state());
    b.pop *= 3;
    b.services.fill(0);
    b.exported = 1e6;
    CHECK(control.advance(world, id) && one == control.state());
    CHECK(control.advance(world, other) && control.area != sim.area);
    CHECK(sim.commuteMinutes > 0 && sim.workforce > 0 && sim.delivery > 0);
    world.month += 3;
    CitySimulation restored;
    CHECK(restored.restore(QJsonDocument::fromJson(QJsonDocument(one).toJson()).object()));
    CHECK(sim.advance(world, id));
    for (int m = 1; m <= 3; ++m) {
        world.month = m;
        CHECK(restored.advance(world, id));
    }
    CHECK(restored.state() == sim.state());
    CHECK(sim.state()["history"].toArray().size() == 4);
    auto bad = sim.state();
    bad["backlog"] = -1;
    CHECK(!restored.restore(bad) && restored.state() == sim.state());
    world.month = 2;
    CHECK(!sim.advance(world, id));
    world.month = 4;
    a.base = 0;
    a.pop = 1000;
    a.homes = 1000;
    a.jobs = 500;
    a.activity = 20;
    a.exported = 25;
    a.units.fill(0);
    a.services.fill(1);
    sim.reset();
    CHECK(sim.advance(world, id));
    CHECK(sim.backlog > 0);
    Project road;
    road.kind = Road;
    road.line = {a.pos, a.pos + P(20000, 0)};
    road.payer = other;
    world.projects.push_back(road);
    control.reset();
    CHECK(control.advance(world, id) && control.state() == sim.state());
    world.projects.back().payer = id;
    control.reset();
    CHECK(control.advance(world, id));
    CHECK(control.commuteMinutes < sim.commuteMinutes && control.delivery > sim.delivery &&
          control.workforce > sim.workforce);
    a.services.fill(0);
    sim.reset();
    CHECK(sim.advance(world, id) && sim.workforce < control.workforce);
    world.month = 10000;
    CHECK(sim.advance(world, id) && sim.state()["history"].toArray().size() == 1);
    std::cout
        << "Owner simulation, locality, calendar, road capacity, service loss and state restore passed\n";
}
