#ifdef NDEBUG
#undef NDEBUG
#endif
#include "housing.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace housing;

static void check(const Stock &stock, int population) {
    auto o = occupy(stock, population);
    int housed = 0;
    double loss = .50 * o.displaced;
    for (int i = 0; i < 4; ++i) {
        int count = 0, crowded = 0, affected = 0;
        for (int j = 0; j < stock.units[i]; ++j) {
            auto h = household(stock, o, i, j);
            assert(h.limit == limits[i]);
            count += h.residents;
            if (h.residents > h.limit) {
                ++crowded;
                affected += h.residents;
                assert(h.penalty > .10 && h.penalty <= .50);
                loss += h.penalty * h.residents;
            } else {
                assert(h.penalty == 0);
            }
        }
        assert(count == o.residents[i] && affected == o.affected[i] && crowded == o.crowdedUnits[i]);
        housed += count;
    }
    assert(population == housed + o.displaced);
    assert(std::abs(loss - o.penalty * population) < 1e-8);
    assert(population <= stock.capacity() || o.penalty > 0);
}

int main() {
    check({}, 0);
    assert(surveyed(0, 1, 10).capacity() == 1);
    assert(surveyed(0, 2, 120).capacity() == 5);
    assert(surveyed(0, 2, 120).dwellings() == 1);
    assert(design(0, 2, 120).dwellings() > 1);
    check({}, 34);
    Stock pair{1, 1, {0, 2, 0, 0}};
    auto o = occupy(pair, 5);
    assert(o.affectedTotal() == 3 && o.crowdedUnits[1] == 1);
    assert(std::abs(o.penalty - .14) < 1e-12);
    assert(household(pair, o, 1, 0).residents == 3);
    assert(household(pair, o, 1, 1).penalty == 0);
    assert(household(pair, o, 1, 2).limit == 0);
    assert(household(pair, o, -1, 0).limit == 0);
    assert(defaultFloors(1) == 2 && defaultFloors(2) == 6 && defaultFloors(3) == 16);
    for (int style = 0; style < 6; ++style) {
        Stock previous{};
        for (int floors = 1; floors <= 30; ++floors) {
            auto s = design(style, floors);
            assert(s.floors == floors && s.buildings == 1 && s.capacity() > previous.capacity());
            assert(design(style, floors, 624).capacity() > s.capacity());
            for (int i = 0; i < 4; ++i)
                assert(s.units[i] >= previous.units[i]);
            for (int population = 0; population < 2 * s.capacity(); ++population)
                check(s, population);
            previous = s;
        }
        assert(design(style, 31).floors == 30 && surveyed(style, 31, 312).floors == 31);
        std::cout << style << " capacity at 2, 6, 16 floors";
        for (int scale = 1; scale <= 3; ++scale)
            std::cout << ' ' << design(style, defaultFloors(scale)).capacity();
        std::cout << '\n';
    }
    for (double urban : {0., .5, 1.}) {
        Stock previous{};
        for (int n = 0; n <= 3203; ++n) {
            auto s = synthetic(n, urban);
            assert(s.capacity() >= n && s.floors >= s.buildings && s.dwellings() >= s.buildings);
            auto p = privateStock(n, urban);
            assert(p.capacity() <= n && n - p.capacity() <= 8);
            for (int i = 0; i < 4; ++i)
                assert(p.units[i] >= previous.units[i]);
            previous = p;
        }
    }
    Stock mixed{1, 4, {10, 0, 0, 10}};
    auto constrained = occupy(mixed, 40);
    assert(constrained.affectedTotal() == 2 && constrained.crowdedUnits[0] == 1);
    assert(household(mixed, constrained, 0, 0).penalty > .29);
    assert(household(mixed, constrained, 0, 1).penalty == 0);
    assert(household(mixed, constrained, 3, 0).penalty == 0);
    Stock row{};
    for (int i = 0; i < 10; i++)
        row += design(i % 6, i + 1);
    for (int n = 0; n < row.capacity() * 2; ++n) {
        Stock offset{};
        auto all = occupy(row, n);
        int housed = 0, affected = 0;
        double loss = 0;
        for (int i = 0; i < 10; i++) {
            auto block = design(i % 6, i + 1);
            auto slice = buildingShare(row, all, offset.units, block);
            housed += slice.population();
            affected += slice.affectedTotal();
            loss += slice.population() * slice.penalty;
            offset += block;
        }
        assert(housed == n && affected == all.affectedTotal() && std::abs(loss - n * all.penalty) < 1e-8);
    }
    auto large = synthetic(2'000'000, 1.);
    large += privateStock(150'000, 1.);
    assert(occupy(large, large.capacity() + 1).affectedTotal() >= 2);
    assert(occupy(large, 100'000'000).affectedTotal() == 100'000'000);
}
