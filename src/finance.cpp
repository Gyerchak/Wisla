#include "world.hpp"

namespace {
constexpr int baseRate[] = {10, 2, 2, 4};
constexpr int cell = 10000;
int bucket(int x, int y) {
    return 128 * x + y;
}
} // namespace
DistrictMap::DistrictMap() {
    const auto source = readJson("government/areas.json").object();
    for (auto it = source.begin(); it != source.end(); ++it) {
        auto entry = it.value().toObject();
        auto &area = areas[it.key()];
        area.name = entry["name"].toString();
        area.county = entry["county"].toString();
        for (auto ring : entry["rings"].toArray())
            area.boundary.addPolygon(geometry(ring.toArray()));
        area.bounds = area.boundary.boundingRect();
        if (area.bounds.isEmpty())
            throw std::runtime_error("Invalid municipal polygon");
        for (int x = int(area.bounds.left() / cell); x <= int(area.bounds.right() / cell); x++)
            for (int y = int(area.bounds.top() / cell); y <= int(area.bounds.bottom() / cell); y++)
                index[bucket(x, y)].push_back(it.key());
    }
}
QString DistrictMap::codeAt(P p) const {
    auto found = index.constFind(bucket(int(p.x() / cell), int(p.y() / cell)));
    if (found != index.cend())
        for (const auto &code : found.value()) {
            const auto it = areas.constFind(code);
            const auto &area = it.value();
            if (area.bounds.contains(p) && area.boundary.contains(p))
                return code;
        }
    return {};
}
void World::initBudgets() {
    budgets.clear();
    budgetIndex.clear();
    auto add = [&](QString code, QString name, int tier, int parent) {
        if (budgetIndex.contains(code))
            return budgetIndex.value(code);
        int id = int(budgets.size());
        budgetIndex.insert(code, id);
        budgets.push_back({code, name, tier, parent, baseRate[tier]});
        return id;
    };
    add("PL", shared ? "Shared network" : "Poland", State, -1);
    for (auto &t : towns) {
        if (foreign.contains(t.code)) {
            int region = add(t.code.left(2), t.province, Region, 0);
            int county = add("zone-" + t.code, t.name + " area", County, region);
            int local = add(t.code, t.name, Local, county);
            t.gov = {0, region, county, local};
            for (int id : t.gov)
                budgets[id].residents += t.pop;
            continue;
        }
        auto key = t.code.left(6);
        auto it = districts.areas.constFind(key);
        if (it == districts.areas.cend())
            throw std::runtime_error(("Missing jurisdiction " + key).toStdString());
        int region = add(key.left(2), t.province, Region, 0);
        int county = add(key.left(4), it->county, County, region);
        int local = add(key, it->name, Local, county);
        t.gov = {0, region, county, local};
        for (int id : t.gov)
            budgets[id].residents += t.pop;
    }
    // Initial capital is assigned once per government, never once per town marker.
    for (auto &b : budgets)
        b.cash = std::array{shared ? 25000. : 5000., 1800., 180., 110.}[b.tier] +
                 b.residents * std::array{0., .00065, .00018, .00012}[b.tier];
}
Jurisdiction World::jurisdiction(QString code) const {
    if (foreign.contains(code))
        return {0, budgetIndex.value(code.left(2)), budgetIndex.value("zone-" + code),
                budgetIndex.value(code)};
    auto id = [&](int digits) { return budgetIndex.value(code.left(digits), -1); };
    return {0, id(2), id(4), id(6)};
}
Jurisdiction World::location(P p) const {
    auto code = municipalCode(p);
    if (!code.isEmpty())
        return jurisdiction(code);
    // Small gaps from boundary simplification, or a pointer outside the country.
    return towns[nearest(p)].gov;
}
int World::ownerAt(P p) {
    const auto gov = location(p);
    double best = 5000;
    int owner = -1;
    for (int i = 0; i < int(towns.size()); ++i)
        if (towns[i].gov == gov) {
            auto d = dist(towns[i].pos, p);
            if (d < best) {
                best = d;
                owner = i;
            }
        }
    return owner < 0 ? found(p) : owner;
}
int World::payerFor(const Project &p) const {
    if (p.original || p.line.isEmpty() || (p.kind == Road && p.scale == 3))
        return 0;
    if (international(p))
        return 0;
    auto first = location(p.line.first());
    if (shared && !route(p.kind))
        return first[Local];
    if (!route(p.kind)) {
        if (p.kind == Power || p.kind == Signal)
            return first[Region];
        if (p.kind == Station)
            return first[County];
        return first[Local];
    }
    // Find the narrowest jurisdiction containing the entire alignment, even for
    // routes that leave a territory and return to it at the far end.
    int level = p.kind == Road ? Local : Region;
    for (int i = 1; i < p.line.size() && level > State; ++i) {
        P a = p.line[i - 1], b = p.line[i];
        int n = std::max(1, int(std::ceil(dist(a, b) / 500.)));
        for (int j = 1; j <= n && level > State; ++j) {
            auto next = location(a + (b - a) * j / n);
            while (level > State && first[level] != next[level])
                --level;
        }
    }
    return first[level];
}
int World::taxRate(const Town &t) const {
    int rate = 0;
    for (int id : t.gov)
        rate += budgets[id].rate;
    return rate;
}
namespace {
void accountForTown(Budget &budget, const Town &town) {
    const double jobs = std::min(town.pop * .51, town.jobs);
    const double payroll = jobs * town.workforce * town.wage * .00041 * (.5 + .5 * town.appeal);
    const double share = baseRate[budget.tier] / 18.;
    budget.revenue += payroll * budget.rate * .01 + town.exported * .0006 * share;
    const auto effort = std::array{.80, 1., 1.25}[budget.spending];
    budget.services += std::max(town.base, town.pop) * .000024 * share * effort;
}
double upkeep(const Project &p) {
    double cost = p.original ? length(p.line) * .000012 : p.cost * .002;
    return cost * (route(p.kind) ? std::array{.65, 1., 1.85}[p.service] : 1.);
}
void nationalPolicy(Budget &b, int plan, bool settled) {
    if (!settled)
        b.revenue += 50;
    b.services += plan * .05;
}
} // namespace
double World::forecast(int id) const {
    auto summary = budgets[id];
    summary.revenue = summary.services = summary.maintenance = 0;
    for (const auto &t : towns)
        if (t.gov[summary.tier] == id)
            accountForTown(summary, t);
    for (const auto &p : projects)
        if (p.payer == id)
            summary.maintenance += upkeep(p);
    if (id == 0)
        nationalPolicy(summary, plan, settled);
    return summary.operating();
}
void World::collect(const Town &t) {
    for (int id : t.gov)
        accountForTown(budgets[id], t);
}
void World::settleBudgets() {
    for (const auto &p : projects)
        budgets[p.payer].maintenance += upkeep(p);
    nationalPolicy(budgets[0], plan, settled);
    for (auto &b : budgets) {
        b.cash += b.operating();
        b.lastCapital = std::exchange(b.capital, 0.);
        b.lastTransfers = std::exchange(b.transfers, 0.);
    }
}
bool World::grant(int recipient, double amount) {
    if (recipient <= 0 || recipient >= int(budgets.size()) || !std::isfinite(amount) || amount <= 0)
        return false;
    auto &child = budgets[recipient];
    auto &parent = budgets[child.parent];
    if (parent.cash < amount)
        return false;
    parent.cash -= amount;
    parent.transfers -= amount;
    child.cash += amount;
    child.transfers += amount;
    assess();
    return true;
}
QJsonObject World::finances() const {
    QJsonObject accounts;
    for (auto &b : budgets)
        accounts[b.code] = QJsonArray{b.rate,        b.spending, b.cash,      b.revenue,     b.services,
                                      b.maintenance, b.capital,  b.transfers, b.lastCapital, b.lastTransfers};
    QJsonArray sponsors;
    for (auto &p : projects)
        sponsors.append(budgets[p.payer].code);
    return {{"accounts", accounts}, {"payers", sponsors}};
}
bool World::validFinances(const QJsonObject &data, int projectCount) const {
    auto accounts = data["accounts"].toObject();
    auto payers = data["payers"].toArray();
    if (accounts.size() != int(budgets.size()) || payers.size() != projectCount)
        return false;
    for (auto &b : budgets) {
        auto a = accounts[b.code].toArray();
        if (a.size() != 10 || a[0].toInt(-1) < 0 || a[0].toInt() > maxRate[b.tier] || a[1].toInt(-1) < 0 ||
            a[1].toInt() > 2)
            return false;
        for (auto value : a)
            if (!value.isDouble() || !std::isfinite(value.toDouble()))
                return false;
    }
    for (int i = 0; i < projectCount; i++)
        if (!budgetIndex.contains(payers[i].toString()) || (i < 4 && payers[i] != "PL"))
            return false;
    return true;
}
void World::restoreFinances(const QJsonObject &data) {
    if (data["version"] == 1) {
        // Old saves had a single treasury. Keep the money, prior projects and
        // operating result there. Preserve the total old rate, including its 40% maximum.
        const int tax = clamp(data["tax"].toInt(), 0, 40);
        int remain = tax;
        std::array<int, 4> rates{};
        for (int tier : {Local, County, Region}) {
            rates[tier] = std::min(maxRate[tier], qRound(baseRate[tier] * tax / 18.));
            remain -= rates[tier];
        }
        for (int tier : {State, Region, County, Local}) {
            int assign = std::min(maxRate[tier] - rates[tier], remain);
            rates[tier] += assign;
            remain -= assign;
        }
        for (auto &b : budgets) {
            b.rate = rates[b.tier];
            b.cash = 0;
        }
        budgets[0].cash = data["money"].toDouble();
        double result = data["delta"].toDouble();
        budgets[0].revenue = std::max(0., result);
        budgets[0].services = std::max(0., -result);
        return;
    }
    auto finance = data["finance"].toObject();
    auto accounts = finance["accounts"].toObject();
    for (auto &b : budgets) {
        auto a = accounts[b.code].toArray();
        b.rate = a[0].toInt();
        b.spending = a[1].toInt();
        b.cash = a[2].toDouble();
        b.revenue = a[3].toDouble();
        b.services = a[4].toDouble();
        b.maintenance = a[5].toDouble();
        b.capital = a[6].toDouble();
        b.transfers = a[7].toDouble();
        b.lastCapital = a[8].toDouble();
        b.lastTransfers = a[9].toDouble();
    }
    auto payers = finance["payers"].toArray();
    for (int i = 0; i < int(projects.size()); i++)
        projects[i].payer = budgetIndex.value(payers[i].toString());
}

QString World::municipalCode(P p) const {
    for (auto it = foreign.cbegin(); it != foreign.cend(); ++it)
        if (it->bounds.contains(p) && it->boundary.contains(p))
            return it.key();
    return districts.codeAt(p);
}
bool World::playable(P p) const {
    return map.inside(p) || (shared && foreign.contains(municipalCode(p)));
}
bool World::dryLand(P p) const {
    return playable(p) && map.land(p).water < .5;
}
bool World::international(const Project &project) const {
    if (!shared || !route(project.kind) || project.line.size() < 2)
        return false;
    auto a = municipalCode(project.line.first()), b = municipalCode(project.line.last());
    return a != b && (foreign.contains(a) || foreign.contains(b));
}
int World::districtFor(int localId) const {
    for (int i = 0; i < fixedTowns; ++i)
        if (towns[i].gov[Local] == localId)
            return i;
    return -1;
}
