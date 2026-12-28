#pragma once

#include <array>

namespace housing {
// Small studio, one-bedroom, two-bedroom and larger family dwelling.
using Counts = std::array<int, 4>;
inline constexpr Counts limits{1, 2, 3, 5};
inline constexpr Counts areas{30, 48, 65, 98}; // nominal usable m²

struct Stock {
    int buildings = 0, floors = 0; // sum of storeys across all buildings
    Counts units{};
    int dwellings() const;
    int capacity() const;
    Stock &operator+=(const Stock &other);
};

int defaultFloors(int scale);
Stock design(int style, int floors, double footprint = 312.0);
Stock surveyed(int style, int floors, double footprint);
// Urban share ranges from 0 (rural) to 1 (city). Use baseline population
// for synthetic stock, so moving out never removes existing homes.
Stock synthetic(int population, double urban);
Stock privateStock(int targetCapacity, double urban);

struct Occupancy {
    Counts residents{}, crowdedUnits{}, affected{};
    int displaced = 0; // no dwelling available at all
    int population() const;
    int affectedTotal() const; // residents of crowded units, excluding displaced
    double penalty = 0;        // population-weighted quality-of-life loss, 0 to 0.50
};

Occupancy occupy(const Stock &stock, int population);

// Exact per-building share within the district, without a dwelling array.
Occupancy buildingShare(const Stock &district, const Occupancy &all, const Counts &start, const Stock &block);

struct Household {
    int residents = 0, limit = 0;
    double penalty = 0; // loss for each resident of this dwelling
};
// Zero-based bin and dwelling number. Fuller homes come first in each bin.
Household household(const Stock &stock, const Occupancy &occupancy, int bin, int index);
} // namespace housing
