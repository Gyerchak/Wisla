#include "housing.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace housing {
namespace {
int total(const Counts &counts) {
    return std::accumulate(counts.begin(), counts.end(), 0);
}

// Each layout repeats a mix of 20 homes. Precompute every partial mix at
// compile time so adding a floor can only add homes, never change earlier ones.
struct Layout {
    std::array<Counts, 21> prefix{};
    std::array<int, 21> cost{};

    constexpr Layout(Counts mix, Counts weights) {
        Counts due{};
        for (int n = 1; n <= 20; ++n) {
            for (int i = 0; i < 4; ++i)
                due[i] += mix[i];
            auto next = std::max_element(due.begin(), due.end());
            *next -= 20;
            auto size = next - due.begin();
            prefix[n] = prefix[n - 1];
            ++prefix[n][size];
            cost[n] = cost[n - 1] + weights[size];
        }
    }

    Counts fit(int budget, bool roundUp = false) const {
        int full = budget / cost.back(), rest = budget % cost.back();
        auto end = roundUp ? std::lower_bound(cost.begin(), cost.end(), rest)
                           : std::upper_bound(cost.begin(), cost.end(), rest) - 1;
        Counts result = prefix[end - cost.begin()];
        for (int i = 0; i < 4; ++i)
            result[i] += full * prefix.back()[i];
        return result;
    }
};

// Gameplay assumptions in the same order as the construction menu.
// Usable share excludes exterior walls, stairs, shafts and common space.
struct Plan {
    double usable;
    Layout layout;
};
constexpr Plan plans[]{
    {.74, {{2, 5, 8, 5}, areas}}, // Old town
    {.79, {{3, 7, 7, 3}, areas}}, // Modernist
    {.77, {{2, 7, 9, 2}, areas}}, // Brutalist
    {.82, {{4, 7, 7, 2}, areas}}, // Panel
    {.72, {{5, 8, 5, 2}, areas}}, // Glass
    {.81, {{3, 8, 6, 3}, areas}}, // New build
};

Stock estimate(int target, double urban, bool roundUp) {
    constexpr Layout village{{1, 2, 5, 12}, limits}, city{{3, 8, 6, 3}, limits};
    int urbanPlaces = int(std::round(target * std::clamp(urban, 0., 1.)));
    Stock houses{}, blocks{};
    houses.units = village.fit(target - urbanPlaces, roundUp);
    houses.buildings = houses.dwellings();
    houses.floors = houses.buildings + houses.buildings / 2;
    blocks.units = city.fit(urbanPlaces, roundUp);
    blocks.floors = (blocks.dwellings() + 3) / 4;
    blocks.buildings = (blocks.floors + 4) / 5;
    houses += blocks;
    return houses;
}
} // namespace

int Stock::dwellings() const {
    return total(units);
}
int Stock::capacity() const {
    return std::inner_product(units.begin(), units.end(), limits.begin(), 0);
}
Stock &Stock::operator+=(const Stock &other) {
    buildings += other.buildings;
    floors += other.floors;
    for (int i = 0; i < 4; ++i)
        units[i] += other.units[i];
    return *this;
}

int defaultFloors(int scale) {
    return std::array{2, 6, 16}[std::clamp(scale, 1, 3) - 1];
}

static Stock building(int style, int floors, double footprint, bool mapped) {
    const Plan &plan = plans[std::clamp(style, 0, 5)];
    floors = std::max(floors, 1);
    double usable = footprint * floors * plan.usable;
    if (!(usable > 0 && usable <= 2'000'000'000))
        return {};
    if (mapped && floors <= 2 && footprint * floors <= 300.) {
        // A small low-rise residential footprint is treated as one family home.
        Counts single{};
        ++single[std::upper_bound(areas.begin() + 1, areas.end(), usable) - (areas.begin() + 1)];
        return {1, floors, single};
    }
    if (!mapped && usable < areas[0])
        return {};
    Counts units = plan.layout.fit(int(usable));
    if (!total(units))
        units[usable >= areas[1] ? 1 : 0] = 1;
    return {1, floors, units};
}

Stock design(int style, int floors, double footprint) {
    return building(style, std::clamp(floors, 1, 30), footprint, false);
}

Stock surveyed(int style, int floors, double footprint) {
    return building(style, floors, footprint, true);
}

Stock synthetic(int population, double urban) {
    return estimate(int(std::ceil(std::max(0, population) * 1.044)), urban, true);
}

Stock privateStock(int targetCapacity, double urban) {
    return estimate(std::max(0, targetCapacity), urban, false);
}

int Occupancy::population() const {
    return total(residents) + displaced;
}

Occupancy buildingShare(const Stock &district, const Occupancy &all, const Counts &start,
                        const Stock &block) {
    Occupancy result;
    int excess = 0;
    for (int i = 0; i < 4; i++) {
        const int homes = district.units[i], n = block.units[i], k = start[i];
        if (!n || !homes)
            continue;
        // Interleave fuller homes within each size class. Adjacent ranges
        // telescope so their resident and crowded-home counts add up exactly.
        const auto prefix = [&](int j) { return int(1LL * j * all.residents[i] / homes); };
        const int occupants = prefix(k + n) - prefix(k);
        const int extra = std::max(0, occupants - n * limits[i]);
        result.residents[i] = occupants;
        result.crowdedUnits[i] = std::min(n, extra);
        result.affected[i] = result.crowdedUnits[i] * limits[i] + extra;
        excess += extra;
    }
    if (result.population())
        result.penalty = (.10 * result.affectedTotal() + .40 * excess) / result.population();
    return result;
}

int Occupancy::affectedTotal() const {
    return total(affected);
}

Occupancy occupy(const Stock &stock, int population) {
    Occupancy result{};
    if (population <= 0)
        return result;
    int capacity = stock.capacity();
    if (!capacity) {
        result.displaced = population;
        result.penalty = .50;
        return result;
    }
    // Expected household sizes by unit type (tenths). Different demand
    // means two people can share a studio even if a large home has a spare
    // room. Apportion without truncating or deleting any resident.
    constexpr Counts demand{14, 21, 28, 37};
    long long weights = std::inner_product(stock.units.begin(), stock.units.end(), demand.begin(), 0LL);
    int remaining = population, excess = 0;
    for (int i = 0; i < 4 && weights; i++) {
        const int units = stock.units[i];
        const long long weight = 1LL * units * demand[i];
        const int share = int((remaining * weight + weights / 2) / weights);
        result.residents[i] = share;
        remaining -= share;
        weights -= weight;
        const int extra = std::max(0, share - units * limits[i]);
        result.crowdedUnits[i] = std::min(units, extra);
        result.affected[i] = result.crowdedUnits[i] * limits[i] + extra;
        excess += extra;
    }
    // Each occupant of a crowded home loses .10 + .40 * (extra / occupants).
    // Weighting by all occupants cancels the denominator within each home.
    result.penalty = (.10 * result.affectedTotal() + .40 * excess) / population;
    return result;
}

Household household(const Stock &stock, const Occupancy &occupancy, int bin, int index) {
    if (bin < 0 || bin >= 4 || index < 0 || index >= stock.units[bin])
        return {};
    int count = stock.units[bin], residents = occupancy.residents[bin];
    int people = residents / count + (index < residents % count);
    int limit = limits[bin];
    return {people, limit, people > limit ? .10 + .40 * (people - limit) / people : 0.};
}
} // namespace housing
