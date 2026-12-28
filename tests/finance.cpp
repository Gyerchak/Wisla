#include "world.hpp"
#include <iostream>
#include <numeric>
#define CHECK(v)                                                                                             \
    do {                                                                                                     \
        if (!(v)) {                                                                                          \
            std::cerr << "Fiscal check failed at " << __LINE__ << "  " #v "\n";                              \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
static bool near(double a, double b) {
    return std::abs(a - b) < 1e-6;
}
int main(int argc, char **argv) {
    QDir().mkpath("scratch");
    Terrain m;
    World w(m);
    auto total = [&] {
        double s = 0;
        for (auto &b : w.budgets)
            s += b.cash;
        return s;
    };
    std::array<int, 4> count{};
    std::array<double, 4> residents{};
    for (auto &b : w.budgets) {
        count[b.tier]++;
        residents[b.tier] += b.residents;
    }
    CHECK((count == std::array{1, 16, 380, 2479}));
    for (double n : residents)
        CHECK(n == w.pop);
    for (auto &t : w.towns) {
        CHECK(w.location(t.pos) == t.gov);
        CHECK(w.taxRate(t) == 18);
    }
    const int wa = w.find("Warszawa"), pi = w.find("Piaseczno"), rural = w.find("Gm. Piaseczno"),
              kr = w.find("Kraków"), kon = w.find("Konstancin-Jeziorna");
    CHECK(wa >= 0 && pi >= 0 && rural >= 0 && kr >= 0 && kon >= 0);
    const auto g = w.towns[pi].gov;
    CHECK(w.towns[rural].gov == g && w.towns[wa].gov[County] != g[County]);
    CHECK(w.towns[wa].gov[Region] == g[Region]);
    auto &muni = w.budgets[g[Local]];
    CHECK(muni.residents == w.towns[pi].pop + w.towns[rural].pop);
    auto &county = w.budgets[g[County]];
    auto &region = w.budgets[g[Region]];
    auto &state = w.budgets[0];
    double appeal = w.towns[pi].appeal;
    muni.rate++;
    w.assess();
    CHECK(w.taxRate(w.towns[rural]) == 19 && w.taxRate(w.towns[kon]) == 18);
    CHECK(w.towns[pi].appeal < appeal);
    region.rate++;
    CHECK(w.taxRate(w.towns[wa]) == 19 && w.taxRate(w.towns[kr]) == 18);
    double coverage = w.towns[pi].services[3];
    muni.spending = 0;
    w.assess();
    CHECK(w.towns[pi].services[3] < coverage);
    auto grantStart = total(), balance = muni.cash, parent = county.cash;
    CHECK(w.grant(g[Local], 25));
    CHECK(near(total(), grantStart));
    CHECK(near(muni.cash, balance + 25) && near(county.cash, parent - 25));
    CHECK(!w.grant(0, 5) && !w.grant(g[Local], -50) && !w.grant(g[Local], parent));
    CHECK(near(total(), grantStart));
    auto a = w.towns[pi].pos, b = w.towns[kon].pos, c = w.towns[wa].pos, d = w.towns[kr].pos;
    Project p;
    p.kind = Road;
    p.line = {a, a + P(20, 0)};
    CHECK(w.payerFor(p) == g[Local]);
    p.line = {a, b};
    CHECK(w.payerFor(p) == g[County]);
    p.line = {a, c};
    CHECK(w.payerFor(p) == g[Region]);
    p.line = {a, d};
    CHECK(w.payerFor(p) == 0);
    p.line = {a, d, a};
    CHECK(w.payerFor(p) == 0);
    p.line = {a, b};
    p.kind = Rail;
    CHECK(w.payerFor(p) == g[Region]);
    p.kind = Road;
    p.scale = 3;
    CHECK(w.payerFor(p) == 0);
    p.scale = 1;
    p.kind = Station;
    p.line = {a};
    CHECK(w.payerFor(p) == g[County]);
    p.kind = Signal;
    CHECK(w.payerFor(p) == g[Region]);
    p.kind = Housing;
    auto before = muni.cash;
    double initialState = state.cash;
    CHECK(w.build(p).isEmpty());
    CHECK(w.projects.back().payer == g[Local]);
    CHECK(near(muni.cash, before - 3) && near(state.cash, initialState));
    CHECK(!w.move(4, b));
    CHECK(w.move(4, a + P(30, 0)));
    CHECK(w.erase(4));
    CHECK(near(muni.cash, before - 2.25));
    auto actual = muni.cash;
    muni.cash = 0;
    auto stock = w.materials;
    CHECK(!w.build(p).isEmpty() && w.projects.size() == 4 && stock == w.materials &&
          state.cash == initialState);
    muni.cash = actual;
    p.kind = Road;
    p.line = {a, b};
    CHECK(w.build(p).isEmpty());
    CHECK(near(w.projects.back().cost, -county.capital));
    double prior = total();
    std::array<double, 4> projected{};
    for (int i = State; i <= Local; i++)
        projected[i] = w.forecast(g[i]);
    w.tick();
    double recurring = 0, net = 0;
    for (auto &x : w.budgets) {
        recurring += x.operating();
        net += x.lastTransfers;
    }
    for (int i = State; i <= Local; i++)
        CHECK(near(projected[i], w.budgets[g[i]].operating()));
    CHECK(near(total() - prior, recurring) && near(net, 0));
    CHECK(near(county.maintenance, w.projects.back().cost * .002) && region.maintenance == 0);
    CHECK(near(muni.lastCapital, -2.25) && near(muni.lastTransfers, 25) && muni.transfers == 0);
    CHECK(near(muni.cash, balance + muni.result()));
    CHECK(w.grant(g[County], 5));
    CHECK(w.save("scratch/finance.json"));
    auto saved = w.state();
    w.tick();
    auto next = w.state();
    CHECK(w.load("scratch/finance.json") && w.state() == saved);
    w.tick();
    CHECK(w.state() == next);
    auto write = [](QJsonObject doc) {
        QFile f("scratch/policy-test.json");
        return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(doc).toJson(QJsonDocument::Compact)) > 0;
    };
    auto bad = saved;
    bad["finance"] = QJsonObject{};
    CHECK(write(bad) && !w.load("scratch/policy-test.json") && w.state() == next);
    auto old = saved;
    old.remove("finance");
    old["version"] = 1;
    old["money"] = 1099.;
    old["delta"] = -20.;
    for (int tax : {0, 18, 40}) {
        old["tax"] = tax;
        CHECK(write(old) && w.load("scratch/policy-test.json"));
        CHECK(w.taxRate(w.towns[pi]) == tax && near(total(), 1099.) && w.budgets[0].result() == -20.);
        CHECK(w.projects.back().payer == 0);
    }
    for (int i = 1; i < argc; i++) {
        auto legacy = readJson(argv[i]).object();
        CHECK(w.load(argv[i]) && near(total(), legacy["money"].toDouble()) &&
              w.taxRate(w.towns[wa]) == legacy["tax"].toInt());
        CHECK(w.save("scratch/upgraded.json"));
        auto upgrade = w.state();
        CHECK(w.load("scratch/upgraded.json") && w.state() == upgrade);
    }
    w.reset(false);
    auto n = w.budgets.size();
    CHECK(w.found(a + P(1700, 0)) >= 0);
    w.rebuild();
    CHECK(w.budgets.size() == n && w.towns.back().gov == w.location(w.towns.back().pos));
    CHECK(w.save("scratch/empty-finance.json"));
    auto empty = w.state();
    CHECK(w.load("scratch/empty-finance.json") && w.state() == empty);
    std::cout << "Fiscal hierarchy, revenue, operating costs, grants, project ownership and save migration "
                 "passed.\n";
}
