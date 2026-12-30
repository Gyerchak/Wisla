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
    districtByCode.clear();
    capitals.clear();
    if (continental)
        add("NETWORK", "International works", State, -1);
    int pl = add("PL",
                 continental ? "Poland"
                 : shared    ? "Shared network"
                             : "Poland",
                 State, continental ? 0 : -1);
    for (auto &t : towns) {
        int district = int(&t - towns.data());
        districtByCode[t.code] = district;
        if (!capitals.contains(t.nation))
            capitals[t.nation] = district;
        if (continental && t.nation != "PL") {
            const auto &hub = atlas->hubs[atlas->hubIndex.value(t.code)];
            int state = add(hub.country, atlas->names.value(hub.country), State, 0);
            int region = add(hub.region, hub.regionName, Region, state);
            int county = add(hub.county, hub.countyName, County, region);
            int local = add(hub.code, hub.name, Local, county);
            t.gov = {state, region, county, local};
            for (int id : t.gov)
                budgets[id].residents += t.pop;
            continue;
        }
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
        int region = add(key.left(2), t.province, Region, pl);
        int county = add(key.left(4), it->county, County, region);
        int local = add(key, it->name, Local, county);
        t.gov = {pl, region, county, local};
        for (int id : t.gov)
            budgets[id].residents += t.pop;
    }
    if (continental) {
        for (const auto &t : towns) {
            if (t.coreResidents > towns[capitals.value(t.nation)].coreResidents)
                capitals[t.nation] = int(&t - towns.data());
        }
    }
    // Initial capital is assigned once per government, never once per town marker.
    for (auto &b : budgets)
        b.cash = std::array{shared ? 25000. : 5000., 1800., 180., 110.}[b.tier] +
                 b.residents * std::array{continental ? .0002 : 0., .00065, .00018, .00012}[b.tier];
    if (continental)
        budgets[0].cash = 350000;
}
Jurisdiction World::jurisdiction(QString code) const {
    if (continental && districtByCode.contains(code))
        return towns[districtByCode.value(code)].gov;
    if (foreign.contains(code))
        return {0, budgetIndex.value(code.left(2)), budgetIndex.value("zone-" + code),
                budgetIndex.value(code)};
    auto id = [&](int digits) { return budgetIndex.value(code.left(digits), -1); };
    return {budgetIndex.value("PL"), id(2), id(4), id(6)};
}
Jurisdiction World::location(P p) const {
    auto code = municipalCode(p);
    if (!code.isEmpty())
        return jurisdiction(code);
    // Small gaps from boundary simplification, or a pointer outside the country.
    int nearestId = nearest(p);
    return nearestId >= 0 ? towns[nearestId].gov : Jurisdiction{};
}
int World::ownerAt(P p) {
    const auto gov = location(p);
    double best = 5000;
    int owner = -1;
    for (int i = 0; i < int(towns.size()); ++i)
        if (towns[i].gov == gov) {
            auto d = geo::distance(towns[i].pos, p);
            if (d < best) {
                best = d;
                owner = i;
            }
        }
    return owner < 0 ? found(p) : owner;
}
int World::payerFor(const Project &p) const {
    if (p.line.isEmpty())
        return 0;
    if (p.original)
        return budgetIndex.value("PL");
    if (p.kind == Road && p.scale == 3 && !continental)
        return 0;
    if (international(p))
        return 0;
    auto first = location(p.line.first());
    if (continental && p.kind == Road && p.scale == 3)
        return first[State];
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
    if (continental && geo::length(p.line) > 600000)
        return first[State];
    for (int i = 1; i < p.line.size() && level > State; ++i) {
        P a = p.line[i - 1], b = p.line[i];
        int n = std::max(1, int(std::ceil(geo::distance(a, b) / (continental ? 2000. : 500.))));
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
    double cost = p.original ? geo::length(p.line) * .000012 : p.cost * .002;
    if (p.original && p.utilities)
        cost += utilityInstall(p.utilities, geo::length(p.line)) * .002;
    return cost * (route(p.kind) ? std::array{.65, 1., 1.85}[p.service] * (.4 + .6 * p.intensity()) : 1.);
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
        if (p.payer == id) {
            summary.maintenance += upkeep(p);
            summary.revenue += p.income;
        }
    if (summary.tier == State && (!continental || id != 0))
        nationalPolicy(summary, allocation(summary.code), settled);
    if (continental && id == 0)
        summary.revenue += cargo * .0005;
    summary.revenue += supply.dividend(*this, id);
    return summary.operating();
}
void World::collect(const Town &t) {
    for (int id : t.gov)
        accountForTown(budgets[id], t);
}
void World::settleBudgets() {
    for (const auto &p : projects) {
        budgets[p.payer].maintenance += upkeep(p);
        budgets[p.payer].revenue += p.income;
    }
    for (auto &account : budgets)
        if (account.tier == State && (!continental || account.code != "NETWORK"))
            nationalPolicy(account, allocation(account.code), settled);
    if (continental)
        budgets[0].revenue += cargo * .0005;
    for (int id = 0; id < int(budgets.size()); ++id)
        budgets[id].revenue += supply.dividend(*this, id);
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
    if (continental) {
        auto code = districts.codeAt(p);
        if (!code.isEmpty())
            return code;
        int idx = atlas->hubAt(p);
        return idx < 0 ? QString() : atlas->hubs[idx].code;
    }
    for (auto it = foreign.cbegin(); it != foreign.cend(); ++it)
        if (it->bounds.contains(p) && it->boundary.contains(p))
            return it.key();
    return districts.codeAt(p);
}
bool World::playable(P p) const {
    if (continental)
        return geo::within(p) && (!countryCode(p).isEmpty());
    return map.inside(p) || (shared && foreign.contains(municipalCode(p)));
}
bool World::dryLand(P p) const {
    if (!playable(p))
        return false;
    if (map.land(p).water < .5)
        return true;
    // Tiny coastal sites can be smaller than a continental raster pixel.
    return continental && !geo::polishGrid(p) && nearest(p, 250) >= 0;
}
bool World::international(const Project &project) const {
    if (continental && route(project.kind) && project.line.size() >= 2) {
        auto origin = countryCode(project.line.first());
        for (int i = 1; i < project.line.size(); ++i) {
            auto a = project.line[i - 1], b = project.line[i];
            int steps = std::max(1, int(std::ceil(geo::distance(a, b) / 15000.)));
            for (int j = 1; j <= steps; ++j) {
                auto country = countryCode(a + (b - a) * j / steps);
                if (!country.isEmpty() && origin != country)
                    return true;
            }
        }
        return false;
    }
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

QString World::countryName(QString code) const {
    if (code == "PL")
        return "Poland";
    return continental ? atlas->names.value(code, code) : code;
}
QString World::countryCode(P p) const {
    if (map.inside(p))
        return "PL";
    if (!continental)
        return municipalCode(p).left(2);
    int n = atlas->countryAt(p);
    if (n < 0)
        return {};
    return atlas->nations[n].code == "PL" ? QString() : atlas->nations[n].code;
}
int World::nearCity(P p) const {
    auto code = municipalCode(p);
    if (districtByCode.contains(code))
        return districtByCode.value(code);
    int id = budgetIndex.value(code, -1), best = -1;
    double limit = 1e15;
    for (int i = 0; i < int(towns.size()); ++i)
        if (towns[i].gov[Local] == id) {
            double d = geo::distance(towns[i].pos, p);
            if (d < limit) {
                limit = d;
                best = i;
            }
        }
    return best >= 0 ? best : nearest(p);
}
