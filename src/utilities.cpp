#include "world.hpp"
#include <numbers>
namespace {
constexpr std::array<double, 5> demandPerPerson{.00055, .12, .108, .00068, 1.};
constexpr std::array<double, 5> plant{26.4, 2160, 2268, 16.32, 60000};
constexpr std::array<double, 5> reach{1200, 70, 45, 24, 2000};
constexpr std::array<double, 5> lineCapacity{85, 6400, 4500, 22, 150000};
constexpr std::array<double, 5> losses{.00008, .00095, .0008, .0085, .00001};
} // namespace
double utilityInstall(int mask, double metres) {
    double fee = 0;
    for (int k = 0; k < 5; ++k)
        if (mask & (1 << k))
            fee += std::array{.62, .49, .5, .75, .14}[k];
    return fee * metres * .001;
}
void World::buildConduits() {
    distribution.clear();
    for (int id = 0; id < int(projects.size()); ++id) {
        const auto &p = projects[id];
        if (!route(p.kind) || !p.utilities || p.kind == Ship)
            continue;
        auto stops = FlowGraph::stops(towns, p);
        for (int i = 1; i < int(stops.size()); ++i) {
            auto &[s, a] = stops[i - 1];
            auto &[t, b] = stops[i];
            if (a == b)
                continue;
            double km = std::max(t - s, geo::distance(towns[a].pos, towns[b].pos)) * .001;
            distribution.push_back({id, a, b, std::max(.01, km)});
        }
    }
}
void World::utilities() {
    const double sun = std::cos((month - .5) * std::numbers::pi / 6.);
    for (auto &t : towns) {
        auto &m = t.utility;
        m.sent.fill(0);
        m.received.fill(0);
        const double season = std::sin((month + 5) * .81 + t.pos.x() * .000013 + t.pos.y() * .000007);
        const double latitude =
            geo::polishGrid(t.pos) ? 52 + (t.pos.y() - 459000) / 111195. : geo::degrees(t.pos).y();
        const double climate = clamp((latitude - 19.) / 45., 0., 1.4);
        m.temperature = 29. - .61 * (latitude - 20) - .0058 * std::max(0., t.grade) +
                        sun * (4 + 10 * climate) + season * 2;
        m.wind = clamp(4.5 - 1.6 * sun + 2 * season + .0004 * t.grade, 1., 15.);
        m.rain = clamp(18 + 62 * t.trees + 34 * t.crop + 52 * t.river + 11 * season + 6 * sun, 3., 230.);
        m.radiation = clamp(.65 + .26 * sun - .17 * climate + .045 * season, .07, .95);
        m.generation = m.plants[0] + m.plants[1] * clamp(std::pow(m.wind / 9, 2), .04, 1.) +
                       m.plants[2] * m.radiation + m.plants[3] * clamp(t.stock * (.47 + 3 * t.river), 0., 1.);
    }
    for (int k = 0; k < 5; ++k) {
        for (auto &t : towns) {
            auto &m = t.utility;
            const auto tier = k == 0 || k == 4 ? Region : Local;
            double weather = 1;
            if (k == 3)
                weather = clamp((21 - m.temperature) / 18, .14, 2.);
            if (k == 1 || k == 2)
                weather = 1 + .016 * std::max(0., m.temperature - 24.);
            if (k == 0)
                weather = 1 + .012 * std::max(0., std::abs(m.temperature - 16) - 10);
            const double users = std::max(100., t.pop);
            const double plantUse =
                t.units[Mill] * (k == 0 ? 280 : 110) + t.units[Farm] * (k == 1 ? 150 : 30);
            m.demand[k] = (users * weather + plantUse) * demandPerPerson[k];
            const double inherited = t.base * (k == 3 ? .92 : 1.04) * demandPerPerson[k];
            m.produced[k] = (inherited + (k == 0 ? m.generation : t.units[Power + k] * plant[k])) *
                            budgets[t.gov[tier]].effectiveness();
            if (k > 0)
                m.produced[k] *= .18 + .82 * t.services[0];
            if (k == 1)
                m.produced[k] *= std::min(1., t.stock * 1.4) * t.quality;
        }
        // Each transfer consumes the sender's surplus and a finite corridor capacity.
        for (auto &link : distribution) {
            const auto &p = projects[link.project];
            link.flows[k] = 0;
            if (!(p.utilities & (1 << k)) || link.km > reach[k])
                continue;
            auto supply = [k](const UtilityState &m) {
                return m.produced[k] - m.sent[k] + m.received[k] - m.demand[k];
            };
            auto *sender = &towns[link.a].utility;
            auto *receiver = &towns[link.b].utility;
            int sign = 1;
            if (supply(*sender) < 0) {
                std::swap(sender, receiver);
                sign = -1;
            }
            if (supply(*sender) <= 0 || supply(*receiver) >= 0)
                continue;
            double efficiency = std::exp(-link.km * losses[k]);
            double quantity =
                std::min({supply(*sender), -supply(*receiver) / efficiency, lineCapacity[k] * p.scale});
            sender->sent[k] += quantity;
            receiver->received[k] += quantity * efficiency;
            link.flows[k] = quantity * sign;
        }
        for (auto &t : towns) {
            const auto &m = t.utility;
            t.services[k] = clamp((m.produced[k] - m.sent[k] + m.received[k]) / m.demand[k], 0., 1.);
            if (k == 3) {
                double homes = std::max(100., t.pop);
                double coverage =
                    (t.base * .92 + t.units[Heat] * 24000.) * budgets[t.gov[Local]].effectiveness() / homes;
                t.services[k] = std::min(t.services[k], coverage + m.received[k] / m.demand[k]);
            }
        }
    }
}
