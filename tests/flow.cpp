#include "world.hpp"
#include <iomanip>
#include <iostream>
#include <numeric>
#include <queue>
#include <stdexcept>
#include <string>

// Compare each update against a route search on a fresh graph. Keep the
// graph alive across service, population and infrastructure changes.
namespace {
int stage = 0;
void expect(bool valid, const char *field, int index, double a = 0, double b = 0) {
    if (valid)
        return;
    std::cerr << std::setprecision(17) << "case " << stage << " index " << index << " " << field
              << ": reference " << a << " actual " << b << "\n";
    throw std::runtime_error("flow divergence");
}
void equal(double a, double b, const char *label, int i) {
    expect(std::isfinite(a) && std::isfinite(b) &&
               std::abs(a - b) <= 1.e-8 * std::max({std::abs(a), std::abs(b), 1.e-8}),
           label, i, a, b);
}
struct Fixture {
    FlowGraph g;
    vector<Town> towns;
    vector<Project> lines;
    explicit Fixture(int n) : towns(n + 2), lines(9) {
        g.nodes.resize(2 * n + 6);
        for (int i = 0; i < int(g.nodes.size()); ++i)
            g.nodes[i] = {double(i * 213), double((i % 3) * 119)};
        for (int i = 0; i < n; ++i) {
            auto &t = towns[i];
            t.pos = g.nodes[i];
            t.nation = i < n / 2 ? "PL" : i < 3 * n / 4 ? "CZ" : "DE";
            t.pop = i % 6 == 0 || i == n - 1 ? 840000 + i * 12411 : 3100 + i * 275;
            t.crop = (i * 17 % 19) / 19.;
            t.units[Mill] = 1 + i % 8;
            t.units[Farm] = i % 4;
            t.units[Station] = i % 6;
            t.delivery = .65 + i % 5 * .06;
        }
        towns[1].pop = 49;
        towns[0].pop = 79999;
        towns[n].pop = 2000000; // two isolated origins, including an empty one.
        for (int i = 0; i < 8; i++) {
            Project &p = lines[i];
            p.kind = std::array{Road, Rail, Ship, Rail, Road, Road, Rail, Ship}[i];
            p.scale = (i % 3) + 1;
            p.service = i % 3;
            p.departures = std::array{4, 5, 1, 24, 12, 42, 99, 2}[i];
        }
        lines[8].kind = Housing;
        const int offset = n + 2;
        for (int i = 0; i < n; i++) {
            add(i, i + offset, -1, .3 + i % 3 * .45, i % 3);
            if (i > 0)
                add(i - 1 + offset, i + offset, (i / 4) % 3, 1.3 + (i % 7) * .7);
        }
        // Alternative express route and a diamond with two equal-cost paths.
        add(offset + 2, offset + n - 3, 3, 155.);
        add(offset + 3, offset + n, 4, 2.1);
        add(offset + 3, offset + n + 1, 4, 2.1);
        add(offset + n, offset + 9, 4, 1.2);
        add(offset + n + 1, offset + 9, 4, 1.2);
        add(offset + 9, offset + 13, 5, 5.75);
        add(offset + 10, offset + n - 3, 6, 118.);
        add(offset + 6, offset + n - 4, 7, 90.);
        // Multiple boarding costs on a transfer and a sparse outer spur.
        add(n - 1, offset + n + 2, -1, .35, 6);
        add(offset + n + 2, offset + n + 3, 6, 16.);
        add(offset + n + 3, offset + n - 8, 6, 22.);
        connect();
    }
    void add(int a, int b, int project, double km, int boarding = -1) {
        g.edges.push_back({a, b, project, km, 3., 5., boarding});
    }
    void connect() {
        g.adj.assign(g.nodes.size(), {});
        for (int i = 0; i < int(g.edges.size()); i++) {
            g.adj[g.edges[i].a].push_back(i);
            g.adj[g.edges[i].b].push_back(i);
        }
    }
};
struct Coverage {
    bool congested = false, international = false, hub = false;
    int modes = 0;
};
void run(Fixture &f, Coverage &seen) {
    ++stage;
    FlowGraph ref;
    ref.nodes = f.g.nodes;
    ref.edges = f.g.edges;
    ref.adj = f.g.adj;
    auto towns = f.towns;
    auto lines = f.lines;
    ref.flow(towns, lines);
    f.g.flow(f.towns, f.lines);
#define MATCH(label) equal(a.label, b.label, #label, i)
    vector<int> dest(towns.size());
    expect(ref.connections.size() == f.g.connections.size(), "movement count", 0, ref.connections.size(),
           f.g.connections.size());
    for (int i = 0; i < int(ref.connections.size()); i++) {
        const auto &a = ref.connections[i];
        const auto &b = f.g.connections[i];
        MATCH(from);
        MATCH(to);
        MATCH(mode);
        MATCH(trips);
        MATCH(goods);
        dest[a.from]++;
        seen.modes |= 1 << a.mode;
    }
    for (int i = 0; i < int(towns.size()); i++) {
        const auto &a = towns[i];
        const auto &b = f.towns[i];
        MATCH(activity);
        MATCH(access);
        MATCH(exported);
        MATCH(shipments);
        MATCH(imports);
        seen.international |= a.shipments > 0;
        seen.hub |= dest[i] > 12;
        expect(dest[i] <= 12 || a.pop >= 80000, "non-hub destinations", i, 12, dest[i]);
    }
    for (int i = 0; i < int(ref.edges.size()); i++) {
        const auto &a = ref.edges[i];
        const auto &b = f.g.edges[i];
        MATCH(a);
        MATCH(b);
        MATCH(project);
        MATCH(km);
        MATCH(boarding);
        MATCH(load);
        MATCH(tons);
    }
    for (int i = 0; i < int(lines.size()); i++) {
        const auto &a = lines[i];
        const auto &b = f.lines[i];
        MATCH(people);
        MATCH(freight);
        MATCH(capacity);
        MATCH(peak);
        MATCH(served);
        MATCH(income);
        MATCH(passengerKm);
        MATCH(tonneKm);
        seen.congested |= a.peak > 1.0;
    }
#undef MATCH
}
} // namespace
int main() try {
    Coverage seen;
    for (int n : {26, 37, 72}) {
        Fixture f(n);
        run(f, seen);
        run(f, seen);
        f.towns[1].pop = 50;
        run(f, seen);
        f.towns[0].pop = 80000;
        run(f, seen);
        f.towns[6].pop = 79999;
        run(f, seen);
        f.towns[1].pop = 49;
        run(f, seen);
        for (int priority : {1, 2, 0}) {
            for (auto &line : f.lines)
                line.priority = priority;
            run(f, seen);
        }
        f.lines[3].speedLimit = 260;
        run(f, seen);
        f.lines[3].speedLimit = 30;
        run(f, seen);
        f.lines[1].departures = 6;
        run(f, seen);
        f.lines[2].departures = 72;
        run(f, seen);
        f.lines[4].service = 0;
        run(f, seen);
        f.lines[4].service = 2;
        run(f, seen);
        f.lines[4].scale = 3;
        run(f, seen);
        f.towns[3].pop *= 2.;
        f.towns[9].delivery = .05;
        run(f, seen);
        f.add(2, n + 1, 5, 2.5);
        f.connect();
        run(f, seen);
        f.g.edges.back().km = 72.;
        run(f, seen);
        f.g.edges.clear();
        f.connect();
        run(f, seen);
    }
    expect(seen.congested && seen.international && seen.hub, "missing fixture coverage", -1);
    for (auto mode : {Rail, Road, Ship})
        expect(seen.modes & (1 << mode), "missing transport mode", mode);
    std::cout << stage << " cached and cold routing cases agree at 1e-8 relative tolerance.\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
