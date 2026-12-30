#include "world.hpp"
#include <iostream>
#include <numeric>
#include <set>
int main() {
    Terrain t;
    World w(t);
    w.reset(true, false, false, true);
    // Construction budgets are increased only in this stress fixture.
    for (auto &b : w.budgets)
        b.cash += 1e8;
    w.materials = 1e8;
    auto &a = *w.atlas;
    vector<int> nodes;
    for (auto &nation : a.nations)
        nodes.push_back(w.capitals[nation.code]);
    vector<int> rank(w.towns.size());
    std::iota(rank.begin(), rank.end(), 0);
    std::stable_sort(rank.begin(), rank.end(), [&](int i, int j) { return w.towns[i].pop > w.towns[j].pop; });
    for (int id : rank)
        if (std::find(nodes.begin(), nodes.end(), id) == nodes.end() && w.dryLand(w.towns[id].pos)) {
            nodes.push_back(id);
            if (nodes.size() >= 190)
                break;
        }
    vector<int> group = {nodes.back()};
    nodes.pop_back();
    QElapsedTimer timer;
    timer.start();
    while (!nodes.empty()) {
        int to = -1, from = -1;
        double best = 1e20;
        for (int i = 0; i < int(nodes.size()); i++)
            for (int j : group) {
                double score = geo::distance(w.towns[nodes[i]].pos, w.towns[j].pos);
                if (score < best) {
                    best = score;
                    from = j;
                    to = i;
                }
            }
        Project p;
        p.kind = group.size() % 4 ? Rail : Road;
        p.style = 1;
        p.line = {w.towns[from].pos, w.towns[nodes[to]].pos};
        auto err = w.build(p, true);
        if (!err.isEmpty()) {
            std::cerr << err.toStdString() << " at " << nodes.size() << std::endl;
            return 1;
        }
        group.push_back(nodes[to]);
        nodes.erase(nodes.begin() + to);
    }
    w.rebuild();
    std::cout << "Starting " << w.projects.size() << " projects, " << w.graph.edges.size() << " edges, "
              << w.graph.connections.size() << " flows, " << timer.restart() << "ms build" << std::endl;
    if (w.graph.connections.size() < 100000 || w.projects.size() != 193)
        return 6;
    int64_t total = 0;
    vector<int64_t> times;
    for (int k = 0; k < 12; k++) {
        w.tick();
        if (!std::isfinite(w.pop) || w.pop < 1e9)
            return 2;
        double balance = 0, net = 0;
        for (auto &t : w.towns) {
            balance += t.crossMoves;
            net += t.imports - t.shipments;
        }
        if (!std::isfinite(net) || std::abs(net) > 1e-4 || !std::isfinite(balance) ||
            std::abs(balance) > 1e-4)
            return 3;
        auto ms = timer.restart();
        total += ms;
        times.push_back(ms);
    }
    std::sort(times.begin(), times.end());
    auto save = QJsonDocument(w.state()).toJson(QJsonDocument::Compact);
    std::cout << "12 months total " << total << "ms mean " << double(total) / 12 << " ms, p50 " << times[6]
              << " peak " << times.back() << "ms, trips " << qRound64(w.passengers) << ", freight "
              << qRound64(w.cargo) << " t, bytes " << save.size() << std::endl;
    if (!w.restore(QJsonDocument::fromJson(save).object()))
        return 4;
    if (QJsonDocument(w.state()).toJson(QJsonDocument::Compact) != save)
        return 5;
    std::cout << "Balanced freight, migration and save round trip passed" << std::endl;
}
