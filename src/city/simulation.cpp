#include "simulation.hpp"

namespace {
constexpr int window = 12;
constexpr double maxQueue = 1e9;
struct Demand {
    double population = 0, baseline = 0, homes = 0, jobs = 0, passengers = 0, exports = 0;
    double maintenance = 0, electricity = 0, broadband = 0, access = 0;
    double industry = 0, farming = 0, terminals = 0, roads = 0;
    void include(const Town &t) {
        population += t.pop;
        baseline += t.base;
        homes += t.homes;
        jobs += t.jobs;
        passengers += t.activity;
        exports += t.exported;
        maintenance += t.pop * (t.services[1] + t.services[2] + t.services[3]) / 3;
        electricity += t.pop * t.services[0];
        broadband += t.pop * t.services[4];
        access += t.pop * t.access;
        industry += t.units[Mill];
        farming += t.units[Farm] * (.3 + t.crop);
        terminals += t.units[Station];
    }
};

void stepMonth(CitySimulation &s, const Demand &d, int month) {
    const auto date = QDate(2026, 6, 1).addMonths(month);
    const double count = std::max(1., d.population);
    const double access = d.access / count, grid = d.electricity / count, data = d.broadband / count;
    const double health = .7 + .3 * d.maintenance / count;
    const double room = std::min(1., d.homes / count);
    const double available = d.population * .51 * health * (.8 + .2 * room) + d.passengers * .25;
    const double filled = std::min(available, d.jobs);
    // Daily journey capacity from inherited streets, player roads and transfer hubs.
    const double journeyCapacity = 55 + d.baseline * 1.35 + d.roads * 390 + d.terminals * 220;
    const double loading = 2 + d.baseline * .006 * (1 + .45 * access) + d.terminals * 55 + d.roads * 2;
    const double harvest = (date.month() >= 7 && date.month() <= 10) ? 1.8 : .6;
    const double consignments = d.exports + d.population * .003 + d.industry * 9 + d.farming * harvest * 5;
    const double shift = .55 + .45 * grid;
    double hours = 0, success = 0, minutes = 0, journeys = 0, shipped = 0;
    for (int day = 0; day < date.daysInMonth(); ++day) {
        bool weekend = date.addDays(day).dayOfWeek() > 5;
        const double attendance = weekend ? .36 : 1.;
        const double orders = consignments * (weekend ? .65 : 1.);
        const double due = s.backlog + orders;
        // Remote work reduces peak commuting, but industrial shifts still need a site.
        const double officeShare =
            clamp(1. - (125 * d.industry + 22 * d.farming) / std::max(1., d.jobs), 0., 1.);
        const double trips = 2 * filled * attendance * (1 - .18 * data * officeShare) + d.passengers +
                             d.population * (weekend ? .39 : .18);
        const double trucks = std::min(loading, due) / 4;
        const double saturation = std::min(4., (trips + 2 * trucks) / journeyCapacity);
        const double travel =
            (10 + .011 * std::sqrt(d.population) + 2 * (1 - access)) * (1 + .13 * std::pow(saturation, 3));
        const double punctuality = 1 / (1 + std::max(0., travel - 22.) / 65.);
        const double dispatched = std::min(due, loading * shift * punctuality);
        s.backlog = due - dispatched;
        shipped += dispatched;
        minutes += trips * travel;
        journeys += trips;
        const double supply = 1 - .22 * s.backlog / std::max(1., due);
        hours += attendance * d.jobs;
        success += attendance * filled * shift * punctuality * supply;
    }
    const double total = shipped + s.backlog;
    s.delivery = total > 0 ? clamp(shipped / total, 0., 1.) : 1.;
    s.workforce = hours > 0 ? clamp(success / hours, 0., 1.) : 1.;
    s.commuteMinutes = journeys > 0 ? minutes / journeys : 0;
    // Unserved goods older than roughly two weeks leave the local delivery queue.
    s.backlog = std::min({maxQueue, s.backlog, 14 * consignments});
    s.month = month;
}

bool valid(double value, double upper) {
    return std::isfinite(value) && value >= 0 && value <= upper;
}
bool validSample(const QJsonArray &row, int expected) {
    return row.size() == 5 && row[0].toInt(-1) == expected && valid(row[1].toDouble(-1), 1) &&
           valid(row[2].toDouble(-1), 1) && valid(row[3].toDouble(-1), 10000) &&
           valid(row[4].toDouble(-1), maxQueue);
}
QJsonArray sample(const CitySimulation &s) {
    return {s.month, s.workforce, s.delivery, s.commuteMinutes, s.backlog};
}
} // namespace
void CitySimulation::reset() {
    *this = CitySimulation{};
}
bool CitySimulation::advance(const World &world, int localBudgetId) {
    if (localBudgetId < 0 || localBudgetId >= int(world.budgets.size()) || world.month < 0 ||
        world.month > 1000000)
        return false;
    const auto &b = world.budgets[localBudgetId];
    if (b.tier != Local || b.code.isEmpty() || (area == b.code && world.month <= month))
        return false;
    Demand d;
    bool found = false;
    for (const auto &t : world.towns)
        if (t.gov[Local] == localBudgetId) {
            d.include(t);
            found = true;
        }
    if (!found)
        return false;
    for (const auto &p : world.projects)
        if (p.kind == Road && p.payer == localBudgetId)
            d.roads += geo::length(p.line) * .001 * p.scale * (.65 + .35 * p.service);
    if (area != b.code) {
        reset();
        area = b.code;
    }
    // Catch up short interruptions with the latest known inputs. Never run unbounded
    // catch-up against a remote timestamp or invent data before the owner's first turn.
    if (month < 0 || world.month - month > window) {
        month = world.month - 1;
        history = {};
        backlog = 0;
    }
    while (month < world.month) {
        stepMonth(*this, d, month + 1);
        history.append(sample(*this));
        if (history.size() > window)
            history.removeFirst();
    }
    return true;
}
QJsonObject CitySimulation::state() const {
    return {{"area", area},
            {"month", month},
            {"workforce", workforce},
            {"delivery", delivery},
            {"commuteMinutes", commuteMinutes},
            {"backlog", backlog},
            {"history", history}};
}
bool CitySimulation::restore(const QJsonObject &data) {
    CitySimulation next;
    next.area = data["area"].toString();
    next.month = data["month"].toInt(-2);
    next.workforce = data["workforce"].toDouble(-1);
    next.delivery = data["delivery"].toDouble(-1);
    next.commuteMinutes = data["commuteMinutes"].toDouble(-1);
    next.backlog = data["backlog"].toDouble(-1);
    next.history = data["history"].toArray();
    if (next.month == -1 && data == CitySimulation{}.state()) {
        reset();
        return true;
    }
    if (next.month < 0 || next.month > 1000000 || next.area.isEmpty() || next.area.size() > 64 ||
        next.history.isEmpty() || next.history.size() > window || next.history.size() > next.month + 1 ||
        next.history.last().toArray() != sample(next))
        return false;
    for (int i = 0; i < next.history.size(); ++i)
        if (!validSample(next.history.at(i).toArray(), next.month - int(next.history.size()) + 1 + i))
            return false;
    *this = std::move(next);
    return true;
}
