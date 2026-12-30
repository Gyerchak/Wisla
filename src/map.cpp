#include "architecture/buildings.hpp"
#include "engineering.hpp"
#include "game.hpp"
#include "streets/streets.hpp"
#include <random>
using namespace paint;
CellStore::CellStore(QString path) {
    if (!path.contains('/'))
        path = "settlements/" + path;
    source.setFileName(path + ".ndjson");
    QFile f(path + ".tsv");
    if (!f.open(QIODevice::ReadOnly) || !source.open(QIODevice::ReadOnly))
        throw std::runtime_error(("Missing indexed layer " + path).toStdString());
    while (!f.atEnd()) {
        auto a = f.readLine().trimmed().split('\t');
        if (a.size() != 4)
            throw std::runtime_error("Invalid cell index");
        index[{a[0].toInt(), a[1].toInt()}] = {a[2].toLongLong(), a[3].toLongLong()};
    }
}
vector<const Feature *> CellStore::nearby(R box) {
    vector<const Feature *> result;
    if (cache.size() > 180)
        cache.clear();
    double pad = source.fileName().contains("street") ? 2400 : 900;
    auto range = box.adjusted(-pad, -pad, pad, pad);
    for (int x = int(range.left() / 1000); x <= int(range.right() / 1000); x++)
        for (int y = int(range.top() / 1000); y <= int(range.bottom() / 1000); y++) {
            Key k{x, y};
            if (!index.contains(k))
                continue;
            if (!cache.contains(k)) {
                auto [offset, n] = index.at(k);
                if (!source.seek(offset))
                    continue;
                auto &cell = cache[k];
                for (auto &row : source.read(n).split('\n')) {
                    if (row.isEmpty())
                        continue;
                    auto o = QJsonDocument::fromJson(row).object();
                    Feature f;
                    f.foot = geometry(o["points"].toArray());
                    if (f.foot.size() < 2)
                        continue;
                    for (auto ring : o["holes"].toArray())
                        f.holes.push_back(geometry(ring.toArray()));
                    f.bounds = f.foot.boundingRect().adjusted(-.1, -.1, .1, .1);
                    f.floors = o["levels"].toInt();
                    f.use = o["use"].toString().toInt();
                    f.width = o["width"].toDouble();
                    f.name = o["ref"].toString();
                    cell.push_back(std::move(f));
                }
            }
            for (auto &f : cache.at(k))
                if (f.bounds.intersects(box))
                    result.push_back(&f);
        }
    return result;
}
namespace {
void stroke(QPainter &p, const Line &line, Color c, double width, Qt::PenStyle style = Qt::SolidLine) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(c, width, style, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(line);
}
void disc(QPainter &p, P at, double radius, Color fill, Color edge = Qt::transparent, double width = 1) {
    p.setPen(QPen(edge, width));
    p.setBrush(fill);
    p.drawEllipse(at, radius, radius);
}
quint32 stableSeed(P point) {
    return quint32(qRound(point.x())) * 2654435761u ^ quint32(qRound(point.y())) * 2246822519u;
}
} // namespace
void Game::drawMap(QPainter &p) {
    const R area(0, 0, W, H);
    paths.clear();
    travellers.clear();
    junctions.clear();
    lots.clear();
    visibleCount = 0;
    double density = low ? .63 : 1.;
    auto terrainImage = terrain.render(QSize(std::ceil(W * density), std::ceil(H * density)), world({0, 0}),
                                       mpp / density, tilt(), layer, w.settled, w.continental, eastScale());
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(R(0, 0, terrainImage.width() / density, terrainImage.height() / density), terrainImage);
    P off = screen({0, 0});
    QTransform trans(eastScale() / mpp, 0, 0, -tilt() / mpp, off.x(), off.y());
    if (liveCity.enabled()) {
        auto view = bounds();
        bool needed = false;
        if (w.continental && w.settled && mpp < 4) {
            for (auto at : {centre, view.topLeft(), view.topRight(), view.bottomLeft(), view.bottomRight()}) {
                auto code = w.countryCode(at);
                if (!code.isEmpty() && code != "PL" && !offline.available(code, geo::degrees(at))) {
                    needed = true;
                    break;
                }
            }
        }
        if (needed)
            liveCity.view(R(geo::degrees(view.topLeft()), geo::degrees(view.bottomRight())).normalized(),
                          mpp);
        else
            liveCity.view({}, 0);
    }
    if (showWater && mpp >= 95)
        drawWater(p, trans);
    if (w.continental)
        drawBorders(p, trans);
    else if (mpp > 6) {
        auto border = trans.map(mpp > 185 ? terrain.outline : terrain.border);
        QPainterPath mask;
        mask.addRect(area);
        mask.addPath(border);
        p.fillPath(mask, Color(10, 32, 46, 161));
        p.setBrush(Qt::NoBrush);
        if (showRegions) {
            p.setPen(QPen(Color(255, 255, 255, 133), 1, Qt::DashLine));
            p.drawPath(trans.map(terrain.regions));
        }
        p.setPen(QPen(Color(9, 43, 47, 150), 3));
        p.drawPath(border);
        p.setPen(QPen(Color(236, 243, 210, 220), 1.25));
        p.drawPath(border);
    }
    if (room.active()) {
        p.setPen(QPen(Color(160, 230, 218, 210), 1.5));
        p.setBrush(Color(84, 190, 154, 57));
        for (auto it = w.foreign.cbegin(); it != w.foreign.cend(); ++it)
            if (it->bounds.intersects(bounds()))
                p.drawPath(trans.map(it->boundary));
        for (auto &player : room.players) {
            auto &shapes = w.foreign.contains(player.code) ? w.foreign : w.districts.areas;
            auto area = shapes.constFind(player.code);
            if (area == shapes.cend() || !area->bounds.intersects(bounds()))
                continue;
            Color tint = player.code == room.me.code ? mint : gold;
            p.setPen(QPen(tint, 2.4));
            tint.setAlpha(54);
            p.setBrush(tint);
            if (mpp > 4)
                p.drawPath(trans.map(area->boundary));
        }
    }
    if (!setup && tab == 2 && !compact && fiscalTier != State && selectedProject < 0 && mpp >= 6) {
        const auto &code = w.budgets[accountId()].code;
        p.setPen(QPen(Color(250, 238, 172, 212), fiscalTier == Local ? 2. : 1.));
        p.setBrush(Color(253, 222, 127, 70));
        for (auto it = w.districts.areas.cbegin(); it != w.districts.areas.cend(); ++it)
            if (it.key().startsWith(code) && it->bounds.intersects(bounds()))
                p.drawPath(trans.map(it->boundary));
    }
    if (mpp < 12)
        drawStructures(p);
    for (int j = 0; j < int(w.projects.size()); j++) {
        auto &r = w.projects[j];
        if (!route(r.kind) || (!showRoutes && r.original))
            continue;
        Line l = trans.map(r.line);
        if (!area.intersects(l.boundingRect().adjusted(-20, -20, 20, 20)))
            continue;
        Color hue = r.kind == Road ? road : r.kind == Rail ? rail : Color("#e9e9ff");
        double width = clamp((r.kind == Road ? 7. : 5.) * r.scale / mpp, 2.7, 210.);
        if (layer == 3)
            hue = Color::fromHsv(int(145 * clamp(1 - r.peak, 0., 1.)), 170, 248);
        if (mpp < 4) {
            localRoute(p, r, l, width, j == selectedProject);
            continue;
        }
        if (j == selectedProject)
            stroke(p, l, white, width + 6);
        {
            stroke(p, l, Color(13, 40, 47, 200), width + 2.7);
            stroke(p, l, hue, width, r.kind == Ship || r.style == 2 ? Qt::DashLine : Qt::SolidLine);
            if (r.kind == Rail && mpp > 4)
                stroke(p, l, ink, 1.3, Qt::DashLine);
        }
        if (mpp < 20) {
            for (int i = 1; i < l.size(); i++) {
                QLineF seg(l[i - 1], l[i]);
                if (!area.intersects(R(seg.p1(), seg.p2()).normalized().adjusted(-20, -20, 20, 20)))
                    continue;
                paths.push_back({{seg.p1(), seg.p2()},
                                 seg.length(),
                                 r.kind,
                                 clamp((r.people + r.freight) / r.capacity, .08, 1.)});
            }
        }
    }
    for (int i = 0; i < int(w.projects.size()); i++) {
        auto &r = w.projects[i];
        if (route(r.kind))
            continue;
        auto at = screen(r.line.first());
        if (!area.adjusted(-110, -110, 110, 110).contains(at))
            continue;
        Color color = r.kind == Housing ? mint : r.kind == Mill || r.kind == Farm ? gold : Color("#9ad5ec");
        if (mpp < 3) {
            double x = (r.kind == Farm ? 42. : 10.) / mpp;
            double y = x * tilt() * .78;
            Line base{at + P(-x, -y), at + P(x, -y), at + P(x, y), at + P(-x, y), at + P(-x, -y)};
            int levels = r.kind == Housing || r.kind == Office ? r.storeys() : 2;
            if (r.kind == Park || r.kind == Farm) {
                p.setPen(QPen(ink, 1));
                p.setBrush(r.kind == Park ? Color("#509c62") : Color("#dcbd68"));
                p.drawPolygon(base);
                for (int k = -3; k <= 3; k++) {
                    p.setPen(QPen(Color(57, 92, 42, 110), 1 / mpp));
                    p.drawLine(at + P(-x, k * y / 4), at + P(x, k * y / 4));
                }
            } else {
                const double lift = levels * 3.2 * (1 - tilt()) * 1.6 / mpp;
                if (!low) {
                    // Paving, an entrance walk and a small planting strip at every new lot.
                    box(p, {at.x() - x * 1.25, at.y() - y * 1.35, x * 2.5, y * 2.7},
                        Color(211, 204, 182, 193), 1);
                    box(p, {at.x() - 1.1 / mpp, at.y() + y, 2.2 / mpp, y * .65}, Color("#d5c9b0"), 0);
                    p.setPen(Qt::NoPen);
                    p.setBrush(Color(12, 33, 38, 78));
                    architecture::shadow(p, base, {}, lift, low);
                    if (r.kind == Housing) {
                        P tree = at + P(-x * 1.21, y * 1.09);
                        disc(p, tree + P(1.7, 1.3) / mpp, 2.6 / mpp, Color(17, 54, 31, 104));
                        disc(p, tree, 2.35 / mpp, Color("#43734a"));
                        disc(p, tree - P(.55, .53) / mpp, 1.7 / mpp, Color("#66965c"));
                    }
                }
                architecture::structure(p, base, {}, levels, r.style, lift, mpp, low,
                                        stableSeed(r.line.first()));
                if (r.kind >= Power && r.kind <= Station) {
                    auto badge = at - P(0, lift);
                    disc(p, badge, 10, ink, mint);
                    icon(p, r.kind, badge, 13, mint);
                }
            }
        }
        if (mpp >= 2 || i == selectedProject || tool == Move || tool == Erase) {
            disc(p, at, 11, ink, color, 2);
            icon(p, r.kind, at, 13, color);
        }
    }
    drawLabels(p);
    if (room.active() && mpp <= 4) {
        const auto &shapes = w.foreign.contains(room.me.code) ? w.foreign : w.districts.areas;
        auto area = shapes.constFind(room.me.code);
        if (area != shapes.cend() && area->bounds.intersects(bounds())) {
            p.setPen(QPen(mint, 3, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawPath(trans.map(area->boundary));
        }
    }
}
std::pair<vector<const Feature *>, vector<const Feature *>> Game::loadGeometry(R boxWorld,
                                                                               double resolution) {
    const bool showCity = w.settled;
    if (showCity && resolution < 7)
        loadVisible(boxWorld);
    auto roads = showCity && resolution < 7 ? streets.nearby(boxWorld) : vector<const Feature *>{};
    auto blocks =
        showCity && resolution < (low ? 2.3 : 4.7) ? buildings.nearby(boxWorld) : vector<const Feature *>{};
    auto append = [&](auto &list, auto &stores) {
        for (auto &[key, store] : stores) {
            auto features = store->nearby(boxWorld);
            list.insert(list.end(), features.begin(), features.end());
        }
    };
    if (showCity && resolution < 7)
        append(roads, extraStreets);
    if (showCity && resolution < (low ? 2.3 : 4.7))
        append(blocks, extraBuildings);
    if (showCity && resolution < 7 &&
        (w.continental || w.shared ||
         (!terrain.inside(boxWorld.center()) || (blocks.empty() && roads.empty())))) {
        // The inverse of the transition projection is curved. Include all
        // four corners and the sides to preserve features near the edge.
        R window;
        for (auto point :
             {boxWorld.topLeft(), boxWorld.topRight(), boxWorld.bottomLeft(), boxWorld.bottomRight(),
              P(boxWorld.center().x(), boxWorld.top()), P(boxWorld.center().x(), boxWorld.bottom()),
              P(boxWorld.left(), boxWorld.center().y()), P(boxWorld.right(), boxWorld.center().y())})
            window = window.united(R(geo::degrees(point), QSizeF(1e-8, 1e-8)));
        const bool polishDetail = !blocks.empty() || !roads.empty();
        auto import = [&](bool buildings, auto &destination, auto &storage) {
            auto raw = (w.continental || w.shared) ? offline.query(window, buildings) : vector<GeoFeature>{};
            const auto mapped = raw.size();
            // The camera can straddle two different extracts. Fill only missing
            // jurisdictions from saved cells and the optional visible tile layer.
            auto fallback = liveCity.query(window, buildings, neighbourhood);
            for (auto &feature : fallback) {
                const auto at = feature.points.boundingRect().center();
                const auto here = geo::project(at);
                if (terrain.inside(here)) {
                    if (polishDetail)
                        continue;
                } else if (mapped && offline.available(w.countryCode(here), at))
                    continue;
                raw.push_back(std::move(feature));
            }
            storage.clear();
            storage.reserve(raw.size());
            for (size_t idx = 0; idx < raw.size(); ++idx) {
                auto &f = raw[idx];
                Feature feature;
                feature.osm = f.use;
                feature.name = f.name;
                feature.floors = f.floors;
                feature.width = f.width;
                if (f.use == "office" || f.use == "commercial")
                    feature.use = 105;
                else if (f.use == "industrial" || f.use == "warehouse")
                    feature.use = 101;
                else if (f.use == "retail")
                    feature.use = 103;
                else if (f.use == "residential" || f.use == "apartments" || f.use == "house" ||
                         f.use == "detached")
                    feature.use = 110;
                if (!buildings && feature.width == 0 &&
                    (f.use == "footway" || f.use == "path" || f.use == "pedestrian" || f.use == "cycleway"))
                    feature.width = 2;
                for (auto ll : f.points) {
                    if (ll.x() < -33)
                        ll.rx() += 360;
                    feature.foot << geo::project(ll);
                }
                for (auto &hole : f.holes) {
                    Line ring;
                    for (auto ll : hole) {
                        if (ll.x() < -33)
                            ll.rx() += 360;
                        ring << geo::project(ll);
                    }
                    feature.holes.push_back(std::move(ring));
                }
                feature.bounds = feature.foot.boundingRect().adjusted(-.1, -.1, .1, .1);
                // Keep BDOT10k authoritative on the Polish side of a border.
                if (!feature.bounds.intersects(boxWorld))
                    continue;
                if (idx < mapped && terrain.inside(feature.bounds.center()))
                    continue;
                storage.push_back(std::move(feature));
            }
            for (auto &f : storage)
                destination.push_back(&f);
        };
        import(false, roads, streetCells);
        if (resolution < (low ? 2.3 : 4.7))
            import(true, blocks, buildingCells);
    }
    return {std::move(roads), std::move(blocks)};
}
void Game::drawStructures(QPainter &p) {
    auto boxWorld = bounds().adjusted(-150, -250, 150, 150);
    auto [roads, blocks] = loadGeometry(boxWorld, setup && !w.continental ? 100. : mpp);
    visibleCount = int(blocks.size());
    auto line = [&](const Line &l) {
        Line r;
        r.reserve(l.size());
        for (auto a : l)
            r << screen(a);
        return r;
    };
    if (mpp < 3.7 && !low) {
        int step = mpp > 1.3 ? 24 : 11;
        for (int i = int(boxWorld.left() / step); i * step < boxWorld.right(); i++)
            for (int j = int(boxWorld.top() / step); j * step < boxWorld.bottom(); j++) {
                auto hash = unsigned(i) * 31337u ^ unsigned(j) * 151763u;
                hash *= 1664525u;
                P pt(i * step + int(hash % step), j * step + int((hash >> 8) % step));
                if (terrain.land(pt).tree < .5)
                    continue;
                auto at = screen(pt);
                double s = (3 + (hash % 31) / 12.) / mpp;
                disc(p, at + P(s * .53, s * .45), s, Color(20, 50, 37, 96));
                disc(p, at, s, Color(42 + hash % 23, 87 + hash % 30, 61 + hash % 22));
                disc(p, at - P(s * .26, s * .24), s * .65, Color(156, 184, 99, 68));
            }
    }
    std::vector<streets::Segment> streetSurfaces;
    for (int pass = 0; pass < 2; pass++)
        for (auto r : roads) {
            double width = clamp(r->width > 1 ? r->width : 6., 1.5, 25.) / mpp;
            auto l = line(r->foot);
            if (r->osm == "railway") {
                if (!pass)
                    stroke(p, l, Color("#4a4b49"), std::max(1.3, width));
                else {
                    stroke(p, l, Color("#d6cfbf"), std::max(.65, width * .56), Qt::DashLine);
                    const double len = length(l);
                    if (len > 5)
                        paths.push_back({l, len, Rail, .10});
                }
                continue;
            }
            if (!pass) {
                stroke(p, l, Color("#c9c7b5"), width + std::max(.75, 2 / mpp));
                continue;
            }
            stroke(p, l, Color("#747b78"), std::max(1., width));
            if (width >= 6)
                stroke(p, l, Color(235, 232, 205, 158), .65, Qt::DashLine);
            if (mpp < 1.7 && !low) {
                auto kind = r->osm == "motorway" ? 2 : width * mpp < 3 ? 3 : width * mpp >= 11 ? 1 : 0;
                streetSurfaces.push_back({l, width * mpp, showNames ? r->name : QString(), kind});
            }
            double len = length(l);
            if (len > 5 && r->width != 2)
                paths.push_back({l, len, Road, .28});
        }
    if (!streetSurfaces.empty())
        streets::detail(p, streetSurfaces, mpp, low, w.towns[selected].nation);
    std::sort(blocks.begin(), blocks.end(),
              [](auto a, auto b) { return a->bounds.center().y() > b->bounds.center().y(); });
    for (int pass = 0; pass < 2; pass++)
        for (auto b : blocks) {
            auto l = line(b->foot);
            int levels = b->levels();
            double lift = levels * 3.15 * (1 - tilt()) * 1.6 / mpp;
            vector<Line> holes;
            for (auto &hole : b->holes)
                holes.push_back(line(hole));
            if (!pass) {
                architecture::shadow(p, l, holes, lift, low || mpp > 1.6);
                continue;
            }
            architecture::structure(p, l, holes, levels, b->style(), lift, mpp, low || mpp > 1.6,
                                    stableSeed(b->bounds.center()));
            lots.emplace_back(l.translated(0, -lift), b);
        }
    if (mpp < 1.6 && showNames) {
        vector<R> used;
        for (auto r : roads) {
            if (r->name.isEmpty() || r->bounds.width() < 120 * mpp || r->bounds.width() < r->bounds.height())
                continue;
            P centre = screen(r->foot[r->foot.size() / 2]);
            R rect(centre.x() - 57, centre.y() - 8, 114, 16);
            if (std::any_of(used.begin(), used.end(), [&](R a) { return a.intersects(rect); }))
                continue;
            used.push_back(rect.adjusted(-10, -50, 10, 50));
            text(p, rect.translated(0, 1), r->name, 10, ink, 600, Qt::AlignCenter);
            text(p, rect, r->name, 10, white, 600, Qt::AlignCenter);
        }
    }
}
Game::Junction Game::junction(P at, int mode) const {
    auto pt = world(at);
    return {qRound(pt.x()), qRound(pt.y()), mode};
}
void Game::createTraffic() {
    const auto &t = w.towns[w.home];
    const int limit = low ? 140 : 550;
    double density = clamp(std::sqrt(t.pop / 100000.) * .33 + t.access * .35, 0., 1.);
    trafficClock = simTime;
    junctions.clear();
    travellers.clear();
    if (t.pop < 1)
        return;
    for (int id = 0; id < int(paths.size()); ++id) {
        auto &path = paths[id];
        if (path.length < .05)
            continue;
        junctions[junction(path.line.first(), path.kind)].emplace_back(id, false);
        junctions[junction(path.line.last(), path.kind)].emplace_back(id, true);
        // Keep local time in metres, independent of the camera's oblique projection.
        path.length = 0;
        for (int i = 1; i < path.line.size(); i++)
            path.length += geo::distance(world(path.line[i]), world(path.line[i - 1]));
        unsigned seed = (id + 1) * 2654435761u;
        int count = std::min(24, int(path.length / 73 * path.factor * density + double(seed % 100) / 100));
        if (path.kind == Rail || path.kind == Ship)
            count = std::min(count, 1);
        for (int k = 0; k < count; k++) {
            seed = seed * 1664525u + 1013904223u;
            bool foot = path.kind == Road && seed % 5 == 1,
                 truck = path.kind == Road && !foot && seed % 6 == 2;
            double cruise = foot                ? 1.35
                            : path.kind == Rail ? 35.
                            : path.kind == Ship ? 8.
                            : truck             ? 9.
                                                : 8. + seed % 9;
            double offset = path.length * (k + .12 + .76 * (seed % 431) / 431.) / count;
            travellers.push_back({id, offset, cruise, bool(seed % 2), foot, truck, seed});
        }
    }
    if (int(travellers.size()) > limit) {
        std::shuffle(travellers.begin(), travellers.end(), std::mt19937(2180));
        travellers.resize(limit);
    }
}
void Game::drawTraffic(QPainter &p) {
    vehicleCount = 0;
    if (!agents || !local || setup || mpp > 20) {
        travellers.clear();
        junctions.clear();
        return;
    }
    if (travellers.empty())
        createTraffic();
    // When a player chooses a village, the traffic sample belongs at the
    // selected locality even if the nearest district centre is many km away.
    const P hub = w.continental && site >= 0 && selected == w.home && !room.active()
                      ? w.atlas->places[site].pos
                      : w.towns[w.home].pos;
    double dt = std::min(.4, simTime - trafficClock);
    trafficClock = simTime;
    for (auto &agent : travellers) {
        double increment = dt * agent.speed;
        for (int hop = 0; hop < 5; hop++) {
            auto &current = paths[agent.path];
            double remaining = current.length - agent.travelled;
            const auto key =
                junction(agent.reverse ? current.line.first() : current.line.last(), current.kind);
            const auto &exits = junctions.at(key);
            // Alternating approaches receive a short green phase at busy road junctions.
            if (current.kind == Road && !agent.foot && exits.size() >= 3 && remaining < 15) {
                auto approach = current.line.first() - current.line.last();
                bool red = (int(simTime / 12.) + std::get<0>(key) +
                            int(std::abs(approach.x()) > std::abs(approach.y()))) &
                           1;
                if (red)
                    increment = std::min(increment, std::max(0., remaining - 3.));
            }
            if (increment < remaining) {
                agent.travelled += increment;
                break;
            }
            increment -= remaining;
            agent.travelled = 0;
            agent.seed = agent.seed * 1664525u + 1013904223u;
            int choice = int(agent.seed % exits.size());
            if (exits.size() > 1 && exits[choice].first == agent.path)
                choice = (choice + 1) % exits.size();
            std::tie(agent.path, agent.reverse) = exits[choice];
        }
        auto &path = paths[agent.path];
        double d = agent.reverse ? path.length - agent.travelled : agent.travelled;
        for (int i = 1; i < path.line.size(); i++) {
            QLineF seg(path.line[i - 1], path.line[i]);
            double len = geo::distance(world(seg.p1()), world(seg.p2()));
            if (len < .01)
                continue;
            if (d > len) {
                d -= len;
                continue;
            }
            auto pos = seg.pointAt(d / len);
            if (geo::distance(world(pos), hub) > 6000 || !R(0, 0, W, H).contains(pos))
                break;
            vehicleCount++;
            p.save();
            p.translate(pos);
            p.rotate(-seg.angle() + (agent.reverse ? 180 : 0));
            if (path.kind == Road)
                p.translate(0, (agent.foot ? 4.5 : 1.55) / mpp);
            if (agent.foot)
                disc(p, P(), std::max(1., .51 / mpp), gold, ink, .5);
            else {
                double l = std::max(3., (agent.truck         ? 10.
                                         : path.kind == Road ? 4.6
                                         : path.kind == Rail ? 36.
                                                             : 20.) /
                                            mpp);
                double width = std::max(1.7, (path.kind == Road ? 1.9 : 3.3) / mpp);
                Color hue = path.kind == Rail ? rail
                            : agent.truck     ? white
                                              : std::array{gold, white, Color("#cc533c"), ink,
                                                           Color("#99b9c9")}[agent.seed % 5];
                box(p, {-l / 2, -width / 2, l, width}, hue, width * .25, Color(20, 32, 41, 160));
                if (l > 6)
                    box(p, {l * .1, -width * .38, l * .18, width * .76}, ink, 0);
            }
            p.restore();
            break;
        }
    }
}
void Game::drawLabels(QPainter &p) {
    siteLabels.clear();
    labels.clear();
    if (!showNames || mpp < 7)
        return;
    const R area(6, 72, W - 12, H - 100);
    vector<R> used;
    if (!compact)
        used.push_back(R(0, 83, 363, setup ? 578 : 500));
    if (room.active()) {
        QSet<int> marked;
        auto playerMarker = [&](int i, QString title, Color color) {
            marked.insert(i);
            P at = screen(w.towns[i].pos);
            if (!area.contains(at))
                return;
            double width = std::min(212., QFontMetricsF(paint::font(12, 700)).horizontalAdvance(title) + 21.);
            R label(at.x() + 10, at.y() - 13, width, 26);
            if (label.right() > W - 65)
                label.moveRight(at.x() - 11);
            for (int k = 0; k < 8 && std::any_of(
                                         used.begin(), used.end(), [&](R b) { return b.intersects(label); });
                 k++)
                label.translate(0, label.top() > H / 2 ? -27 : 27);
            p.setPen(QPen(ink, 1.3));
            p.drawLine(at, label.center());
            box(p, label, ink, 7, color);
            text(p, label.adjusted(6, 0, -6, 0), title, 12, color, 700, Qt::AlignCenter);
            disc(p, at, 6, color, ink, 2);
            labels.emplace_back(label, i);
            labels.emplace_back(R(at.x() - 8, at.y() - 8, 16, 16), i);
            used.push_back(label);
        };
        for (auto &player : room.players)
            playerMarker(player.town, player.name + "  /  " + w.towns[player.town].name,
                         player.code == room.me.code ? mint : gold);
        if (!w.continental)
            for (int i = 3203; i < w.fixedTowns; i++)
                if (!marked.contains(i))
                    playerMarker(i, w.towns[i].name + "  " + w.towns[i].code.left(2), rail);
    }
    if (w.continental) {
        atlasLabels(p, used);
        return;
    }
    double threshold = mpp > 650 ? 115000 : mpp > 380 ? 67000 : mpp > 170 ? 18000 : mpp > 65 ? 4500 : 0;
    for (int k = -1; k < int(w.towns.size()); k++) {
        int i = k < 0 ? selected : k;
        auto &t = w.towns[i];
        if (room.active() &&
            (w.foreign.contains(t.code) || room.players.contains(w.budgets[t.gov[Local]].code)))
            continue;
        bool active = k < 0 && !customSite;
        if (k >= 0 && i == selected && !customSite)
            continue;
        if (!active && ((t.rural && mpp > 33) ||
                        ((w.settled ? t.base : (i < 16 ? 200000 : 10000)) < threshold && t.pop < threshold)))
            continue;
        auto at = screen(t.pos);
        if (!area.contains(at))
            continue;
        if (!active && i >= 1026 && mpp > 80)
            continue;
        int fs = active ? 15 : i < 6 ? 14 : 12;
        auto f = paint::font(fs, active ? 700 : 650);
        double width = QFontMetricsF(f).horizontalAdvance(t.name);
        R rect(at.x() + 7, at.y() - 11, width + 9, 22);
        if (active)
            rect = R(at.x() - width / 2 - 12, at.y() - 43, width + 24, 28);
        R full = rect.united(R(at.x() - 5, at.y() - 5, 10, 10));
        if (!active && std::any_of(used.begin(), used.end(), [&](R b) { return b.intersects(full); }))
            continue;
        used.push_back(full.adjusted(-9, -5, 9, 6));
        labels.emplace_back(full.adjusted(-4, -3, 4, 3), i);
        if (active) {
            disc(p, at, 12, Color(255, 215, 120, 88), gold, 1.4);
            disc(p, at, 6, gold, ink, 2.4);
            box(p, rect, ink, 7);
            text(p, rect, t.name, fs, white, 700, Qt::AlignCenter);
        } else {
            disc(p, at, i < 6 ? 4.8 : 3.3, layer == 3 ? Color::fromHsv(t.access * 125, 155, 250) : white, ink,
                 1.7);
            QPainterPath name;
            name.addText(rect.bottomLeft() + P(3, -6), f, t.name);
            p.setBrush(white);
            p.setPen(QPen(Color(21, 46, 49, 187), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(name);
            p.fillPath(name, white);
        }
    }
}
void Game::overlay(QPainter &p) {
    if (inspected && mpp < 5) {
        Line shape;
        double lift =
            (inspected->floors ? clamp(inspected->floors, 1, 80) : 2) * 3.15 * (1 - tilt()) * 1.6 / mpp;
        for (P pt : inspected->foot)
            shape << screen(pt) - P(0, lift);
        stroke(p, shape, gold, 2.4);
    }
    if (setup && customSite) {
        auto a = screen(custom);
        disc(p, a, 13, ink, gold, 2);
        icon(p, IMarker, a, 18, gold);
    }
    if (tool != Inspect && !setup) {
        auto at = screen(snapped(world(pointer)));
        auto quote = [&](QString label, const Project &project, bool mixed = false) {
            auto &fund = w.budgets[w.payerFor(project)];
            R r(clamp(at.x() + 15, 12., W - 302.), clamp(at.y() - 78, 75., H - (route(tool) ? 390. : 330.)),
                290, 58);
            box(p, r, ink, 8);
            text(p, r.adjusted(8, 4, -8, -30), label, 13, mint, 650, Qt::AlignCenter);
            auto caption = mixed ? QString("Multiple local budgets")
                                 : QString("%1 · %2   /   zł %3 m")
                                       .arg(tierName[fund.tier])
                                       .arg(fund.name)
                                       .arg(fund.cash, 0, 'f', 1);
            bool blocked = room.active() && (mixed || !room.controls(w.payerFor(project)));
            if (blocked)
                caption = fund.tier == Local ? "Outside your municipality" : "Shared route · host only";
            text(p, r.adjusted(9, 28, -9, -5), caption, 12, blocked ? gold : white, 600, Qt::AlignCenter);
        };
        if (rows && !draft.isEmpty()) {
            auto sites = rowSites(world(pointer));
            for (P site : sites)
                disc(p, screen(site), clamp(8. / mpp, 3., 22.), Color(124, 212, 182, 155), teal, 1.3);
            auto ghost = preview(true);
            bool mixed = false;
            const int first = w.payerFor(ghost);
            for (P site : sites)
                if (w.location(site)[Local] != first) {
                    mixed = true;
                    break;
                }
            quote(num(sites.size()) + " lots   /   zł " +
                      QString::number(w.cost(ghost) * sites.size(), 'f', 1) + " m",
                  ghost, mixed);
        } else if (tool >= Housing && tool <= Park) {
            auto lot = preview(true);
            quote(QString(items[tool].name) + "  /  zł " + QString::number(w.cost(lot), 'f', 1) + " m", lot);
        }
        if (route(tool) && !draft.isEmpty()) {
            auto project = preview(true);
            if (pattern && (pattern != engineering::Grid || project.line.size() == 3)) {
                auto proposal = engineering::layout(w, project, pattern, spacing);
                if (proposal.error.isEmpty()) {
                    double cost = 0, metres = 0;
                    for (auto &branch : proposal.lines) {
                        Line shape;
                        for (auto pt : branch)
                            shape << screen(pt);
                        stroke(p, shape, ink, 4);
                        stroke(p, shape, mint, 2, Qt::DashLine);
                        project.line = branch;
                        cost += w.cost(project);
                        metres += geo::length(branch);
                    }
                    quote(km(metres) + "   /   zł " + QString::number(cost, 'f', 1) + " m", project);
                    for (P pt : draft)
                        disc(p, screen(pt), 5, white, ink, 2);
                    return;
                }
            }
            Line line;
            for (P a : project.line)
                line << screen(a);
            stroke(p, line, ink, 5);
            stroke(p, line, mint, 3, Qt::DashLine);
            for (P a : draft)
                disc(p, screen(a), 5, white, ink, 2);
            quote(km(geo::length(project.line)) + "   /   zł " + QString::number(w.cost(project), 'f', 1) +
                      " m",
                  project);
        }
        disc(p, at, 8, Color(9, 39, 41, 108), tool == Erase ? Color("#ff998c") : mint, 2);
    }
}
void Game::localRoute(QPainter &p, const Project &r, const Line &line, double width, bool selectedRoute) {
    R view(-70, -70, W + 140, H + 140);
    const auto &sections = structures[r.ref];
    for (int k = 1; k < line.size(); k++) {
        P a = line[k - 1], b = line[k];
        if (!view.intersects(R(a, b).normalized().adjusted(-10, -10, 10, 10)))
            continue;
        auto draw = [&](double start, double stop, int kind) {
            if (stop - start < 1e-7)
                return;
            P u = a + (b - a) * start, v = a + (b - a) * stop;
            Line seg{u, v};
            double len = dist(u, v);
            if (!view.intersects(R(u, v).normalized().adjusted(-10, -10, 10, 10)) || len < .1)
                return;
            if (kind == 2) {
                if (selectedRoute || layer == 3)
                    stroke(p, seg, rail, 2, Qt::DashLine);
                return;
            }
            if (selectedRoute)
                stroke(p, seg, white, width + 4);
            if (kind == 1)
                stroke(p, seg.translated(3, 5), Color(19, 31, 42, 110), width + 5);
            P side((u.y() - v.y()) / len, (v.x() - u.x()) / len);
            if (r.kind == Road) {
                stroke(p, seg, Color("#c8c8b7"), width + 2);
                stroke(p, seg, Color("#606867"), width);
                stroke(p, seg, Color("#f0e2b1"), std::max(.65, .17 / mpp));
                for (int sign : {-1, 1})
                    for (int lane = 1; lane <= r.scale; lane++) {
                        auto shift = sign * side * ((width / 2 - .65) * lane / r.scale);
                        stroke(p, seg.translated(shift), Color("#e0e1ce"), std::max(.68, .13 / mpp),
                               lane == r.scale ? Qt::SolidLine : Qt::DashLine);
                    }
            } else if (r.kind == Rail) {
                stroke(p, seg, Color("#968e79"), width);
                for (int track = 0; track < r.scale; track++) {
                    auto centre = side * width * ((track + .5) / r.scale - .5);
                    QPen sleepers(Color("#5b5146"), 2.9 / mpp, Qt::CustomDashLine, Qt::FlatCap);
                    sleepers.setDashPattern({.09, .22});
                    p.setPen(sleepers);
                    p.drawPolyline(seg.translated(centre));
                    for (double dx : {-.72, .72}) {
                        auto railLine = seg.translated(centre + side * (dx / mpp));
                        stroke(p, railLine, Color("#332e28"), .38 / mpp);
                        stroke(p, railLine, Color("#e0d9c8"), .14 / mpp);
                    }
                }
            } else
                stroke(p, seg, white, 1.3, Qt::DashLine);
            paths.push_back({seg, len, r.kind, clamp((r.people + r.freight) / r.capacity, .08, 1.)});
        };
        double start = 0;
        for (auto section : sections) {
            if (section.end <= k - 1 || section.begin >= k)
                continue;
            double begin = std::max(start, section.begin - k + 1);
            double end = std::min(1., section.end - k + 1);
            draw(start, begin, 0);
            draw(begin, end, section.kind);
            start = std::max(end, start);
        }
        draw(start, 1, r.style);
    }
}
