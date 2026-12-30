#include "chain.hpp"
#include "world.hpp"
#include <iostream>

#define CHECK(test)                                                                                          \
    do {                                                                                                     \
        if (!(test)) {                                                                                       \
            std::cerr << "Supply check " << __LINE__ << ": " #test "\n";                                     \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
namespace {
bool near(double a, double b) {
    return std::abs(a - b) < 1e-8;
}
Town fixture(const QString &code) {
    Town t;
    t.nation = code;
    t.pop = t.base = 1000;
    t.jobs = 480;
    t.services.fill(1);
    return t;
}
} // namespace
int main() {
    Terrain terrain;
    World world(terrain);
    SupplyChain real;
    real.advance(world);
    auto &poland = real.countries["PL"];
    CHECK(poland.foodMade > 0 && poland.timberMade > 0 && poland.goodsMade > 0 && poland.margin > 0);
    CHECK(near(poland.foodNeed, world.pop * .05) && poland.rail + poland.road > 0);
    CHECK(real.materialsKt > 0 && real.dividend(world, 0) > 0);
    std::cout << "Starting Polish food and goods coverage " << poland.foodFilled << " " << poland.goodsFilled
              << " materials kt " << real.materialsKt << "\n";
    auto seller = fixture("PL"), buyer = fixture("CZ");
    seller.units[Mill] = 1;
    seller.base = 1200;
    seller.crop = 1;
    seller.trees = 1;
    buyer.stock = .1;
    buyer.units[Mill] = 1; // High processing demand even with a reduced water supply.
    world.towns = {seller, buyer};
    world.plan = 50;
    world.graph.connections.clear();
    SupplyChain isolated;
    isolated.advance(world);
    CHECK(isolated.countries["PL"].exports == 0 && isolated.countries["CZ"].imports == 0);
    CHECK(isolated.penalty("CZ") > .04);
    world.graph.connections = {{0, 1, 1, 1, Rail}};
    SupplyChain ration, build, liquid;
    CHECK(ration.setOrder("CZ", SupplyChain::FoodFirst));
    CHECK(build.setOrder("CZ", SupplyChain::ConstructionFirst));
    CHECK(!ration.setOrder("PL", 4) && !ration.setOrder("unknown", 0));
    ration.advance(world);
    build.advance(world);
    CHECK(near(ration.countries["PL"].rail, 30));
    CHECK(near(ration.countries["CZ"].imports, 30) && near(ration.countries["PL"].exports, 30));
    CHECK(ration.countries["CZ"].foodFilled > build.countries["CZ"].foodFilled);
    CHECK(ration.penalty("CZ", 1) < isolated.penalty("CZ", 1));
    CHECK(ration.countries["PL"].margin > isolated.countries["PL"].margin);
    CHECK(
        near(ration.countries["PL"].foodMade,
             ration.countries["PL"].foodNeed + ration.countries["PL"].exports + ration.countries["PL"].food));
    SupplyChain exporting;
    CHECK(exporting.setOrder("PL", SupplyChain::ExportSurplus));
    world.graph.connections = {{0, 1, 1, 3, Road}};
    exporting.advance(world);
    CHECK(exporting.countries["PL"].exports > ration.countries["PL"].exports);
    CHECK(exporting.countries["PL"].foodFilled < 1.);
    world.graph.connections = {{0, 1, 1, 1, Ship}, {0, 1, 1, 1, Road}};
    world.towns[1].nation = "PL";
    world.plan = 0;
    liquid.advance(world);
    auto &internal = liquid.countries["PL"];
    CHECK(internal.exports == 0 && internal.imports == 0 && internal.ship > 0 && internal.road > 0);
    CHECK(internal.margin > 0 && liquid.materialsKt == 0);
    world.plan = 100;
    SupplyChain planned;
    CHECK(planned.setOrder("PL", SupplyChain::ConstructionFirst));
    planned.advance(world);
    CHECK(planned.countries["PL"].margin == 0 && planned.materialsKt > 0);
    const auto prior = planned.state();
    SupplyChain copy;
    CHECK(!copy.restore(prior, 1));
    CHECK(copy.restore(prior, 2) && copy.state() == prior);
    auto broken = prior;
    broken["depots"] = QJsonArray{QJsonArray{1, 1, -1, .1}};
    CHECK(!copy.restore(broken) && copy.state() == prior);
    ++world.month;
    planned.advance(world);
    copy.advance(world);
    CHECK(planned.state() == copy.state());
    world.replica = true;
    copy.advance(world);
    CHECK(copy.state() == planned.state());
    world.replica = false;
    CHECK(copy.restore({}) && copy.depot(0) == nullptr && copy.countries.isEmpty());
    world.towns[0].workforce = 0;
    world.towns[1].workforce = 0;
    copy.advance(world);
    CHECK(copy.materialsKt == 0 && copy.countries["PL"].foodMade == 0 && copy.countries["PL"].goodsMade == 0);
    std::cout << "Supply production, freight capacity, coexistence of planning and markets, restore and host "
                 "authority passed\n";
}
