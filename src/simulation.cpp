#include "world.hpp"
#include <numbers>
#include <numeric>
#include <queue>
namespace {
struct Snap {
    double away = 1e12, along = 0;
    P point;
};
Snap nearestSegment(P p, const Line &line, const vector<double> &accu) {
    Snap r;
    for (int j = 1; j < line.size(); j++) {
        auto a = line[j - 1], b = line[j];
        if (p.x() < std::min(a.x(), b.x()) - r.away || p.x() > std::max(a.x(), b.x()) + r.away ||
            p.y() < std::min(a.y(), b.y()) - r.away || p.y() > std::max(a.y(), b.y()) + r.away)
            continue;
        P q = project(p, a, b);
        if (double d = dist(q, p); d < r.away)
            r = {d, accu[j - 1] + dist(q, a), q};
    }
    return r;
}
double cap(const Project &p) {
    return (p.kind == Road   ? 17500
            : p.kind == Rail ? 34000
                             : 2000) *
           p.scale * std::array{.55, 1., 1.65}[p.service];
}
void terrainStats(Town &t, const Terrain &map) {
    auto l = map.land(t.pos, 32);
    t.crop = l.crop;
    t.trees = l.tree;
    t.river = l.water;
    t.grade = l.z;
    for (P d : {P(1200, 0), P(-1200, 0), P(0, 1200), P(0, -1200)}) {
        auto n = map.land(t.pos + d, 32);
        t.crop += n.crop;
        t.trees += n.tree;
        t.river += n.water;
    }
    t.crop /= 5;
    t.trees /= 5;
    t.river /= 5;
}
} // namespace
void FlowGraph::build(const vector<Town> &towns, const vector<Project> &list) {
    nodes.clear();
    edges.clear();
    for (auto &t : towns)
        nodes.push_back(t.pos);
    auto node = [&](P p, double radius) {
        int id = -1;
        for (int i = 0; i < int(nodes.size()); ++i)
            if (double d = dist(nodes[i], p); d < radius) {
                id = i;
                radius = d;
            }
        if (id >= 0)
            return id;
        nodes.push_back(p);
        return int(nodes.size() - 1);
    };
    vector<std::pair<int, int>> ends(list.size());
    for (int i = 0; i < int(list.size()); i++)
        if (route(list[i].kind) && !list[i].municipal) {
            const auto &l = list[i].line;
            ends[i] = {node(l.first(), 25), node(l.last(), 25)};
        }
    for (int i = 0; i < int(list.size()); i++) {
        const auto &r = list[i];
        if (!route(r.kind) || r.municipal)
            continue;
        vector<double> accu(r.line.size());
        for (int j = 1; j < r.line.size(); j++)
            accu[j] = accu[j - 1] + dist(r.line[j - 1], r.line[j]);
        const double len = accu.back();
        vector<std::pair<double, int>> stops{{0, ends[i].first}, {len, ends[i].second}};
        for (int j = 0; j < int(nodes.size()); j++) {
            if (j == ends[i].first || j == ends[i].second)
                continue;
            bool town = j < int(towns.size());
            double radius =
                town ? (r.original ? (r.kind == Road ? 11000 : 4000) : clamp(len * .09, 550., 6000.)) : 30;
            if (town && towns[j].rural)
                radius *= .45;
            auto snap = nearestSegment(nodes[j], r.line, accu);
            if (snap.away > radius)
                continue;
            if (r.kind == Ship && std::min(snap.along, len - snap.along) > 500)
                continue;
            if (town) {
                // Local access is a transfer cost, not a detour of the main line.
                int q = int(nodes.size());
                nodes.push_back(snap.point);
                edges.push_back({j, q, -1, .3 + snap.away * .002});
                stops.emplace_back(snap.along, q);
            } else
                stops.emplace_back(snap.along, j);
        }
        std::sort(stops.begin(), stops.end());
        for (int k = 1; k < int(stops.size()); k++) {
            auto [s, a] = stops[k - 1];
            auto [t, b] = stops[k];
            if (a != b)
                edges.push_back({a, b, i, std::max(.001, (t - s) * .001)});
        }
    }
    adj.assign(nodes.size(), {});
    for (int i = 0; i < int(edges.size()); i++) {
        adj[edges[i].a].push_back(i);
        adj[edges[i].b].push_back(i);
    }
}
void FlowGraph::flow(vector<Town> &towns, vector<Project> &list) {
    for (auto &t : towns) {
        t.access = t.activity = t.exported = 0;
    }
    for (auto &p : list) {
        p.people = p.freight = 0;
        p.capacity = cap(p);
    }
    for (auto &e : edges)
        e.load = e.tons = 0;
    using Pair = std::pair<double, int>;
    vector<double> time(nodes.size());
    vector<int> prev(nodes.size());
    // Retain every itinerary until aggregate demand is known, then ration capacity
    // using the busiest section along its actual path. No unserved trip earns income.
    struct Request {
        int from;
        double people, tons, access;
        vector<int> path;
    };
    vector<Request> requests;
    // District flows use nearby centres. Major hubs also exchange long-haul trips.
    for (int i = 0; i < int(towns.size()); i++) {
        auto &t = towns[i];
        if (adj[i].empty())
            continue;
        std::fill(time.begin(), time.end(), 1e12);
        time[i] = 0;
        prev[i] = -1;
        std::priority_queue<Pair, vector<Pair>, std::greater<Pair>> q;
        q.emplace(0, i);
        int targets = 0;
        bool hub = t.pop >= 80000;
        while (!q.empty() && (targets < 12 || hub)) {
            auto [d, n] = q.top();
            q.pop();
            if (d != time[n])
                continue;
            if (n != i && n < int(towns.size()) && towns[n].pop >= 50 &&
                (targets < 12 || towns[n].pop >= 80000)) {
                auto &dest = towns[n];
                targets++;
                double reach = 1 / (1 + d / 34.);
                double access = reach * std::min(1., .18 + dest.pop / 42000.);
                double people =
                    .014 * std::sqrt(t.pop * dest.pop) * reach * (1 + .15 * std::min(t.units[Station], 4.));
                double tons = t.delivery *
                              (t.pop * .0007 + t.units[Mill] * 45 + t.units[Farm] * (12 + 55 * t.crop)) *
                              reach;
                requests.push_back({i, people, tons, access, {}});
                for (int u = n; u != i;) {
                    requests.back().path.push_back(prev[u]);
                    auto &e = edges[prev[u]];
                    e.load += people;
                    e.tons += tons;
                    u = e.a == u ? e.b : e.a;
                }
            }
            for (int idx : adj[n]) {
                auto &e = edges[idx];
                int next = e.a == n ? e.b : e.a;
                double speed = e.project < 0                  ? 32
                               : list[e.project].kind == Rail ? 145
                               : list[e.project].kind == Ship ? 30
                               : list[e.project].scale == 1   ? 55
                                                              : 100;
                if (e.project >= 0)
                    speed *= std::array{.85, 1., 1.08}[list[e.project].service];
                double alt = d + e.km * 60 / speed;
                if (alt < time[next]) {
                    time[next] = alt;
                    prev[next] = idx;
                    q.emplace(alt, next);
                }
            }
        }
    }
    vector<double> capacity(edges.size(), 1.);
    for (auto &p : list) {
        p.served = 1;
        p.peak = 0;
    }
    for (int idx = 0; idx < int(edges.size()); idx++) {
        auto &e = edges[idx];
        if (e.project < 0)
            continue;
        auto &p = list[e.project];
        p.people = std::max(p.people, e.load);
        p.freight = std::max(p.freight, e.tons);
        capacity[idx] = std::min(1., p.capacity / std::max(1., e.load + 2 * e.tons));
        p.peak = std::max(p.peak, (e.load + 2 * e.tons) / p.capacity);
        p.served = std::min(p.served, capacity[idx]);
    }
    for (auto &r : requests) {
        double delivered = 1;
        for (int i : r.path)
            delivered = std::min(delivered, capacity[i]);
        auto &t = towns[r.from];
        t.activity += r.people * delivered;
        t.exported += r.tons * delivered;
        t.access += r.access * delivered;
    }
    for (auto &t : towns)
        t.access = 1 - std::exp(-t.access * .55);
}
void World::reset(bool existing, bool network, bool client) {
    shared = network;
    replica = client;
    foreign.clear();
    graph = {};
    settled = existing;
    towns.clear();
    projects.clear();
    history.clear();
    month = 0;
    costIndex = 1;
    plan = 50;
    materials = shared ? 2500 : 500;
    home = 0;
    change = netAbroad = invest = 0;
    auto stock = readJson("geography/stock.json").object();
    for (QString part : {"cities", "rural"}) {
        for (auto v : readJson("settlements/" + part + ".json").array()) {
            auto o = v.toObject();
            Town t;
            t.name = o["name"].toString();
            t.code = o["teryt"].toString();
            t.province = o["province"].toString();
            t.pos = {o["x"].toDouble(), o["y"].toDouble()};
            t.rural = part == "rural";
            if (existing) {
                t.pop = t.base = o["pop"].toDouble();
                auto survey = stock[t.code.left(4)].toObject();
                t.residentialArea = survey["resArea"].toDouble();
                t.workArea = survey["jobArea"].toDouble();
                t.structures = survey["count"].toInt();
                t.natural = (o["births"].toDouble() - o["deaths"].toDouble()) / 6.;
                t.outflow = o["departures"].toDouble() / 6.;
                t.inflow = o["arrivals"].toDouble() / 6.;
                t.foreign = (o["immigrants"].toDouble() - o["emigrants"].toDouble()) / 6.;
            }
            terrainStats(t, map);
            towns.push_back(t);
        }
    }
    if (shared) {
        for (auto entry : readJson(":/international/cities.json").array()) {
            auto o = entry.toObject();
            Town t;
            t.name = o["name"].toString();
            t.province = o["country"].toString();
            t.code = o["code"].toString();
            t.pos = {o["x"].toDouble(), o["y"].toDouble()};
            if (existing)
                t.pop = t.base = o["pop"].toDouble();
            auto &shape = foreign[t.code];
            shape.name = t.name;
            shape.county = t.province;
            for (auto ring : o["rings"].toArray())
                shape.boundary.addPolygon(geometry(ring.toArray()));
            shape.bounds = shape.boundary.boundingRect();
            terrainStats(t, map);
            towns.push_back(t);
        }
    }
    fixedTowns = int(towns.size());
    if (existing)
        initHousing();
    initBudgets();
    for (auto v : readJson("transport/links.json").array()) {
        auto o = v.toObject();
        Project p;
        p.kind = o["mode"] == "rail" ? Rail : Road;
        p.scale = p.kind == Road ? 3 : 2;
        p.ref = o["ref"].toString();
        p.line = geometry(o["points"].toArray());
        p.original = true;
        projects.push_back(p);
    }
    // Route excess water to the steepest lower neighbour within 25 km.
    for (auto &a : towns) {
        double best = 0;
        for (int i = 0; i < int(towns.size()); i++) {
            auto &b = towns[i];
            if (b.grade >= a.grade)
                continue;
            double d = dist(a.pos, b.pos);
            if (d < 25000 && (a.grade - b.grade) / std::max(1., d) > best) {
                best = (a.grade - b.grade) / std::max(1., d);
                a.downstream = i;
            }
        }
    }
    rebuild();
    history.push_back(pop);
}
int World::find(QString name) const {
    for (int i = 0; i < int(towns.size()); i++)
        if (towns[i].name == name)
            return i;
    return -1;
}
int World::nearest(P pos, double limit) const {
    int best = -1;
    for (int i = 0; i < int(towns.size()); i++)
        if (double d = dist(pos, towns[i].pos); d < limit) {
            best = i;
            limit = d;
        }
    return best;
}
int World::found(P pos) {
    if (!dryLand(pos))
        return -1;
    const auto gov = location(pos);
    if (int i = nearest(pos, 500); i >= 0 && towns[i].gov == gov)
        return i;
    Town t;
    t.name = QString("Nowa Osada %1").arg(towns.size() + 1);
    t.pos = pos;
    t.gov = gov;
    t.province = budgets[gov[Region]].name;
    terrainStats(t, map);
    towns.push_back(t);
    return int(towns.size() - 1);
}
void World::rebuild(bool topology) {
    for (auto &t : towns) {
        t.units.fill(0);
        t.publicHomes = {};
    }
    for (auto &p : projects)
        if (!route(p.kind)) {
            auto &t = towns.at(p.owner);
            if (p.kind == Housing) {
                const auto block = housing::design(p.style, p.storeys());
                for (int i = 0; i < 4; i++)
                    p.unitStart[i] = t.baseHomes.units[i] + t.publicHomes.units[i];
                t.publicHomes += block;
                t.units[Housing] += block.dwellings();
            } else {
                t.units[p.kind] += p.kind == Office ? p.storeys() / 2. : p.scale;
            }
        }
    for (auto &p : projects)
        p.municipal = shared && route(p.kind) && budgets[p.payer].tier == Local;
    if (!replica && (topology || towns.size() > graph.nodes.size()))
        graph.build(towns, projects);
    assess();
}
void World::assess() {
    if (!replica)
        graph.flow(towns, projects);
    pop = passengers = cargo = 0;
    for (auto &b : budgets)
        b.residents = 0;
    for (auto &t : towns) {
        auto &u = t.units;
        for (int id : t.gov)
            budgets[id].residents += t.pop;
        const int tax = taxRate(t);
        const double countyServices = budgets[t.gov[County]].effectiveness();
        const double nationalServices = budgets[0].effectiveness();
        t.stockHomes = t.baseHomes;
        t.stockHomes += t.publicHomes;
        t.stockHomes += housing::privateStock(int(t.privateHomes), !t.rural);
        t.occupancy = housing::occupy(t.stockHomes, qRound(t.pop));
        double intensity = t.workArea ? clamp((t.workArea / t.base - 11.) * .007, -.035, .09) : 0.;
        t.homes = t.stockHomes.capacity();
        t.jobs = t.base * ((t.rural ? .395 : .498) + intensity) + t.privateJobs + u[Office] * 24 +
                 u[Mill] * 125 + u[Farm] * 22 + u[Station] * 32;
        double d = std::max(100., t.pop);
        for (int k = Power; k <= Signal; k++) {
            double added = u[k] * std::array{48000., 18000., 21000., 24000., 60000.}[k - Power];
            double base = t.base * (k == Heat ? .92 : 1.04);
            auto tier = (k == Power || k == Signal) ? Region : Local;
            t.services[k - Power] = std::min(1., (base + added) * budgets[t.gov[tier]].effectiveness() / d);
        }
        for (int k = 1; k < 5; k++)
            t.services[k] *= .18 + .82 * t.services[0];
        t.services[1] *= std::min(1., t.stock * 1.4) * t.quality;
        double jobs = std::min(1., t.jobs * t.workforce / (d * .5));
        t.rent = clamp(.65 + .4 * t.access + 3.1 * (t.pop / std::max(1., t.homes) - .87), .45, 2.4);
        t.wage = clamp(.85 + .13 * t.access + .33 * (t.jobs / (d * .5) - .86), .65, 1.9);
        double amenities = std::accumulate(t.services.begin(), t.services.end(), 0.) / 5;
        double park = std::min(.08, u[Park] * 150 / d);
        double industrial = std::min(.18, u[Mill] * 18 / d);
        t.appeal =
            clamp(.24 * jobs + .25 * amenities + .15 * t.access + .17 * std::min(1., t.homes / d) +
                      .11 * t.quality + .08 * t.trees + park - industrial + .15 * (countyServices - 1) +
                      .1 * (nationalServices - 1) - (tax - 18) * .006 + .07 * (t.wage - t.rent),
                  0., 1.);
        t.appeal = std::max(0., t.appeal - t.occupancy.penalty);
        pop += t.pop;
        passengers += t.activity;
        cargo += t.exported;
    }
}
void World::tick() {
    if (replica)
        return;
    const double planned = plan * .01;
    const double before = pop;
    double leaving = 0, weights = 0, ore = 0;
    for (auto &b : budgets)
        b.revenue = b.services = b.maintenance = 0;
    vector<double> weight(towns.size()), runoff(towns.size()), waste(towns.size());
    netAbroad = invest = 0;
    for (int i = 0; i < int(towns.size()); i++) {
        auto &t = towns[i];
        auto &u = t.units;
        const int tax = taxRate(t);
        collect(t);
        ore +=
            t.workforce * t.delivery * (u[Mill] * 3 + u[Farm] * (.35 + t.crop)) * (.3 + .7 * t.services[0]);
        // Monthly water balance in normalized catchment units.
        const double season = std::cos((month + 1) * std::numbers::pi / 6.);
        double demand = t.pop / std::max(2000., t.base + u[Pump] * 12000.);
        t.stock = clamp(t.stock + .031 + .04 * t.river + .014 * season - .032 * demand, 0., 1.4);
        double pollution =
            .08 * (1 - t.services[2]) * std::min(1., demand) + .012 * u[Mill] / (1 + u[Sewage]);
        t.quality = clamp(t.quality + .028 * t.services[2] - .004 - pollution, .05, 1.);
        if (t.downstream >= 0) {
            double flow = std::max(0., t.stock - 1.) * .22;
            t.stock -= flow;
            runoff[t.downstream] += flow;
            waste[t.downstream] += pollution * .15;
        }
        // Private capital and public allocation can both operate in the same month.
        const double growth = clamp((t.appeal - .38) * 2, 0., 1.5);
        double investment =
            (1 - planned) * growth * t.pop * .0007 * clamp((32 - tax) / 14., 0., 1.5) / costIndex;
        t.privateHomes += investment * t.rent * clamp(1.12 - t.homes / std::max(1., t.pop), 0., 1.);
        t.privateJobs += investment / t.wage * clamp(.58 - t.jobs / std::max(1., t.pop), 0., 1.);
        invest += investment;
        double out =
            std::min(t.pop * .02, (t.base > 0 ? t.outflow : t.pop * .002) * clamp(1.7 - t.appeal, .45, 2.));
        double natural = t.base > 0 ? t.natural * t.pop / t.base : t.pop * .0002;
        double abroad = t.foreign + (t.appeal - .73) * t.pop * .00023;
        // Households may double up under demand. Comfort limits reduce
        // arrivals instead of erasing people once a town fills up.
        double room = std::max(0., t.homes - t.pop);
        double pressure = clamp((t.pop - t.homes) / std::max(1., t.homes), 0., 1.);
        double extra = .04 * t.homes * std::exp(-12 * pressure);
        if (!t.base && t.homes > 0)
            abroad = std::min(room + extra, 2. + .035 * t.jobs + .03 * t.homes) * (.3 + t.appeal);
        abroad = clamp(abroad, -.02 * t.pop, room + extra);
        netAbroad += abroad;
        t.migration = abroad - out;
        t.change = t.migration + natural;
        leaving += out;
        weight[i] = (t.inflow + .001 * t.jobs) * std::pow(.2 + t.appeal, 3) *
                    clamp((room * 22 + extra) / std::max(1., t.homes), 0., 1.);
        weights += weight[i];
    }
    for (int i = 0; i < int(towns.size()); i++) {
        auto &t = towns[i];
        double arrivals = weights > 0 ? leaving * weight[i] / weights : leaving * t.pop / std::max(1., pop);
        t.migration += arrivals;
        t.change += arrivals;
        t.pop = std::max(0., t.pop + t.change);
        t.stock = std::min(1.4, t.stock + runoff[i]);
        t.quality = std::max(.05, t.quality - waste[i]);
    }
    const double inputDemand = invest * .0006 + planned * 4;
    const double localSupply = ore + .00009 * cargo + 1;
    const double clearingPrice = clamp(1 + .04 * (inputDemand - localSupply), .75, 1.65);
    costIndex += .2 * (clearingPrice - costIndex);
    materials += ore + planned * 12;
    settleBudgets();
    month++;
    assess();
    change = pop - before;
    history.push_back(pop);
    if (history.size() > 60)
        history.erase(history.begin());
}
double World::cost(const Project &p) const {
    double c = items[p.kind].price * (route(p.kind) ? length(p.line) * .001 : 1.);
    c *= 1 + (1 - plan * .01) * (costIndex - 1);
    if (p.kind == Housing || p.kind == Office) {
        const double n = p.storeys();
        // Keep the two-storey starter price, with higher structural costs above eight floors.
        return c * (.35 + .325 * n) * (1 + .015 * std::max(0., n - 8));
    }
    return c *
           (p.scale == 1   ? 1.
            : p.scale == 2 ? 1.8
                           : 3.2) *
           (route(p.kind) ? (p.style == 1   ? 2.3
                             : p.style == 2 ? 3.5
                                            : 1.)
                          : 1.);
}
QString World::build(Project p, bool batch) {
    int oldCount = int(towns.size());
    if (p.kind < Road || p.kind > Park || p.scale < 1 || p.scale > 3 || p.line.isEmpty())
        return "Invalid project";
    if (p.style < 0 || p.style > 5 || p.floors < 0 || p.floors > 30)
        return "Invalid building design";
    if (p.kind == Housing || p.kind == Office)
        p.floors = p.storeys();
    else
        p.floors = 0;
    if (route(p.kind)) {
        const bool cross = international(p);
        if (shared && (!playable(p.line.first()) || !playable(p.line.last())))
            return "Choose endpoints in a playable area";
        if (p.line.size() < 2 || length(p.line) < 12)
            return "Extend the route at least 12 m";
        if (length(p.line) > 1200000)
            return "Route exceeds 1,200 km";
        for (int k = 1; k < p.line.size(); k++) {
            P a = p.line[k - 1], b = p.line[k];
            int steps = std::max(1, int(std::ceil(dist(a, b) / 500.)));
            for (int s = 0; s <= steps; s++) {
                auto point = a + (b - a) * s / steps;
                if (cross) {
                    if (!QRectF(Terrain::west, Terrain::north - 819200, 819200, 819200).contains(point))
                        return "Route leaves the terrain";
                } else if (!playable(point))
                    return "Keep the route inside the playable area";
            }
        }
        if (p.kind == Ship) {
            for (P end : {p.line.first(), p.line.last()})
                if (map.land(end).water < .5 && map.land(end, 16).water < .02)
                    return "Choose two waterfront terminals";
        }
    } else {
        if (!dryLand(p.line.first()))
            return "Choose dry land in a playable area";
        for (auto &other : projects)
            if (!route(other.kind) && dist(p.line.first(), other.line.first()) < 22)
                return "Site occupied";
    }
    p.cost = cost(p);
    double stock = p.cost * plan * .0008;
    p.payer = payerFor(p);
    auto &budget = budgets[p.payer];
    if (budget.cash < p.cost)
        return budget.name + " needs zł " + QString::number(p.cost - budget.cash, 'f', 2) + " m more";
    if (materials < stock)
        return "Need more materials or a lower planning share";
    if (!route(p.kind)) {
        p.owner = ownerAt(p.line.first());
        if (p.owner < 0)
            return "No district at site";
    }
    budget.cash -= p.cost;
    budget.capital -= p.cost;
    materials -= stock;
    p.ref = QString("%1 %2").arg(items[p.kind].name).arg(projects.size() - 3);
    projects.push_back(p);
    if (!batch)
        rebuild(route(p.kind) || oldCount != int(towns.size()));
    return {};
}
bool World::erase(int i) {
    if (i < 0 || i >= int(projects.size()) || projects[i].original)
        return false;
    auto &budget = budgets[projects[i].payer];
    budget.cash += projects[i].cost * .25;
    budget.capital += projects[i].cost * .25;
    projects.erase(projects.begin() + i);
    rebuild();
    return true;
}
bool World::move(int i, P pos) {
    if (i < 0 || i >= int(projects.size()) || route(projects[i].kind) || !dryLand(pos))
        return false;
    for (int j = 0; j < int(projects.size()); j++)
        if (i != j && !route(projects[j].kind) && dist(pos, projects[j].line.first()) < 22)
            return false;
    auto &p = projects[i];
    // A grant-funded asset cannot be moved out of the paying authority.
    if (location(pos)[budgets[p.payer].tier] != p.payer)
        return false;
    p.owner = ownerAt(pos);
    p.line[0] = pos;
    rebuild();
    return true;
}
QJsonObject World::state() const {
    QJsonArray districts, builds, h, service;
    for (auto &p : projects)
        service.append(p.service);
    for (auto &t : towns)
        districts.append(QJsonArray{t.code, t.pos.x(), t.pos.y(), t.pop, t.privateHomes, t.privateJobs,
                                    t.stock, t.quality, t.change, t.migration});
    for (auto &p : projects)
        if (!p.original) {
            QJsonArray path;
            for (P a : p.line)
                path.append(pairJson(a));
            builds.append(QJsonArray{p.kind, p.scale, p.style, p.owner, p.cost, p.ref, path, p.floors});
        }
    for (double x : history)
        h.append(x);
    return {{"shared", shared},       {"version", 3},        {"finance", finances()}, {"service", service},
            {"costIndex", costIndex}, {"existing", settled}, {"home", home},          {"month", month},
            {"materials", materials}, {"plan", plan},        {"towns", districts},    {"projects", builds},
            {"history", h},           {"abroad", netAbroad}, {"change", change},      {"invest", invest}};
}
bool World::save(QString path) const {
    QSaveFile f(path);
    auto data = QJsonDocument(state()).toJson(QJsonDocument::Compact);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}
bool World::load(QString path) {
    if (!QFile::exists(path))
        return false;
    QJsonObject data;
    try {
        data = readJson(path).object();
    } catch (...) {
        return false;
    }
    return restore(data);
}
bool World::restore(const QJsonObject &data, bool fromNetwork) {
    if (data["shared"].toBool() != shared || (fromNetwork && !replica))
        return false;
    const int version = data["version"].toInt();
    if (version < 1 || version > 3)
        return false;
    auto d = data["towns"].toArray();
    auto projs = data["projects"].toArray();
    int h = data["home"].toInt(-1);
    if (h < 0 || h >= d.size() || d.size() < fixedTowns || d.size() > 100000 || projs.size() > 200000)
        return false;
    for (int i = 0; i < d.size(); i++) {
        auto a = d[i].toArray();
        if (a.size() != 10 || a[3].toDouble(-1) < 0 || a[3].toDouble() > 100000000 || a[4].toDouble(-1) < 0 ||
            a[4].toDouble() > 100000000)
            return false;
        if (i < fixedTowns && a[0].toString() != towns.at(i).code)
            return false;
    }
    auto inRange = [](QJsonValue v, double lo, double hi) {
        return v.isDouble() && v.toDouble() >= lo && v.toDouble() <= hi;
    };
    if (fromNetwork) {
        if (!inRange(data["month"], 0, 1000000) || data["history"].toArray().size() > 60 || d.size() > 8000 ||
            projs.size() > 12000)
            return false;
        for (auto v : d) {
            const auto a = v.toArray();
            if (!inRange(a[1], 90400, 909600) || !inRange(a[2], 90400, 909600) || !inRange(a[5], 0, 1e8) ||
                !inRange(a[6], 0, 2) || !inRange(a[7], 0, 1) || !inRange(a[8], -1e8, 1e8) ||
                !inRange(a[9], -1e8, 1e8))
                return false;
        }
    }
    vector<Project> builds;
    for (auto v : projs) {
        auto a = v.toArray();
        if (a.size() != 8 && (version == 3 || a.size() != 7))
            return false;
        Project p;
        p.kind = a[0].toInt();
        p.scale = a[1].toInt();
        p.style = a[2].toInt();
        p.owner = a[3].toInt(-1);
        p.cost = a[4].toDouble();
        p.ref = a[5].toString();
        if (fromNetwork) {
            auto line = a[6].toArray();
            if (line.size() > 512 || p.ref.size() > 60 || !inRange(a[4], 0, 1e8))
                return false;
            for (auto pt : line) {
                auto q = pt.toArray();
                if (q.size() != 2 || !inRange(q[0], 90400, 909600) || !inRange(q[1], 90400, 909600))
                    return false;
            }
        }
        p.line = geometry(a[6].toArray());
        bool building = p.kind == Housing || p.kind == Office;
        p.floors = a.size() == 8 ? a[7].toInt(-1) : building ? housing::defaultFloors(p.scale) : 0;
        if (building ? p.floors < 1 || p.floors > 30 : p.floors != 0)
            return false;
        if (p.kind < Road || p.kind > Park || p.scale < 1 || p.scale > 3 || p.style < 0 || p.style > 5 ||
            (route(p.kind) ? p.line.size() < 2 : (p.owner < 0 || p.owner >= d.size() || p.line.size() != 1)))
            return false;
        builds.push_back(p);
    }
    if (version >= 2 && !validFinances(data["finance"].toObject(), 4 + builds.size()))
        return false;
    if (fromNetwork) {
        if (data["existing"].toBool() != settled || data["served"].toArray().size() != d.size() ||
            data["load"].toArray().size() != 4 + projs.size())
            return false;
        towns.resize(fixedTowns);
        projects.resize(4);
    } else
        reset(data["existing"].toBool(), shared);
    for (int i = 0; i < d.size(); i++) {
        auto a = d[i].toArray();
        if (i >= int(towns.size())) {
            Town t;
            t.name = QString("Nowa Osada %1").arg(i + 1);
            t.pos = {a[1].toDouble(), a[2].toDouble()};
            t.gov = location(t.pos);
            t.province = budgets[t.gov[Region]].name;
            terrainStats(t, map);
            towns.push_back(t);
        }
        auto &t = towns[i];
        t.pop = a[3].toDouble();
        t.privateHomes = a[4].toDouble();
        t.privateJobs = a[5].toDouble();
        t.stock = a[6].toDouble();
        t.quality = a[7].toDouble();
        t.change = a[8].toDouble();
        t.migration = a[9].toDouble();
    }
    projects.insert(projects.end(), builds.begin(), builds.end());
    auto service = data["service"].toArray();
    for (int i = 0; i < int(projects.size()) && i < service.size(); i++)
        projects[i].service = clamp(service[i].toInt(1), 0, 2);
    costIndex = clamp(data["costIndex"].toDouble(1), .75, 1.65);
    home = h;
    month = data["month"].toInt();
    restoreFinances(data);
    materials = data["materials"].toDouble();
    plan = clamp(data["plan"].toInt(), 0, 100);
    netAbroad = data["abroad"].toDouble();
    change = data["change"].toDouble();
    invest = data["invest"].toDouble();
    history.clear();
    for (auto v : data["history"].toArray())
        history.push_back(v.toDouble());
    if (fromNetwork) {
        const auto demand = data["served"].toArray(), links = data["load"].toArray();
        for (int i = 0; i < int(towns.size()); ++i) {
            auto &t = towns[i];
            auto v = demand.at(i).toArray();
            if (v.size() != 5)
                return false;
            t.access = clamp(v[0].toDouble(), 0., 1.);
            t.activity = clamp(v[1].toDouble(), 0., 1e10);
            t.exported = clamp(v[2].toDouble(), 0., 1e10);
            t.workforce = clamp(v[3].toDouble(), 0., 1.);
            t.delivery = clamp(v[4].toDouble(), 0., 1.);
        }
        for (int i = 0; i < int(projects.size()); ++i) {
            auto &p = projects[i];
            auto v = links.at(i).toArray();
            if (v.size() != 5)
                return false;
            p.people = clamp(v[0].toDouble(), 0., 1e10);
            p.freight = clamp(v[1].toDouble(), 0., 1e10);
            p.capacity = clamp(v[2].toDouble(), 1., 1e9);
            p.peak = clamp(v[3].toDouble(), 0., 1e6);
            p.served = clamp(v[4].toDouble(), 0., 1.);
        }
    }
    rebuild();
    return true;
}
