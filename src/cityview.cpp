#include "flyover/flyover.hpp"
#include "game.hpp"

void Game::showCity3D() {
    // Freeze the geometry at entry. The network simulation can keep advancing
    // without invalidating the observer's mesh or the camera's local origin.
    const auto origin = mpp < 12     ? centre
                        : customSite ? custom
                        : site >= 0  ? w.atlas->places[site].pos
                                     : w.towns[selected].pos;
    const double scale = geo::scaleX(origin);
    const double radius = low ? 675. : 1250.;
    const P extent(radius / scale, radius);
    const R area(origin - extent, origin + extent);
    auto toLocal = [=](P p) { return P((p.x() - origin.x()) * scale, p.y() - origin.y()); };
    auto line = [&](const Line &l) {
        Line out;
        out.reserve(l.size());
        for (auto a : l)
            out << toLocal(a);
        return out;
    };
    flyover::Scene scene;
    scene.name = site >= 0 ? w.atlas->places[site].name : w.towns[selected].name;
    scene.radius = radius;
    scene.sample = [this, origin, scale](P p) {
        auto a = terrain.land(origin + P(p.x() / scale, p.y()));
        return flyover::Ground{double(a.z), a.type};
    };
    lots.clear();
    auto [roads, blocks] = loadGeometry(area, 1.);
    for (const auto &block : blocks) {
        flyover::Building b{line(block->foot), {}, block->levels(), block->style()};
        for (auto &hole : block->holes)
            b.holes.push_back(line(hole));
        scene.buildings.push_back(std::move(b));
    }
    for (const auto &r : roads)
        scene.roads.push_back(
            {line(r->foot), clamp(r->width > 1 ? r->width : 6., 1.5, 26.), r->osm == "railway"});
    for (auto &item : w.projects) {
        if (route(item.kind)) {
            if (item.kind == Ship || item.style == 2 ||
                !item.line.boundingRect().adjusted(-10, -10, 10, 10).intersects(area))
                continue;
            for (int i = 1; i < item.line.size(); i++) {
                P a = item.line[i - 1], b = item.line[i];
                if (!R(a, b).normalized().adjusted(-10, -10, 10, 10).intersects(area))
                    continue;
                double start = 0;
                auto add = [&](double first, double last) {
                    if (last - first > .00001)
                        scene.roads.push_back({{toLocal(a + (b - a) * first), toLocal(a + (b - a) * last)},
                                               item.kind == Rail ? 4. * item.scale : 7. * item.scale,
                                               item.kind == Rail});
                };
                for (const auto &e : structures[item.ref]) {
                    if (e.kind != 2 || e.end <= i - 1 || e.begin >= i)
                        continue;
                    add(start, std::max(start, e.begin - i + 1));
                    start = std::max(start, std::min(1., e.end - i + 1));
                }
                add(start, 1.);
            }
        } else if (item.kind != Park && item.kind != Farm && area.contains(item.line.first())) {
            auto a = toLocal(item.line.first());
            Line base{a + P(-10, -7.8), a + P(10, -7.8), a + P(10, 7.8), a + P(-10, 7.8), a + P(-10, -7.8)};
            scene.buildings.push_back(
                {base, {}, item.kind == Office || item.kind == Housing ? item.storeys() : 2, item.style});
        }
    }
    if (local && agents)
        for (auto &a : travellers) {
            if (a.path < 0 || a.path >= int(paths.size()))
                continue;
            auto &path = paths[a.path];
            if (path.kind == Ship)
                continue;
            double d = a.reverse ? path.length - a.travelled : a.travelled;
            for (int i = 1; i < path.line.size(); ++i) {
                auto u = toLocal(world(path.line[i - 1])), v = toLocal(world(path.line[i]));
                double span = dist(u, v);
                if (span < .001)
                    continue;
                if (d > span) {
                    d -= span;
                    continue;
                }
                P heading = (v - u) / span * (a.reverse ? -1 : 1);
                P position = u + (v - u) * clamp(d / span, 0., 1.);
                if (path.kind == Road)
                    position += P(heading.y(), -heading.x()) * (a.foot ? 4.5 : 1.55);
                if (std::hypot(position.x(), position.y()) < radius)
                    scene.vehicles.push_back({position, heading,
                                              a.foot              ? 3
                                              : path.kind == Rail ? 2
                                              : a.truck           ? 1
                                                                  : 0});
                break;
            }
        }
    dirty = true;
    flyover::Flyover viewer(std::move(scene), this);
    viewer.exec();
    invalidate();
}
