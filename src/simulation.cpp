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
        if (double d = geo::distance(q, p); d < r.away)
            r = {d, accu[j - 1] + geo::distance(q, a), q};
    }
    return r;
}
double cap(const Project &p) {
    return (p.kind == Road   ? 17500
            : p.kind == Rail ? 34000
                             : 2000) *
           p.scale * std::array{.55, 1., 1.65}[p.service] * p.intensity();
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
int Project::cruise() const {
    if (speedLimit)
        return speedLimit;
    if (kind == Rail)
        return scale == 3 ? 220 : 145;
    if (kind == Ship)
        return 30;
    return scale == 1 ? 55 : scale == 2 ? 85 : 100;
}
int Project::frequency() const {
    return departures ? departures : kind == Rail ? 48 : kind == Ship ? 8 : 96;
}
double Project::intensity() const {
    return departures ? double(departures) / (kind == Rail ? 48 : kind == Ship ? 8 : 96) : 1.;
}
vector<std::pair<double, int>> FlowGraph::stops(const vector<Town> &towns, const Project &r) {
    vector<std::pair<double, int>> result;
    if (!route(r.kind))
        return result;
    vector<double> accu(r.line.size());
    for (int j = 1; j < r.line.size(); ++j)
        accu[j] = accu[j - 1] + geo::distance(r.line[j - 1], r.line[j]);
    auto box = r.line.boundingRect().adjusted(-77000, -12000, 77000, 12000);
    for (int i = 0; i < int(towns.size()); ++i) {
        auto &t = towns[i];
        if (!box.contains(t.pos))
            continue;
        auto snap = nearestSegment(t.pos, r.line, accu);
        auto radius = r.original ? (r.kind == Road ? 11000. : 4000.) : clamp(accu.back() * .09, 550., 6000.);
        if (snap.away > radius * (t.rural ? .45 : 1.))
            continue;
        if (r.kind == Ship && std::min(snap.along, accu.back() - snap.along) > 500)
            continue;
        result.emplace_back(snap.along, i);
    }
    std::sort(result.begin(), result.end());
    return result;
}
void FlowGraph::build(const vector<Town> &towns, const vector<Project> &list) {
    nodes.clear();
    edges.clear();
    routes.clear();
    schedule.clear();
    demandClass.clear();
    for (auto &t : towns)
        nodes.push_back(t.pos);
    auto node = [&](P p, double radius) {
        int id = -1;
        for (int i = 0; i < int(nodes.size()); ++i)
            if (dist(nodes[i], p) <= radius * 7)
                if (double d = geo::distance(nodes[i], p); d < radius) {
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
    // A ground crossing between two player alignments of the same kind
    // creates a junction. Bridges, tunnels and starter grade separations stay independent.
    for (int i = 0; i < int(list.size()); ++i) {
        auto &a = list[i];
        if (a.original || a.style != 0 || a.municipal || a.kind == Ship || !route(a.kind))
            continue;
        auto box = a.line.boundingRect().adjusted(-1, -1, 1, 1);
        for (int j = 0; j < i; ++j) {
            auto &b = list[j];
            if (b.original || b.style != 0 || b.municipal || a.kind != b.kind ||
                !box.intersects(b.line.boundingRect().adjusted(-1, -1, 1, 1)))
                continue;
            for (int u = 1; u < a.line.size(); ++u)
                for (int v = 1; v < b.line.size(); ++v) {
                    P cross;
                    if (QLineF(a.line[u - 1], a.line[u])
                            .intersects(QLineF(b.line[v - 1], b.line[v]), &cross) ==
                        QLineF::BoundedIntersection)
                        node(cross, 2);
                }
        }
    }
    const int baseNodes = int(nodes.size());
    for (int i = 0; i < int(list.size()); i++) {
        const auto &r = list[i];
        if (!route(r.kind) || r.municipal)
            continue;
        vector<double> accu(r.line.size());
        for (int j = 1; j < r.line.size(); j++)
            accu[j] = accu[j - 1] + geo::distance(r.line[j - 1], r.line[j]);
        const double len = accu.back();
        const auto bounds = r.line.boundingRect().adjusted(-77000, -12000, 77000, 12000);
        vector<std::pair<double, int>> stops{{0, ends[i].first}, {len, ends[i].second}};
        for (int j = 0; j < baseNodes; ++j) {
            if (!bounds.contains(nodes[j]) || j == ends[i].first || j == ends[i].second)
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
            if (town && r.skip.contains(j))
                continue;
            if (town) {
                // Local access is a transfer cost, not a detour of the main line.
                int q = int(nodes.size());
                nodes.push_back(snap.point);
                edges.push_back({j, q, -1, .3 + snap.away * .002, 0, 0, i});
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
void FlowGraph::itineraries(const vector<Town> &towns, const vector<Project> &list) {
    // Travel plans depend on boarding, speed, route topology and whether a
    // district qualifies as a destination or regional hub. Other population,
    // policy and supply changes only affect demand and capacity.
    vector<LinkTime> costs;
    costs.reserve(edges.size());
    for (const auto &e : edges) {
        double speed = e.project < 0
                           ? 32.
                           : list[e.project].cruise() * std::array{.85, 1., 1.08}[list[e.project].service];
        double wait = 0;
        if (e.boarding >= 0 && list[e.boarding].kind != Road)
            wait = 720. / list[e.boarding].frequency();
        costs.push_back({e.km * 60 / speed, wait, e.project < 0 ? -1 : list[e.project].kind});
    }
    vector<unsigned char> classes(towns.size());
    for (int i = 0; i < int(towns.size()); ++i)
        if (!adj[i].empty())
            classes[i] = towns[i].pop >= 80000 ? 2 : towns[i].pop >= 50 ? 1 : 0;
    if (costs == schedule && classes == demandClass)
        return;
    schedule = std::move(costs);
    demandClass = std::move(classes);
    routes.clear();
    using Pair = std::pair<double, int>;
    vector<double> time(nodes.size());
    vector<int> prev(nodes.size()), branch(nodes.size()), pending;
    for (int source = 0; source < int(towns.size()); ++source) {
        if (adj[source].empty())
            continue;
        std::fill(time.begin(), time.end(), 1e12);
        std::fill(branch.begin(), branch.end(), -1);
        time[source] = 0;
        // Step zero represents the origin. Append parents before children so
        // a reverse pass can aggregate all downstream requests exactly once.
        branch[source] = 0;
        Routes r{source, {{-1, -1}}, {}};
        std::priority_queue<Pair, vector<Pair>, std::greater<Pair>> q;
        q.emplace(0, source);
        const bool hub = demandClass[source] == 2;
        while (!q.empty() && (r.stops.size() < 12 || hub)) {
            auto [d, n] = q.top();
            q.pop();
            if (d != time[n])
                continue;
            if (n != source && n < int(towns.size()) && demandClass[n] &&
                (r.stops.size() < 12 || demandClass[n] == 2)) {
                int u = n;
                while (branch[u] < 0) {
                    pending.push_back(u);
                    const auto &e = edges[prev[u]];
                    u = e.a == u ? e.b : e.a;
                }
                int parent = branch[u];
                while (!pending.empty()) {
                    int child = pending.back();
                    pending.pop_back();
                    branch[child] = int(r.tree.size());
                    r.tree.push_back({parent, prev[child]});
                    parent = branch[child];
                }
                std::array<double, Ship + 1> distances{};
                for (int at = parent; at; at = r.tree[at].parent) {
                    int edge = r.tree[at].edge;
                    int mode = schedule[edge].kind;
                    if (mode >= 0)
                        distances[mode] += edges[edge].km;
                }
                int mode =
                    int(std::max_element(distances.begin() + Road, distances.end()) - distances.begin());
                r.stops.push_back({n, parent, 1 / (1 + d / 34.), mode});
            }
            for (int idx : adj[n]) {
                const auto &e = edges[idx];
                int next = e.a == n ? e.b : e.a;
                double alt = d + schedule[idx].ride + (n == e.a ? schedule[idx].wait : 0.);
                if (alt < time[next]) {
                    time[next] = alt;
                    prev[next] = idx;
                    q.emplace(alt, next);
                }
            }
        }
        if (!r.stops.empty())
            routes.push_back(std::move(r));
    }
}
void FlowGraph::flow(vector<Town> &towns, vector<Project> &list) {
    connections.clear();
    for (auto &t : towns) {
        t.access = t.activity = t.exported = t.imports = t.shipments = 0;
    }
    for (auto &p : list) {
        p.people = p.freight = p.income = p.passengerKm = p.tonneKm = 0;
        p.capacity = cap(p);
    }
    for (auto &e : edges)
        e.load = e.tons = 0;
    itineraries(towns, list);
    struct Traffic {
        double people = 0, tons = 0, passengerShare = 1, goodsShare = 1;
    };
    vector<Traffic> loads;
    // Calculate requested section loads with no duplicated paths. Keep each
    // movement in original origin/destination order for freight dispatch.
    for (const auto &r : routes) {
        const auto &t = towns[r.origin];
        loads.assign(r.tree.size(), {});
        for (const auto &stop : r.stops) {
            const auto &dest = towns[stop.id];
            double people =
                .014 * std::sqrt(t.pop * dest.pop) * stop.reach * (1 + .15 * std::min(t.units[Station], 4.));
            double tons = t.delivery *
                          (t.pop * .0007 + t.units[Mill] * 45 + t.units[Farm] * (12 + 55 * t.crop)) *
                          stop.reach;
            connections.push_back({r.origin, stop.id, people, tons, stop.mode});
            loads[stop.branch].people += people;
            loads[stop.branch].tons += tons;
        }
        for (int i = int(r.tree.size()) - 1; i > 0; --i) {
            auto [parent, edge] = r.tree[i];
            auto &e = edges[edge];
            const auto &demand = loads[i];
            e.load += demand.people;
            e.tons += demand.tons;
            loads[parent].people += demand.people;
            loads[parent].tons += demand.tons;
        }
    }
    vector<double> capacity(edges.size(), 1.), goods(edges.size(), 1.);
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
        goods[idx] = capacity[idx];
        if (p.priority && capacity[idx] < 1) {
            auto share = [](double budget, double demand) {
                return demand > 0 ? clamp(budget / demand, 0., 1.) : 1.;
            };
            if (p.priority == 1) {
                capacity[idx] = share(p.capacity, e.load);
                goods[idx] = share(p.capacity - e.load, 2 * e.tons);
            } else {
                goods[idx] = share(p.capacity, 2 * e.tons);
                capacity[idx] = share(p.capacity - 2 * e.tons, e.load);
            }
        }
        p.peak = std::max(p.peak, (e.load + 2 * e.tons) / p.capacity);
        p.served = std::min({p.served, capacity[idx], goods[idx]});
    }
    size_t cursor = 0;
    for (const auto &r : routes) {
        loads.assign(r.tree.size(), {});
        for (size_t i = 1; i < r.tree.size(); ++i) {
            auto [parent, edge] = r.tree[i];
            loads[i].passengerShare = std::min(loads[parent].passengerShare, capacity[edge]);
            loads[i].goodsShare = std::min(loads[parent].goodsShare, goods[edge]);
        }
        auto &t = towns[r.origin];
        for (const auto &stop : r.stops) {
            auto &dst = towns[stop.id];
            auto &use = loads[stop.branch];
            auto &trip = connections[cursor++];
            trip.trips *= use.passengerShare;
            trip.goods *= use.goodsShare;
            t.activity += trip.trips;
            t.exported += trip.goods;
            if (dst.nation != t.nation) {
                t.shipments += trip.goods;
                dst.imports += trip.goods;
            }
            use.people += trip.trips;
            use.tons += trip.goods;
            t.access += stop.reach * std::min(1., .18 + dst.pop / 42000.) * use.passengerShare;
        }
        // Revenue reflects actual served journeys on every travelled section.
        for (int i = int(r.tree.size()) - 1; i > 0; --i) {
            auto [parent, edge] = r.tree[i];
            const auto &e = edges[edge];
            const auto &use = loads[i];
            if (e.project >= 0) {
                auto &line = list[e.project];
                line.passengerKm += e.km * use.people;
                line.tonneKm += e.km * use.tons;
            }
            loads[parent].people += use.people;
            loads[parent].tons += use.tons;
        }
    }
    for (auto &p : list)
        if (route(p.kind)) {
            const auto fee = p.kind == Road ? .015 : p.kind == Rail ? .11 : .055;
            p.income = (p.passengerKm * fee + p.tonneKm * .08) * 30 / 1e6;
        }
    for (auto &t : towns)
        t.access = 1 - std::exp(-t.access * .55);
}
void World::reset(bool existing, bool network, bool client, bool expanded) {
    continental = expanded;
    atlas = expanded ? &geo::Atlas::get() : nullptr;
    shared = network;
    replica = client;
    foreign.clear();
    graph = {};
    supply.reset();
    settled = existing;
    towns.clear();
    projects.clear();
    history.clear();
    month = 0;
    costIndex = 1;
    plan = 50;
    nationalPlans = {};
    materials = continental ? 30000 : shared ? 2500 : 500;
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
            t.coreResidents = t.pop;
            terrainStats(t, map);
            towns.push_back(t);
        }
    }
    if (continental) {
        towns.reserve(basePoland + atlas->hubs.size());
        for (const auto &site : atlas->hubs) {
            Town t;
            t.name = site.name;
            t.province = site.regionName;
            t.code = site.code;
            t.pos = site.pos;
            t.nation = site.country;
            if (existing) {
                t.pop = t.base = site.population;
                t.coreResidents = site.people;
                t.inflow = t.outflow = t.pop * .0012;
                t.natural = t.pop * .00004;
            }
            terrainStats(t, map);
            towns.push_back(t);
        }
    } else if (shared) {
        for (auto entry : readJson(":/international/cities.json").array()) {
            auto o = entry.toObject();
            Town t;
            t.name = o["name"].toString();
            t.province = o["country"].toString();
            t.nation = o["code"].toString().left(2);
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
        p.payer = budgetIndex.value("PL");
        projects.push_back(p);
    }
    // Catchments only drain locally. A latitude-aware index avoids a quadratic
    // all-country comparison at startup.
    QHash<QPair<int, int>, vector<int>> cells;
    auto bin = [](P p) {
        return QPair<int, int>(int(std::floor(p.x() / 25000.)), int(std::floor(p.y() / 25000.)));
    };
    for (int i = 0; i < int(towns.size()); ++i)
        cells[bin(towns[i].pos)].push_back(i);
    for (auto &a : towns) {
        auto [x, y] = bin(a.pos);
        int rx = std::min(7, 1 + int(1. / geo::scaleX(a.pos)));
        double best = 0;
        for (int j = y - 1; j <= y + 1; j++)
            for (int k = x - rx; k <= x + rx; k++) {
                auto it = cells.constFind({k, j});
                if (it == cells.cend())
                    continue;
                for (int i : it.value()) {
                    auto &b = towns[i];
                    if (b.grade >= a.grade)
                        continue;
                    double d = geo::distance(a.pos, b.pos);
                    if (d < 25000 && (a.grade - b.grade) / std::max(1., d) > best) {
                        best = (a.grade - b.grade) / std::max(1., d);
                        a.downstream = i;
                    }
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
        if (dist(pos, towns[i].pos) < limit * 7)
            if (double d = geo::distance(pos, towns[i].pos); d < limit) {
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
    if (continental)
        t.nation = budgets[gov[State]].code;
    t.province = budgets[gov[Region]].name;
    terrainStats(t, map);
    towns.push_back(t);
    return int(towns.size() - 1);
}
void World::rebuild(bool topology) {
    for (auto &t : towns) {
        t.units.fill(0);
        t.utility.plants.fill(0);
        t.publicHomes = {};
    }
    for (auto &p : projects)
        if (!route(p.kind)) {
            auto &t = towns.at(p.owner);
            if (p.kind == Power)
                t.utility.plants[clamp(p.style, 0, 3)] += 26.4 * p.scale;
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
    if (topology || replica)
        buildConduits();
    if (!replica && (topology || towns.size() > graph.nodes.size()))
        graph.build(towns, projects);
    assess();
}
void World::assess() {
    if (!replica)
        graph.flow(towns, projects);
    utilities();
    pop = passengers = cargo = 0;
    for (auto &b : budgets)
        b.residents = 0;
    for (auto &t : towns) {
        auto &u = t.units;
        for (int id : t.gov)
            budgets[id].residents += t.pop;
        const int tax = taxRate(t);
        const double countyServices = budgets[t.gov[County]].effectiveness();
        const double nationalServices = budgets[t.gov[State]].effectiveness();
        t.stockHomes = t.baseHomes;
        t.stockHomes += t.publicHomes;
        t.stockHomes += housing::privateStock(int(t.privateHomes), !t.rural);
        t.occupancy = housing::occupy(t.stockHomes, qRound(t.pop));
        double intensity = t.workArea ? clamp((t.workArea / t.base - 11.) * .007, -.035, .09) : 0.;
        t.homes = t.stockHomes.capacity();
        t.jobs = t.base * ((t.rural ? .395 : .498) + intensity) + t.privateJobs + u[Office] * 24 +
                 u[Mill] * 125 + u[Farm] * 22 + u[Station] * 32;
        double d = std::max(100., t.pop);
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
        t.appeal =
            std::max(0., t.appeal - t.occupancy.penalty - supply.penalty(t.nation, int(&t - towns.data())));
        pop += t.pop;
        passengers += t.activity;
        cargo += t.exported;
    }
}
void World::tick() {
    if (replica)
        return;
    // Aggregate procurement and the construction reserve are shared. Local
    // investment and industrial orders use the government's own percentage.
    double planned = plan * .01;
    if (continental && pop > 0 && !nationalPlans.isEmpty()) {
        planned = 0;
        for (auto it = capitals.cbegin(); it != capitals.cend(); ++it)
            planned += budgets[budgetIndex.value(it.key())].residents / pop * allocation(it.key()) * .01;
    }
    const double before = pop;
    vector<double> leaving(budgets.size()), weights(budgets.size()), incoming(towns.size()),
        moving(towns.size());
    if (continental) {
        // Cross-border relocation requires an actual route. No external pool is
        // counted twice: deduct the same number from the origin as the receiver gains.
        for (auto f : graph.connections) {
            auto &a = towns[f.from];
            auto &b = towns[f.to];
            if (a.nation == b.nation)
                continue;
            double draw = std::max(0., b.appeal - a.appeal + .04 * (b.wage - a.wage));
            double amount = std::max(0., std::min({a.pop * .003 - moving[f.from], f.trips * draw * .04,
                                                   b.homes * 1.08 - b.pop - incoming[f.to]}));
            moving[f.from] += amount;
            incoming[f.to] += amount;
        }
    }
    for (auto &b : budgets)
        b.revenue = b.services = b.maintenance = 0;
    vector<double> weight(towns.size()), runoff(towns.size()), waste(towns.size());
    netAbroad = invest = 0;
    for (int i = 0; i < int(towns.size()); i++) {
        auto &t = towns[i];
        auto &u = t.units;
        const int tax = taxRate(t);
        collect(t);
        // Monthly water balance in normalized catchment units.
        const double season = std::cos((month + 1) * std::numbers::pi / 6.);
        double demand = t.pop / std::max(2000., t.base + u[Pump] * 12000.);
        t.stock = clamp(t.stock + .019 + .04 * t.river + .00025 * t.utility.rain + .009 * season -
                            .028 * demand - .0003 * std::max(0., t.utility.temperature - 21.),
                        0., 1.4);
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
        double investment = (1 - allocation(t.nation) * .01) * growth * t.pop * .0007 *
                            clamp((32 - tax) / 14., 0., 1.5) / costIndex;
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
        t.crossMoves = incoming[i] - moving[i];
        t.migration = abroad - out + t.crossMoves;
        t.change = t.migration + natural;
        leaving[t.gov[State]] += out;
        weight[i] = (t.inflow + .001 * t.jobs) * std::pow(.2 + t.appeal, 3) *
                    clamp((room * 22 + extra) / std::max(1., t.homes), 0., 1.);
        weights[t.gov[State]] += weight[i];
    }
    for (int i = 0; i < int(towns.size()); i++) {
        auto &t = towns[i];
        int state = t.gov[State];
        double arrivals = weights[state] > 0
                              ? leaving[state] * weight[i] / weights[state]
                              : leaving[state] * t.pop / std::max(1., budgets[state].residents);
        t.migration += arrivals;
        t.change += arrivals;
        t.pop = std::max(0., t.pop + t.change);
        t.stock = std::min(1.4, t.stock + runoff[i]);
        t.quality = std::max(.05, t.quality - waste[i]);
    }
    settleBudgets();
    supply.advance(*this);
    const double ore = supply.materialsKt;
    const double inputDemand = invest * .0006 + planned * 4;
    const double localSupply = ore + .00009 * cargo + 1;
    const double clearingPrice = clamp(1 + .04 * (inputDemand - localSupply), .75, 1.65);
    costIndex += .2 * (clearingPrice - costIndex);
    materials += ore + planned * 12;
    month++;
    assess();
    change = pop - before;
    history.push_back(pop);
    if (history.size() > 60)
        history.erase(history.begin());
}
bool World::setAllocation(const QString &cc, int percent) {
    if (percent < 0 || percent > 100)
        return false;
    if (continental) {
        if (!capitals.contains(cc))
            return false;
        nationalPlans.insert(cc, percent);
    } else
        plan = percent;
    return true;
}
int World::projectAllocation(const Project &p) const {
    if (!continental || nationalPlans.isEmpty() || p.line.isEmpty())
        return plan;
    int first = allocation(countryCode(p.line.first()));
    if (!route(p.kind))
        return first;
    // The host builds cross-border links on an equal bilateral basis.
    return (first + allocation(countryCode(p.line.last())) + 1) / 2;
}
double World::cost(const Project &p) const {
    double c = items[p.kind].price * (route(p.kind) ? geo::length(p.line) * .001 : 1.);
    if (p.kind == Power)
        c *= std::array{1., 1.12, .8, 1.6}[clamp(p.style, 0, 3)];
    c *= 1 + (1 - projectAllocation(p) * .01) * (costIndex - 1);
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
    if (p.kind == Power && p.style == 3 && map.land(p.line.first(), 32).water < .01 &&
        map.land(p.line.first(), 16).water < .01)
        return "Hydropower requires a site near water";
    if (p.style < 0 || p.style > 5 || p.floors < 0 || p.floors > 30)
        return "Invalid building design";
    if (p.kind == Housing || p.kind == Office)
        p.floors = p.storeys();
    else
        p.floors = 0;
    if (route(p.kind)) {
        const bool cross = international(p);
        if ((continental || shared) && p.kind != Ship &&
            (!playable(p.line.first()) || !playable(p.line.last())))
            return "Choose endpoints in a playable area";
        if (p.line.size() < 2 || geo::length(p.line) < 12)
            return "Extend the route at least 12 m";
        if (geo::length(p.line) > (continental ? 24000000 : 1200000))
            return continental ? "Route exceeds 24,000 km" : "Route exceeds 1,200 km";
        for (int k = 1; k < p.line.size(); k++) {
            P a = p.line[k - 1], b = p.line[k];
            int steps = std::max(1, int(std::ceil(geo::distance(a, b) / (continental ? 3000. : 500.))));
            for (int s = 0; s <= steps; s++) {
                auto point = a + (b - a) * s / steps;
                if (continental) {
                    if (!geo::within(point))
                        return "Outside the continental map";
                    if (p.kind != Ship && p.style == 0 && !playable(point) && map.land(point).water > .5)
                        return "Over open water use a bridge, tunnel or shipping line";
                } else if (cross) {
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
            if (!route(other.kind) && geo::distance(p.line.first(), other.line.first()) < 22)
                return "Site occupied";
    }
    p.cost = cost(p);
    double stock = p.cost * projectAllocation(p) * .0008;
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
        if (i != j && !route(projects[j].kind) && geo::distance(pos, projects[j].line.first()) < 22)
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
double World::upgradeCost(int index, int tier) const {
    const auto &p = projects[index];
    if (tier <= p.scale)
        return 0;
    auto improved = p;
    improved.scale = tier;
    return std::max(0., cost(improved) - cost(p));
}
QString World::configure(int index, const QJsonObject &changes) {
    if (index < 0 || index >= int(projects.size()) || !route(projects[index].kind))
        return "Select a route";
    auto &p = projects[index];
    int runs = changes["runs"].toInt(-1), priority = changes["priority"].toInt(-1),
        limit = changes["speed"].toInt(-1);
    int first = changes["first"].toInt(-1), tier = changes["tier"].toInt(-1);
    if (runs < 0 || runs > 192 || priority < 0 || priority > 2 || limit < 0 ||
        limit > (p.kind == Road   ? 140
                 : p.kind == Rail ? 320
                                  : 70) ||
        (limit && limit < 10) || first < 0 || first >= 1440 || tier < p.scale || tier > 3)
        return "Invalid operating plan";
    if (p.municipal && tier == 3)
        return "Motorways require the host";
    QSet<int> skip;
    for (auto k : changes["skip"].toArray()) {
        int stop = k.toInt(-1);
        if (stop < 0 || stop >= int(towns.size()) || skip.size() >= 256)
            return "Invalid station";
        skip.insert(stop);
    }
    int utilities = changes["utilities"].toInt(p.utilities);
    if (utilities < 0 || utilities > 31 || (p.kind == Ship && utilities))
        return "Invalid utility selection";
    auto amount = upgradeCost(index, tier) + utilityInstall(utilities & ~p.utilities, geo::length(p.line)),
         stock = amount * projectAllocation(p) * .0008;
    auto &b = budgets[p.payer];
    if (amount > 0 && (b.cash < amount || materials < stock))
        return "Insufficient funds or materials for this expansion";
    b.cash -= amount;
    b.capital -= amount;
    materials -= stock;
    p.cost += amount;
    bool topology = p.skip != skip || p.utilities != utilities;
    p.utilities = utilities;
    p.departures = runs;
    p.priority = priority;
    p.speedLimit = limit;
    p.firstDeparture = first;
    p.scale = tier;
    p.skip = skip;
    rebuild(topology);
    return {};
}
QJsonObject World::state() const {
    QJsonArray districts, builds, h, service, operations;
    for (int i = 0; i < int(projects.size()); ++i) {
        const auto &p = projects[i];
        if (!route(p.kind))
            continue;
        QJsonArray skip;
        auto stops = p.skip.values();
        std::sort(stops.begin(), stops.end());
        for (int stop : stops)
            skip.append(stop);
        operations.append(QJsonArray{i, p.departures, p.priority, p.speedLimit, p.firstDeparture, p.scale,
                                     skip, p.utilities});
    }
    for (auto &p : projects)
        service.append(p.service);
    for (auto &t : towns)
        districts.append(QJsonArray{t.code, t.pos.x(), t.pos.y(), t.pop, t.privateHomes, t.privateJobs,
                                    t.stock, t.quality, t.change, t.migration, t.crossMoves});
    for (auto &p : projects)
        if (!p.original) {
            QJsonArray path;
            for (P a : p.line)
                path.append(pairJson(a));
            builds.append(QJsonArray{p.kind, p.scale, p.style, p.owner, p.cost, p.ref, path, p.floors});
        }
    for (double x : history)
        h.append(x);
    return {{"operations", operations},
            {"continental", continental},
            {"supply", supply.state()},
            {"shared", shared},
            {"version", 4},
            {"finance", finances()},
            {"service", service},
            {"costIndex", costIndex},
            {"existing", settled},
            {"home", home},
            {"month", month},
            {"materials", materials},
            {"plan", plan},
            {"countryPlans", nationalPlans},
            {"towns", districts},
            {"projects", builds},
            {"history", h},
            {"abroad", netAbroad},
            {"change", change},
            {"invest", invest}};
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
    if (data["continental"].toBool() != continental || data["shared"].toBool() != shared ||
        (fromNetwork && !replica))
        return false;
    const int version = data["version"].toInt();
    if (version < 1 || version > 4)
        return false;
    auto d = data["towns"].toArray();
    auto projs = data["projects"].toArray();
    int h = data["home"].toInt(-1);
    if (h < 0 || h >= d.size() || d.size() < fixedTowns || d.size() > 100000 || projs.size() > 200000)
        return false;
    for (int i = 0; i < d.size(); i++) {
        auto a = d[i].toArray();
        if ((a.size() != 10 && a.size() != 11) || a[3].toDouble(-1) < 0 || a[3].toDouble() > 100000000 ||
            a[4].toDouble(-1) < 0 || a[4].toDouble() > 100000000)
            return false;
        if (i < fixedTowns && a[0].toString() != towns.at(i).code)
            return false;
    }
    auto inRange = [](QJsonValue v, double lo, double hi) {
        return v.isDouble() && v.toDouble() >= lo && v.toDouble() <= hi;
    };
    if (fromNetwork) {
        if (!inRange(data["month"], 0, 1000000) || data["history"].toArray().size() > 60 ||
            d.size() > 15000 || projs.size() > 12000)
            return false;
        for (auto v : d) {
            const auto a = v.toArray();
            if (!a[1].isDouble() || !a[2].isDouble() || !geo::within(P(a[1].toDouble(), a[2].toDouble())) ||
                !inRange(a[5], 0, 1e8) || !inRange(a[6], 0, 2) || !inRange(a[7], 0, 1) ||
                !inRange(a[8], -1e8, 1e8) || !inRange(a[9], -1e8, 1e8))
                return false;
        }
    }
    vector<Project> builds;
    for (auto v : projs) {
        auto a = v.toArray();
        if (a.size() != 8 && (version >= 3 || a.size() != 7))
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
                if (q.size() != 2 || !q[0].isDouble() || !q[1].isDouble() ||
                    !geo::within(P(q[0].toDouble(), q[1].toDouble())))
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
    auto operations = data["operations"].toArray();
    if (size_t(operations.size()) > 4 + builds.size())
        return false;
    QSet<int> seenRoutes;
    for (auto row : operations) {
        auto c = row.toArray();
        if (c.size() != 8 || !inRange(c[7], 0, 31) || !inRange(c[0], 0, 3 + builds.size()) ||
            !inRange(c[1], 0, 192) || !inRange(c[2], 0, 2) || !inRange(c[3], 0, 320) ||
            !inRange(c[4], 0, 1439) || !inRange(c[5], 1, 3) || !c[6].isArray() || c[6].toArray().size() > 256)
            return false;
        int idx = c[0].toInt(-1);
        if (idx < 0 || seenRoutes.contains(idx))
            return false;
        if (idx >= 4 && !route(builds[idx - 4].kind))
            return false;
        seenRoutes.insert(idx);
        for (auto st : c[6].toArray())
            if (st.toInt(-1) < 0 || st.toInt() >= d.size())
                return false;
    }
    const auto selectedPlans = data["countryPlans"].toObject();
    for (auto it = selectedPlans.begin(); it != selectedPlans.end(); ++it)
        if (!continental || !capitals.contains(it.key()) || it.value().toInt(-1) < 0 ||
            it.value().toInt() > 100)
            return false;
    SupplyChain savedSupply;
    if (!savedSupply.restore(data["supply"].toObject(), int(d.size())))
        return false;
    if (version >= 2 && !validFinances(data["finance"].toObject(), 4 + builds.size()))
        return false;
    if (fromNetwork) {
        if (data["existing"].toBool() != settled || data["served"].toArray().size() != d.size() ||
            data["load"].toArray().size() != 4 + projs.size())
            return false;
        towns.resize(fixedTowns);
        projects.resize(4);
    } else
        reset(data["existing"].toBool(), shared, false, continental);
    for (int i = 0; i < d.size(); i++) {
        auto a = d[i].toArray();
        if (i >= int(towns.size())) {
            Town t;
            t.name = QString("Nowa Osada %1").arg(i + 1);
            t.pos = {a[1].toDouble(), a[2].toDouble()};
            t.gov = location(t.pos);
            if (continental)
                t.nation = budgets[t.gov[State]].code;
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
        t.crossMoves = a.size() == 11 ? clamp(a[10].toDouble(), -1e8, 1e8) : 0.;
    }
    projects.insert(projects.end(), builds.begin(), builds.end());
    for (auto row : operations) {
        auto a = row.toArray();
        auto &line = projects[a[0].toInt()];
        line.departures = a[1].toInt();
        line.priority = a[2].toInt();
        line.speedLimit = a[3].toInt();
        line.firstDeparture = a[4].toInt();
        line.scale = a[5].toInt(1);
        line.skip.clear();
        line.utilities = a[7].toInt();
        for (auto i : a[6].toArray())
            line.skip.insert(i.toInt());
    }
    auto service = data["service"].toArray();
    for (int i = 0; i < int(projects.size()) && i < service.size(); i++)
        projects[i].service = clamp(service[i].toInt(1), 0, 2);
    costIndex = clamp(data["costIndex"].toDouble(1), .75, 1.65);
    home = h;
    month = data["month"].toInt();
    restoreFinances(data);
    supply = std::move(savedSupply);
    materials = data["materials"].toDouble();
    plan = clamp(data["plan"].toInt(), 0, 100);
    nationalPlans = selectedPlans;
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
            if (v.size() != 8)
                return false;
            t.imports = clamp(v[5].toDouble(), 0., 1e10);
            t.shipments = clamp(v[6].toDouble(), 0., 1e10);
            t.crossMoves = clamp(v[7].toDouble(), -1e8, 1e8);
            t.access = clamp(v[0].toDouble(), 0., 1.);
            t.activity = clamp(v[1].toDouble(), 0., 1e10);
            t.exported = clamp(v[2].toDouble(), 0., 1e10);
            t.workforce = clamp(v[3].toDouble(), 0., 1.);
            t.delivery = clamp(v[4].toDouble(), 0., 1.);
        }
        for (int i = 0; i < int(projects.size()); ++i) {
            auto &p = projects[i];
            auto v = links.at(i).toArray();
            if (v.size() != 8)
                return false;
            p.income = clamp(v[5].toDouble(), 0., 1.e9);
            p.passengerKm = clamp(v[6].toDouble(), 0., 1.e14);
            p.tonneKm = clamp(v[7].toDouble(), 0., 1.e14);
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
