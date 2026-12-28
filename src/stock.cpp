#include "world.hpp"
#include <numeric>

namespace {
// Largest remainders preserve the official dwelling count exactly. Census
// totals and mapped polygons describe the same stock and must never be added.
housing::Counts apportion(int n, housing::Counts weights) {
    housing::Counts parts{};
    qint64 sum = std::accumulate(weights.begin(), weights.end(), 0LL);
    if (!sum)
        return parts;
    int left = n;
    std::array<qint64, 4> remainder{};
    for (int i = 0; i < 4; i++) {
        parts[i] = int(qint64(n) * weights[i] / sum);
        left -= parts[i];
        remainder[i] = qint64(n) * weights[i] % sum;
    }
    while (left-- > 0) {
        auto largest = std::max_element(remainder.begin(), remainder.end());
        ++parts[largest - remainder.begin()];
        *largest = -1;
    }
    return parts;
}
} // namespace

void World::initHousing() {
    // Embedded summaries keep the monthly simulation independent of streamed
    // geometry and do not require players to download the map again.
    static const auto inventory = readJson(":/src/dwellings.json").object();
    static const auto survey = readJson(":/src/survey.json").object();
    for (auto &t : towns) {
        auto data = inventory.value(t.code).toArray();
        auto rows = survey.value(t.code).toArray();
        auto &base = t.baseHomes;
        t.surveyed = !rows.isEmpty();
        t.statistical = data.size() >= 2;
        if (t.surveyed) {
            for (auto entry : rows) {
                auto row = entry.toArray();
                int buildings = row.at(2).toInt(), floors = row.at(0).toInt();
                base.buildings += buildings;
                base.floors += buildings * (floors ? floors : 2);
                for (int i = 0; i < 4; i++)
                    base.units[i] += row.at(i + 4).toInt();
            }
            if (t.statistical) {
                t.dwellingFactor = double(data.at(0).toInt()) / std::max(1, base.dwellings());
                base.units = apportion(data.at(0).toInt(), base.units);
                base.floors = qRound(double(base.floors) * data.at(1).toInt() / base.buildings);
                base.buildings = data.at(1).toInt();
            }
        } else if (t.statistical) {
            int n = data.at(0).toInt();
            base.buildings = data.at(1).toInt();
            // Count small homes and additional flats separately. A rural
            // single-family house may have two floors and still be one home.
            int houses = clamp(base.buildings - (n - base.buildings) / 16, 0, n);
            base.units = apportion(houses, {1, 2, 5, 12});
            auto flats = apportion(n - houses, {3, 8, 6, 3});
            for (int i = 0; i < 4; i++)
                base.units[i] += flats[i];
            base.floors = houses + houses / 2 + std::max(base.buildings - houses, (n - houses + 3) / 4);
        } else {
            base = housing::synthetic(qRound(t.base), !t.rural);
        }
    }
}
