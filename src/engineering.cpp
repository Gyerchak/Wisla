#include "engineering.hpp"
#include <queue>
namespace engineering {
namespace {
struct Basis {
    P origin;
    double sx;
    P direction, normal;
    Basis(P a, P b) : origin(a), sx(geo::scaleX(a)) {
        P v = b - a;
        v.rx() *= sx;
        direction = v / std::max(.0001, std::hypot(v.x(), v.y()));
        normal = {-direction.y(), direction.x()};
    }
    P at(double x, double y) const {
        auto d = direction * x + normal * y;
        return origin + P(d.x() / sx, d.y());
    }
    double across(P p) const {
        return P::dotProduct(P((p.x() - origin.x()) * sx, p.y() - origin.y()), normal);
    }
};
Line survey(const World &world, const Project &p) {
    // Dynamic programming over terrain transects. A heading-change penalty
    // keeps the resulting alignment smooth without sacrificing its endpoints.
    P a = p.line.first(), b = p.line.last();
    double metres = geo::distance(a, b);
    auto side = Basis(a, b).normal;
    int samples = clamp(int(std::ceil(metres / 500)), 18, 96);
    double step = std::min(5000., metres / samples * .55);
    constexpr int n = 19, mid = n / 2;
    struct Cell {
        P at;
        Land l;
        double cost = 1e24;
        int prev = -1;
    };
    vector<std::array<Cell, n>> map(samples + 1);
    for (int i = 0; i <= samples; ++i) {
        double t = double(i) / samples;
        P at = a + (b - a) * t;
        double scale = geo::scaleX(at);
        for (int j = 0; j < n; ++j) {
            if ((i == 0 || i == samples) && j != mid)
                continue;
            auto &cell = map[i][j];
            auto d = side * ((j - mid) * step);
            cell.at = at + P(d.x() / scale, d.y());
            cell.l = world.map.land(cell.at);
            if (!geo::within(cell.at))
                continue;
            if (!i) {
                cell.cost = 0;
                continue;
            }
            for (int k = std::max(0, j - 2); k < std::min(n, j + 3); k++) {
                auto &prev = map[i - 1][k];
                if (prev.cost >= 1e23)
                    continue;
                double length = geo::distance(prev.at, cell.at);
                if (length < .1)
                    continue;
                double slope = std::abs(prev.l.z - cell.l.z) / length;
                double bend = prev.prev < 0 ? 0 : std::abs(j - 2 * k + prev.prev);
                double penalty = std::min(12., slope * slope * (p.kind == Rail ? 3600. : 420.));
                double cost = prev.cost +
                              length * (1. + penalty + .24 * cell.l.tree + .65 * cell.l.built +
                                        (p.style == 0 ? 18. : .45) * cell.l.water) +
                              .19 * step * bend * bend;
                if (cost < cell.cost) {
                    cell.cost = cost;
                    cell.prev = k;
                }
            }
        }
    }
    Line out;
    int last = mid;
    for (int i = samples; i >= 0; i--) {
        if (last < 0)
            return {};
        auto &step = map[i][last];
        out.prepend(step.at);
        last = step.prev;
    }
    out.first() = a;
    out.last() = b;
    return out;
}
} // namespace
Plan layout(const World &w, const Project &base, int shape, double spacing) {
    const auto &input = base.line;
    auto fail = [](QString text) { return Plan{{}, text}; };
    if (input.size() < 2 || input.size() > 512 || base.kind == Ship || !route(base.kind) ||
        !std::isfinite(spacing) || spacing < 10 || spacing > 500)
        return fail("Invalid alignment");
    double total = geo::length(input);
    if (total < 12 || total > 24000000)
        return fail("Choose a different route length");
    if (shape == Survey) {
        if (input.size() != 2)
            return fail("Pick two survey endpoints");
        auto path = survey(w, base);
        return path.size() < 2 ? fail("No alignment found") : Plan{{path}, {}};
    }
    if (shape == Grid) {
        if (input.size() != 3 || base.kind != Road || base.scale == 3)
            return fail("Pick a street baseline and depth");
        P a = input[0], b = input[1];
        Basis axes(a, b);
        double height = axes.across(input[2]), width = geo::distance(a, b);
        if (width < 32 || std::abs(height) < 32)
            return fail("Blocks must be at least 32 m wide");
        if (width > 4000 || std::abs(height) > 4000)
            return fail("Limit the grid to 4 km per side");
        int cols = clamp(qRound(width / spacing), 1, 16),
            rows = clamp(qRound(std::abs(height) / spacing), 1, 16);
        Plan plan;
        auto at = [&](int i, int j) {
            return a + (b - a) * (double(i) / cols) + axes.at(0, height * j / rows) - a;
        };
        for (int i = 0; i <= cols; i++) {
            Line street;
            for (int j = 0; j <= rows; ++j)
                street << at(i, j);
            plan.lines.push_back(street);
        }
        for (int j = 0; j <= rows; j++) {
            Line street;
            for (int i = 0; i <= cols; ++i)
                street << at(i, j);
            plan.lines.push_back(street);
        }
        return plan;
    }
    if (shape == Parallel) {
        if (input.size() > 120 || total > 2e6)
            return fail("Split this parallel alignment into shorter sections");
        Line offset;
        for (int i = 0; i < input.size(); i++) {
            auto a = input[std::max(0, i - 1)], b = input[std::min(int(input.size()) - 1, i + 1)];
            if (dist(a, b) < .01)
                return fail("Remove the overlapping point");
            Basis axes(a, b);
            offset << input[i] + axes.at(0, spacing) - a;
        }
        return {{input, offset}, {}};
    }
    return fail("Unknown layout");
}
QString construct(World &w, const Project &p, int shape, double spacing, int owner) {
    auto proposal = layout(w, p, shape, spacing);
    if (!proposal.error.isEmpty())
        return proposal.error;
    if (w.shared && w.projects.size() + proposal.lines.size() > 2400)
        return "Room project limit reached";
    if (w.shared) {
        int count = 0;
        for (auto &part : w.projects)
            if (!part.original)
                count += part.line.size();
        for (auto &line : proposal.lines)
            count += line.size();
        if (count > 36000)
            return "Room geometry limit reached";
    }
    // A group commits together. Routes never create new towns or change topology
    // until rebuild, so failed placement can roll back all financial changes.
    size_t before = w.projects.size();
    double stock = w.materials;
    std::map<int, Budget> previous;
    auto rollback = [&](QString text) {
        for (auto &[id, b] : previous)
            w.budgets[id] = b;
        w.projects.resize(before);
        w.materials = stock;
        return text;
    };
    for (auto &path : proposal.lines) {
        Project part = p;
        part.line = path;
        auto payer = w.payerFor(part);
        if (owner >= 0 && (payer != owner || p.kind != Road || p.scale == 3))
            return rollback("Keep the full layout in your municipality");
        if (w.shared && w.budgets[payer].tier == Local && payer != w.towns[w.home].gov[Local] && owner < 0)
            return rollback("Another player manages this municipality");
        if (owner >= 0) {
            auto code = w.budgets[owner].code;
            for (int i = 1; i < path.size(); i++) {
                auto a = path[i - 1], b = path[i];
                int n = std::max(1, int(std::ceil(geo::distance(a, b) / 80)));
                if (n > 2000)
                    return rollback("Local layout too large");
                for (int j = 0; j <= n; ++j)
                    if (w.municipalCode(a + (b - a) * j / n) != code)
                        return rollback("A segment crosses the city boundary");
            }
        }
        previous.try_emplace(payer, w.budgets[payer]);
        auto issue = w.build(part, true);
        if (!issue.isEmpty())
            return rollback(issue);
    }
    w.rebuild();
    return {};
}
Profile profile(const Terrain &map, const Line &line) {
    Profile result;
    if (line.isEmpty())
        return result;
    result.high = result.low = map.land(line.first()).z;
    int previous = result.high;
    result.samples.push_back({0., double(previous)});
    double span = std::max(32., geo::length(line) / 230.);
    for (int i = 1; i < line.size(); ++i) {
        auto a = line[i - 1], b = line[i];
        double d = geo::distance(a, b);
        if (d < .1)
            continue;
        int n = std::max(1, int(std::ceil(d / span)));
        for (int j = 1; j <= n; j++) {
            auto land = map.land(a + (b - a) * j / n);
            double piece = d / n;
            result.metres += piece;
            result.water += piece * land.water;
            result.ascent += std::max(0, land.z - previous);
            result.steepest = std::max(result.steepest, std::abs(land.z - previous) / piece);
            result.low = std::min(result.low, land.z);
            result.high = std::max(result.high, land.z);
            previous = land.z;
            result.samples.push_back({result.metres, double(land.z)});
        }
    }
    return result;
}
} // namespace engineering
