#include "chain.hpp"
#include "world.hpp"
#include <QJsonArray>
#include <cmath>

namespace {
using Country = SupplyChain::Country;
using Depot = SupplyChain::Depot;

struct Work {
    Country *country = nullptr;
    double demand = 0, orders = 0, plant = 0;
    // Incoming freight can be used this month but cannot be forwarded again.
    Depot available;
};

double shortage(double food, double goods) {
    return .09 * (1 - food) + .03 * (1 - goods);
}

double fill(double delivered, double needed) {
    return needed > 0 ? std::clamp(delivered / needed, 0., 1.) : 1.;
}

void produce(const Town &t, Depot &d, Work &work, double harvest) {
    Country &c = *work.country;
    // Model existing production from the June baseline, so an empty start needs new plants.
    const double labour = t.workforce * std::min(1., (t.pop + .25 * t.activity) / std::max(1., t.jobs * 1.8));
    const double power = .45 + .55 * t.services[0];
    const double water = (.5 + .5 * t.services[1]) * std::min(1., t.stock) * t.quality;
    const double food =
        labour * harvest * (.5 + .5 * power) * water *
        (t.base * (.049 + .024 * t.crop + (t.rural ? .018 : 0)) + t.units[Farm] * (110 + 510 * t.crop));
    const double timber = labour * (.65 + .35 * power) *
                          (t.base * (.009 + .026 * t.trees) + t.units[Mill] * (50 + 750 * t.trees));
    work.demand = t.pop * .05;
    work.orders = t.pop * .007;
    work.plant = labour * power * (.6 + .4 * water) * (t.base * .0095 + t.units[Mill] * 430);
    c.foodNeed += work.demand;
    c.goodsNeed += work.orders;
    c.foodMade += food;
    c.timberMade += timber;
    d.food = .96 * d.food + food;
    d.timber = .99 * d.timber + timber;
    d.goods *= .995;
    // Mills keep their input stock before a train can collect the balance.
    double keep = c.order == SupplyChain::ExportSurplus ? .65 : 1.;
    if (c.order == SupplyChain::FoodFirst)
        keep = 1.35;
    work.available.food = std::max(0., d.food - work.demand * keep);
    work.available.timber = std::max(0., d.timber - work.plant * 1.25 * keep);
    work.available.goods = std::max(0., d.goods - work.orders * keep);
}

void ship(const Movement &link, Depot &source, Depot &dest, Work &from, Work &to, int days, double market) {
    auto &sender = *from.country;
    auto &receiver = *to.country;
    // The route solver already included service level, local delivery and bottlenecks.
    const double capacity = link.goods * days;
    double left = capacity;
    auto send = [&](double &available, double &stock, double &arrival, double target) {
        const double tons = std::min({left, available, std::max(0., target - arrival)});
        left -= tons;
        available -= tons;
        stock -= tons;
        arrival += tons;
    };
    auto food = [&] {
        send(from.available.food, source.food, dest.food,
             to.demand * (receiver.order == SupplyChain::FoodFirst ? 2 : 1.3));
    };
    auto wood = [&] { send(from.available.timber, source.timber, dest.timber, to.plant * 1.25); };
    auto goods = [&] {
        send(from.available.goods, source.goods, dest.goods,
             to.orders * (receiver.order == SupplyChain::ConstructionFirst ? 2 : 1.2));
    };
    switch (receiver.order) {
    case SupplyChain::ConstructionFirst:
        goods();
        wood();
        food();
        break;
    case SupplyChain::FoodFirst:
        food();
        goods();
        wood();
        break;
    default:
        if (dest.food < to.demand) {
            food();
            wood();
            goods();
        } else {
            wood();
            goods();
            food();
        }
    }
    const double used = capacity - left;
    if (link.mode == Rail)
        sender.rail += used;
    else if (link.mode == Ship)
        sender.ship += used;
    else
        sender.road += used;
    if (&sender != &receiver) {
        sender.exports += used;
        receiver.imports += used;
        // External buyers pay a margin out of the private market, never the public treasury.
        sender.margin += used * market * receiver.price * .000032;
    }
}

void consume(Depot &d, Work &work, double plan) {
    auto &c = *work.country;
    const double manufactured = std::min(work.plant, d.timber / 1.25);
    d.timber -= manufactured * 1.25;
    d.goods += manufactured;
    c.goodsMade += manufactured;
    // Construction priority may divert part of household supply, with a visible shortage cost.
    double protectedStock = c.order == SupplyChain::ConstructionFirst ? .72 : 1.;
    const double buildingShare = c.order == SupplyChain::ConstructionFirst ? .95
                                 : c.order == SupplyChain::ExportSurplus   ? .12
                                                                           : .55;
    const double works = std::max(0., d.goods - work.orders * protectedStock) * plan * buildingShare;
    d.goods -= works;
    c.materialsKt += works / 1000.;
    const double food = std::min(work.demand, d.food);
    const double goods = std::min(work.orders, d.goods);
    d.food -= food;
    d.goods -= goods;
    c.foodFilled += food;
    c.goodsFilled += goods;
    d.shortage = shortage(fill(food, work.demand), fill(goods, work.orders));
    c.margin += (food * .000012 + goods * .000042) * c.price * (1 - plan);
    // Cold stores hold two months of rations. Limit depots to a few months' supply.
    d.food = std::min(d.food, 2 * work.demand + .01);
    d.timber = std::min(d.timber, 5 * work.plant + .01);
    d.goods = std::min(d.goods, 3 * std::max(work.orders, work.plant) + .01);
    d.food = std::max(d.food, 0.);
    d.timber = std::max(d.timber, 0.);
    d.goods = std::max(d.goods, 0.);
    c.food += d.food;
    c.timber += d.timber;
    c.goods += d.goods;
}

bool validCode(const QString &code) {
    return code.size() == 2 && code[0] >= 'A' && code[0] <= 'Z' && code[1] >= 'A' && code[1] <= 'Z';
}
} // namespace

void SupplyChain::reset() {
    countries.clear();
    stores.clear();
    materialsKt = 0;
}

bool SupplyChain::setOrder(const QString &code, int order) {
    if (!validCode(code) || order < Balanced || order > ExportSurplus)
        return false;
    countries[code].order = order;
    return true;
}

void SupplyChain::advance(const World &world) {
    if (world.replica)
        return;
    const auto date = QDate(2026, 6, 1).addMonths(world.month);
    constexpr double harvests[]{.88, .9, .98, 1., 1., 1.02, 1.12, 1.2, 1.18, 1.05, .94, .88};
    const double harvest = harvests[date.month() - 1];
    auto planned = [&](size_t i) { return world.allocation(world.towns[i].nation) * .01; };
    materialsKt = 0;
    stores.resize(world.towns.size());
    std::vector<Work> work(stores.size());
    for (const auto &town : world.towns)
        if (!countries.contains(town.nation))
            countries.insert(town.nation, {});
    for (auto &c : countries) {
        const int order = c.order;
        const double price = c.price;
        c = {};
        c.order = order;
        c.price = price;
        c.foodFilled = c.goodsFilled = 0;
    }
    for (size_t i = 0; i < work.size(); i++) {
        const auto &t = world.towns[i];
        work[i].country = &countries[t.nation];
        produce(t, stores[i], work[i], harvest);
    }
    for (const auto &connection : world.graph.connections) {
        if (connection.from < 0 || connection.to < 0 || connection.from == connection.to ||
            size_t(connection.from) >= stores.size() || size_t(connection.to) >= stores.size() ||
            !(connection.goods > 0))
            continue;
        ship(connection, stores[connection.from], stores[connection.to], work[connection.from],
             work[connection.to], date.daysInMonth(), 1 - planned(connection.from));
    }
    for (size_t i = 0; i < work.size(); i++)
        consume(stores[i], work[i], planned(i));
    for (auto &c : countries) {
        c.foodFilled = fill(c.foodFilled, c.foodNeed);
        c.goodsFilled = fill(c.goodsFilled, c.goodsNeed);
        const double target = std::clamp(1 + .9 * (1 - c.foodFilled) + .6 * (1 - c.goodsFilled) -
                                             .15 * std::min(1., c.food / std::max(1., c.foodNeed)),
                                         .85, 2.5);
        c.price += .25 * (target - c.price);
        materialsKt += c.materialsKt;
    }
}

double SupplyChain::dividend(const World &world, int id) const {
    if (id < 0 || size_t(id) >= world.budgets.size() || world.budgets[id].tier != State)
        return 0;
    if (!world.continental) {
        if (id != 0)
            return 0;
        double total = 0;
        for (const auto &c : countries)
            total += c.margin;
        return total * .15;
    }
    auto it = countries.constFind(world.budgets[id].code);
    return it == countries.cend() ? 0. : it->margin * .15;
}
double SupplyChain::penalty(const QString &nation, int townIndex) const {
    if (const auto *stock = depot(townIndex))
        return stock->shortage;
    auto it = countries.constFind(nation);
    return it == countries.cend() ? 0. : shortage(it->foodFilled, it->goodsFilled);
}
const SupplyChain::Depot *SupplyChain::depot(int i) const {
    return i >= 0 && size_t(i) < stores.size() ? &stores[i] : nullptr;
}

namespace {
// Array order is part of the save format. Do not iterate over object memory.
constexpr std::array countryFields{&Country::food,        &Country::timber,      &Country::goods,
                                   &Country::foodMade,    &Country::timberMade,  &Country::goodsMade,
                                   &Country::foodNeed,    &Country::goodsNeed,   &Country::foodFilled,
                                   &Country::goodsFilled, &Country::imports,     &Country::exports,
                                   &Country::rail,        &Country::road,        &Country::ship,
                                   &Country::margin,      &Country::materialsKt, &Country::price};
bool inBounds(QJsonValue v, double upper) {
    return v.isDouble() && std::isfinite(v.toDouble()) && v.toDouble() >= 0 && v.toDouble() <= upper;
}
} // namespace
QJsonObject SupplyChain::state() const {
    QJsonObject ledgers;
    for (auto it = countries.cbegin(); it != countries.cend(); ++it) {
        QJsonArray fields{it->order};
        for (auto ptr : countryFields)
            fields.append(it.value().*ptr);
        ledgers.insert(it.key(), fields);
    }
    QJsonArray depots;
    for (const auto &d : stores)
        depots.append(QJsonArray{d.food, d.timber, d.goods, d.shortage});
    return {{"version", 1}, {"countries", ledgers}, {"depots", depots}};
}

bool SupplyChain::restore(const QJsonObject &data, int maxTowns) {
    if (data.isEmpty()) {
        reset();
        return true;
    }
    if (data["version"] != 1 || !data["countries"].isObject() || !data["depots"].isArray())
        return false;
    const auto ledgers = data["countries"].toObject();
    const auto depots = data["depots"].toArray();
    if (ledgers.size() > 128 || depots.size() > std::min(maxTowns, 100000) ||
        (!depots.isEmpty() && ledgers.isEmpty()))
        return false;
    SupplyChain next;
    for (auto it = ledgers.begin(); it != ledgers.end(); ++it) {
        const auto row = it.value().toArray();
        if (row.size() != 1 + int(countryFields.size()) || !next.setOrder(it.key(), row[0].toInt(-1)))
            return false;
        auto &c = next.countries[it.key()];
        int index = 1;
        for (auto ptr : countryFields) {
            if (!inBounds(row[index], 1e11))
                return false;
            c.*ptr = row[index++].toDouble();
        }
        if (c.price < .84 || c.price > 2.51 || c.foodFilled > 1 || c.goodsFilled > 1)
            return false;
        next.materialsKt += c.materialsKt;
    }
    next.stores.reserve(depots.size());
    for (auto value : depots) {
        const auto d = value.toArray();
        if (d.size() != 4 || !inBounds(d[0], 1e9) || !inBounds(d[1], 1e9) || !inBounds(d[2], 1e9) ||
            !inBounds(d[3], .121))
            return false;
        next.stores.push_back({d[0].toDouble(), d[1].toDouble(), d[2].toDouble(), d[3].toDouble()});
    }
    *this = std::move(next);
    return true;
}
