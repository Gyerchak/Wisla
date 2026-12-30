#include "engineering.hpp"
#include <iostream>
#define CHECK(v)                                                                                             \
    do {                                                                                                     \
        if (!(v)) {                                                                                          \
            std::cerr << "Engineering test " << __LINE__ << " " #v "\n";                                     \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
int main() {
    Terrain map;
    World w(map);
    auto a = w.towns.at(w.find("Warszawa")).pos;
    Project p;
    p.kind = Road;
    p.line = {a, a + P(250, 0), a + P(240, -400)};
    auto blocks = engineering::layout(w, p, engineering::Grid, 100);
    CHECK(blocks.error.isEmpty() && blocks.lines.size() == 9);
    auto id = w.location(a)[Local];
    double balance = w.budgets[id].cash;
    auto stock = w.materials;
    w.budgets[id].cash = 4;
    auto before = w.state();
    CHECK(!engineering::construct(w, p, engineering::Grid, 100).isEmpty() && before == w.state());
    w.budgets[id].cash = balance;
    CHECK(engineering::construct(w, p, engineering::Grid, 100).isEmpty());
    CHECK(w.projects.size() == 13 && w.materials < stock);
    p.line = {a, a + P(300, 90)};
    auto parallel = engineering::layout(w, p, engineering::Parallel, 32);
    CHECK(parallel.lines.size() == 2 && std::abs(dist(a, parallel.lines[1].first()) - 32) < 1.e-5);
    p.kind = Rail;
    p.line = {a, w.towns[w.find("Kraków")].pos};
    auto survey = engineering::layout(w, p, engineering::Survey, 40);
    CHECK(survey.lines.size() == 1 && survey.lines[0].first() == a &&
          survey.lines[0].last() == p.line.last());
    auto profile = engineering::profile(map, survey.lines[0]);
    CHECK(profile.low < profile.high && profile.samples.size() > 50 && profile.metres >= geo::length(p.line));
    const auto baseline = w.projects[2].capacity;
    auto calls = FlowGraph::stops(w.towns, w.projects[2]);
    CHECK(calls.size() > 4);
    QJsonObject cfg{{"tier", 2},   {"runs", 12},   {"priority", 2},
                    {"speed", 90}, {"first", 240}, {"skip", QJsonArray{calls[2].second}}};
    CHECK(w.configure(2, cfg).isEmpty());
    CHECK(w.projects[2].frequency() == 12 && w.projects[2].cruise() == 90 &&
          w.projects[2].capacity == baseline / 4);
    CHECK(w.projects[2].skip.contains(calls[2].second));
    auto saved = w.state();
    w.reset(false);
    CHECK(w.restore(saved) && saved == w.state());
    cfg["runs"] = 999;
    CHECK(!w.configure(2, cfg).isEmpty() && w.state() == saved);
    w.reset(false);
    int src = w.find("Warszawa"), dst = w.find("Piaseczno");
    p = {};
    p.kind = Road;
    p.line = {w.towns[src].pos, w.towns[dst].pos};
    CHECK(w.build(p).isEmpty());
    p.line = {w.towns[src].pos};
    p.kind = Power;
    CHECK(w.build(p).isEmpty());
    CHECK(w.towns[dst].services[0] == 0);
    QJsonObject utility{{"tier", 1},     {"runs", 0},    {"priority", 0},
                        {"speed", 0},    {"first", 360}, {"skip", QJsonArray{}},
                        {"utilities", 1}};
    CHECK(w.configure(4, utility).isEmpty());
    CHECK(w.projects[4].utilities == 1 && !w.distribution.empty());
    double sent = 0, received = 0;
    for (auto &t : w.towns) {
        sent += t.utility.sent[0];
        received += t.utility.received[0];
    }
    CHECK(sent > 0 && sent > received && received > 0);
    auto utilityState = w.state();
    w.reset(true);
    CHECK(w.restore(utilityState) && w.state() == utilityState);
    CHECK(w.projects[4].utilities == 1 && w.towns[src].utility.sent[0] > 0);
    std::cout << "Grid, transaction rollback, parallel, terrain survey, timetable and persistence passed\n";
}
