#include "game.hpp"
#include "housing.hpp"
#include <numeric>

using namespace paint;

void Game::housingLedger(QPainter &p) {
    constexpr int right = Qt::AlignRight | Qt::AlignVCenter;
    const Color warning("#a7442e"), pale("#e6ebe4");
    const auto &district = w.towns[selected];
    const auto closeLedger = [this] { ledger = false; };
    R screenRect(0, 0, W, H);
    p.fillRect(screenRect, Color(4, 17, 26, 164));
    hit(screenRect, closeLedger);
    R frame(W / 2 - 504, H / 2 - 319, 1008, 638);
    card(p, frame, paper);
    hit(frame);
    const double x = frame.x() + 24, y = frame.y(), side = x + 584;
    auto caption = [&](double xx, double yy, double width, QString label, Color color,
                       int align = Qt::AlignLeft | Qt::AlignVCenter) {
        text(p, {xx, y + yy, width, 22}, label, 11, color, 700, align, true);
    };
    auto loss = [](double value) {
        return value > 0 && value < .00005 ? QString("<0.01 pts")
                                           : QString::number(value * 100, 'f', 2) + " pts";
    };

    // Sum district outcomes. Pooling homes across Poland would let distant
    // vacancies cancel local crowding and understate the quality penalty.
    housing::Stock stock;
    housing::Occupancy occupancy;
    double weightedLoss = 0, population = 0;
    auto include = [&](const Town &town) {
        stock += town.stockHomes;
        const auto &o = town.occupancy;
        for (int i = 0; i < 4; ++i) {
            occupancy.residents[i] += o.residents[i];
            occupancy.affected[i] += o.affected[i];
            occupancy.crowdedUnits[i] += o.crowdedUnits[i];
        }
        occupancy.displaced += o.displaced;
        int people = std::accumulate(o.residents.begin(), o.residents.end(), o.displaced);
        population += people;
        weightedLoss += people * o.penalty;
    };
    if (ledgerNational) {
        for (const auto &town : w.towns)
            include(town);
    } else {
        include(district);
    }
    std::array<housing::Stock, 6> built{};
    for (const auto &pr : w.projects)
        if (pr.kind == Housing && !pr.original && (ledgerNational || pr.owner == selected)) {
            int index = clamp(pr.style, 0, 5);
            built[index] += housing::design(index, pr.storeys());
        }

    QString source = !w.settled             ? "Empty start"
                     : ledgerNational       ? "All districts"
                     : district.surveyed    ? "GUS totals · BDOT10k floor mix"
                     : district.statistical ? "GUS housing statistics"
                                            : "Estimated housing";
    caption(x, 13, 623, "HOUSING LEDGER   /   " + source.toUpper(), teal);
    text(p, {x, y + 34, 610, 38},
         ledgerNational ? QString((w.shared || w.continental) ? "All areas" : "Poland") : district.name, 25,
         ink, 740);
    btn(
        p, {x + 639, y + 21, 132, 39}, "District", [this] { ledgerNational = false; }, !ledgerNational,
        ITarget, district.name);
    btn(
        p, {x + 778, y + 21, 124, 39}, (w.shared || w.continental) ? "All areas" : "Poland",
        [this] { ledgerNational = true; }, ledgerNational, IMap);
    btn(p, {x + 921, y + 21, 39, 39}, "", closeLedger, false, IClose);

    box(p, {x, y + 82, 960, 77}, ink, 11);
    auto metric = [&](int index, QString label, int value) {
        double xx = x + index * 160 + 15;
        if (index)
            p.fillRect(R(xx - 15, y + 97, 1, 47), Color("#374d56"));
        caption(xx, 91, 137, label, dim);
        text(p, {xx, y + 111, 139, 37}, num(value), 20, index < 4 ? white : value ? gold : mint, 700);
    };
    metric(0, "BUILDINGS", stock.buildings);
    metric(1, "EST. FLOORS", stock.floors);
    metric(2, "DWELLINGS", stock.dwellings());
    metric(3, "PLACES", stock.capacity());
    metric(4, "CROWDED PEOPLE", occupancy.affectedTotal());
    metric(5, "DISPLACED", occupancy.displaced);

    static const QString sizes[] = {"Studio", "One bedroom", "Two bedrooms", "Family"};
    caption(x, 173, 208, "DWELLINGS BY SIZE", teal);
    caption(x + 208, 173, 352, "SELECT A ROW TO INSPECT A HOME", muted, right);
    caption(x + 12, 199, 144, "TYPE", muted);
    caption(x + 152, 199, 56, "LIMIT", muted, right);
    caption(x + 212, 199, 98, "HOMES", muted, right);
    caption(x + 315, 199, 103, "RESIDENTS", muted, right);
    caption(x + 424, 199, 123, "CROWDED HOMES", muted, right);
    ledgerBin = clamp(ledgerBin, 0, 3);
    for (int i = 0; i < 4; ++i) {
        double yy = y + 224 + i * 44;
        R row(x, yy, 560, 40);
        bool active = ledgerBin == i;
        box(p, row, active ? mint : row.contains(pointer) ? Color("#d4e4dc") : pale, 7);
        hit(
            row,
            [this, i] {
                ledgerBin = i;
                ledgerUnit = 0;
            },
            "Browse " + sizes[i].toLower() + " dwellings in " + district.name);
        text(p, {x + 12, yy, 137, 40}, sizes[i], 14, ink, active ? 720 : 550);
        text(p, {x + 152, yy, 56, 40}, num(housing::limits[i]), 14, ink, 660, right);
        text(p, {x + 212, yy, 98, 40}, num(stock.units[i]), 14, ink, 600, right);
        text(p, {x + 315, yy, 103, 40}, num(occupancy.residents[i]), 14, ink, 600, right);
        text(p, {x + 424, yy, 123, 40}, num(occupancy.crowdedUnits[i]), 14,
             occupancy.crowdedUnits[i] ? warning : ink, 650, right);
    }

    static const QString styles[] = {"Old town", "Modernist", "Brutalist", "Panel", "Glass", "New build"};
    caption(side, 173, 376, "YOUR HOUSING PROJECTS", teal);
    caption(side, 199, 108, "BLUEPRINT", muted);
    caption(side + 112, 199, 80, "BUILDINGS", muted, right);
    caption(side + 197, 199, 78, "FLOORS", muted, right);
    caption(side + 281, 199, 95, "PLACES", muted, right);
    for (int i = 0; i < 6; ++i) {
        double yy = y + 222 + 30 * i;
        const auto &s = built[i];
        Color color = s.buildings ? ink : muted;
        text(p, {side, yy, 110, 29}, styles[i], 14, color, 580);
        text(p, {side + 112, yy, 80, 29}, num(s.buildings), 14, color, 600, right);
        text(p, {side + 197, yy, 78, 29}, num(s.floors), 14, color, 600, right);
        text(p, {side + 281, yy, 95, 29}, num(s.capacity()), 14, color, 600, right);
        p.fillRect(R(side, yy + 29, 376, 1), line);
    }

    // The browser always stays in the selected district, even when comparing
    // national totals. A unit's ordinal denotes its current occupancy rank.
    box(p, {x, y + 417, 560, 197}, white, 11, line);
    caption(x + 16, 429, 525, "SIMULATED HOME   /   " + district.name.toUpper(), teal);
    const int n = district.stockHomes.units[ledgerBin];
    ledgerUnit = clamp(ledgerUnit, 0, std::max(0, n - 1));
    if (n) {
        auto home = housing::household(district.stockHomes, district.occupancy, ledgerBin, ledgerUnit);
        QString label = sizes[ledgerBin] + "   " + num(ledgerUnit + 1) + " / " + num(n);
        text(p, {x + 16, y + 455, 407, 35}, label, 18, ink, 700);
        btn(
            p, {x + 453, y + 453, 42, 37}, "", [this, n] { ledgerUnit = (ledgerUnit + n - 1) % n; }, false,
            IBack, "Previous dwelling");
        btn(
            p, {x + 502, y + 453, 42, 37}, "", [this, n] { ledgerUnit = (ledgerUnit + 1) % n; }, false, INext,
            "Next dwelling");
        auto field = [&](double offset, QString name, QString value, Color color) {
            caption(x + offset, 503, 167, name, muted);
            text(p, {x + offset, y + 524, 167, 35}, value, 20, color, 700);
        };
        field(16, "RESIDENTS", num(home.residents), ink);
        field(172, "HOUSEHOLD LIMIT", num(home.limit), ink);
        field(352, "LOSS PER RESIDENT", loss(home.penalty), home.penalty ? warning : teal);
        QString state = home.penalty ? "Overcrowded" : home.residents ? "Within limit" : "Vacant";
        text(p, {x + 16, y + 567, 273, 33}, state + "   ·   Fullest first", 13, home.penalty ? warning : teal,
             650);
        btn(p, {x + 302, y + 567, 114, 33}, "Fullest", [this] { ledgerUnit = 0; });
        btn(p, {x + 423, y + 567, 121, 33}, "Least full", [this, n] { ledgerUnit = n - 1; });
    } else {
        text(p, {x + 16, y + 476, 525, 36}, "No homes of this size in this district", 18, ink, 680);
        text(p, {x + 16, y + 516, 525, 29}, "Select another size or build housing here.", 14, muted);
    }

    box(p, {side, y + 417, 376, 197}, pale, 11);
    caption(side + 16, 429, 345, "QUALITY OF LIFE   /   MEAN LOSS", teal);
    text(p, {side + 16, y + 451, 345, 39}, loss(population ? weightedLoss / population : 0), 25,
         weightedLoss ? warning : ink, 710);
    text(p, {side + 16, y + 490, 345, 26}, "Weighted across " + num(population) + " residents", 14, ink, 570);
    p.fillRect(R(side + 16, y + 524, 344, 1), Color("#cbd7ce"));
    text(p, {side + 16, y + 531, 345, 24}, "Overcrowding costs each resident 10 points", 13, ink);
    text(p, {side + 16, y + 554, 345, 24}, "plus 40 × the share above the limit.", 13, ink);
    text(p, {side + 16, y + 577, 345, 24}, "Displaced residents lose 50 points each.", 13, ink);
}
