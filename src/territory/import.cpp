#include "import.hpp"
#include "cellpack/cellpack.hpp"
#include "osmreader/osm.hpp"
#include <QCache>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace territory {
namespace {
using Id = qint64;
using Ids = std::vector<Id>;
void require(bool ok, const QString &reason) {
    if (!ok)
        throw std::runtime_error(reason.toStdString());
}

// Positive OSM IDs are sparse. Store sorted pages on disk with only a small
// directory resident, avoiding one hash-table entry per node on national maps.
class Points {
    struct Page {
        Id first;
        qint64 offset;
        int count;
    };
    struct Point {
        quint32 delta;
        qint32 x, y;
    };
    std::vector<Page> pages;
    mutable QTemporaryFile file;
    const Point *data = nullptr;
    using Window = std::array<Point, 1024>;
    mutable QCache<qsizetype, Window> cache{2048};
    const Point *readPage(const Page &page) const {
        if (data)
            return data + page.offset;
        if (auto item = cache.object(qsizetype(current)))
            return item->data();
        auto window = std::make_unique<Window>();
        qint64 bytes = page.count * qint64(sizeof(Point));
        if (!file.seek(page.offset * qint64(sizeof(Point))) ||
            file.read(reinterpret_cast<char *>(window->data()), bytes) != bytes)
            throw std::runtime_error("Cannot read the temporary node index.");
        auto result = window->data();
        cache.insert(qsizetype(current), window.release());
        return result;
    }
    Id last = 0;
    qint64 total = 0;
    mutable size_t current = 0;

  public:
    explicit Points(const QString &path) : file(path + "/nodes-XXXXXX") {
        require(file.open(), file.errorString());
    }
    void add(osm::Node point) {
        if (point.id <= last)
            throw std::runtime_error("Use a current OSM extract sorted by node ID.");
        last = point.id;
        if (pages.empty() || pages.back().count >= 1024 ||
            point.id - pages.back().first > std::numeric_limits<quint32>::max())
            pages.push_back({point.id, total, 0});
        auto &page = pages.back();
        Point item{quint32(point.id - page.first), point.lon, point.lat};
        if (file.write(reinterpret_cast<const char *>(&item), sizeof item) != sizeof item)
            throw std::runtime_error(file.errorString().toStdString());
        ++page.count;
        ++total;
    }
    qint64 map() {
        require(total > 0 && file.flush() && file.size() == qint64(total * sizeof(Point)),
                "Incomplete node table. Check space in the map directory.");
        // Mobile address space can be too fragmented for an entire national
        // index. Fall back to independent pages with a 24 MiB working set.
        if (!qEnvironmentVariableIsSet("WISLA_PAGED_OSM"))
            data = reinterpret_cast<const Point *>(file.map(0, file.size()));
        return total;
    }
    bool resolve(const Ids &refs, QPolygonF &line) const {
        line.clear();
        line.reserve(qsizetype(refs.size()));
        for (const auto id : refs) {
            if (id < pages[current].first || (current + 1 < pages.size() && pages[current + 1].first <= id)) {
                auto it = std::upper_bound(pages.begin(), pages.end(), id,
                                           [](Id key, const Page &page) { return key < page.first; });
                if (it == pages.begin())
                    return false;
                current = size_t(it - pages.begin() - 1);
            }
            const auto &page = pages[current];
            const auto delta = id - page.first;
            const auto begin = readPage(page), end = begin + page.count;
            auto p = std::lower_bound(begin, end, delta, [](const Point &pt, Id d) { return pt.delta < d; });
            if (p == end || p->delta != delta)
                return false;
            double lon = double(p->x) / 1e7;
            // Keep Chukotka continuous with the rest of the Russian mainland.
            if (lon < -160.)
                lon += 360.;
            QPointF next(lon, double(p->y) / 1e7);
            if (line.isEmpty() || line.back() != next)
                line.append(next);
        }
        return true;
    }
};
bool active(const QString &tag) {
    return !tag.isEmpty() && tag != "no" && tag != "proposed" && tag != "construction" &&
           tag != "abandoned" && tag != "demolished" && tag != "razed" && tag != "disused" &&
           tag != "removed";
}
bool track(const QString &tag) {
    return tag == "rail" || tag == "tram" || tag == "light_rail" || tag == "narrow_gauge" ||
           tag == "funicular";
}
double roadWidth(const osm::Way &way) {
    if (way.width > 0 && way.width <= 100)
        return way.width;
    const auto &type = way.highway;
    if (type == "motorway" || type == "trunk")
        return 11.;
    if (type == "primary" || type == "secondary")
        return 8.;
    if (type == "path" || type == "footway" || type == "pedestrian" || type == "cycleway" ||
        type == "steps" || type == "bridleway")
        return 2.;
    if (type == "service" || type == "track")
        return 3.5;
    return 6.;
}
bool useful(const osm::Relation &r) {
    return r.id > 0 && (active(r.building) || r.plain) && !r.members.empty();
}

// Multipolygons often reference ordinary open ways. Keep their node references
// on disk and join by the original endpoints, never by approximate proximity.
struct Part {
    Id id = 0;
    qint64 offset = -1;
    bool consumed = false;
};
class Parts {
    QTemporaryFile file;
    QDataStream stream;
    std::vector<Part> entries;

  public:
    explicit Parts(const QString &path) : file(path + "/rings-XXXXXX"), stream(&file) {
        require(file.open(), file.errorString());
    }
    void collect(const osm::Relation &r) {
        if (useful(r))
            for (auto member : r.members)
                entries.push_back({member.way});
    }
    void index() {
        std::sort(entries.begin(), entries.end(), [](auto &a, auto &b) { return a.id < b.id; });
        entries.erase(
            std::unique(entries.begin(), entries.end(), [](auto &a, auto &b) { return a.id == b.id; }),
            entries.end());
    }
    Part *get(Id id) {
        auto it =
            std::lower_bound(entries.begin(), entries.end(), id, [](auto &a, Id key) { return a.id < key; });
        return it != entries.end() && it->id == id ? &*it : nullptr;
    }
    void store(Part &part, const osm::Way &way) {
        part.offset = file.pos();
        stream << way.building << way.name << qint32(way.floors) << qint64(way.nodes.size());
        const auto bytes = qint64(way.nodes.size() * sizeof(Id));
        if (stream.status() != QDataStream::Ok ||
            file.write(reinterpret_cast<const char *>(way.nodes.data()), bytes) != bytes)
            throw std::runtime_error("Could not save an OSM building part.");
    }
    bool load(const Part &p, osm::Way &way) {
        if (p.offset < 0)
            return false;
        require(file.seek(p.offset), file.errorString());
        way.id = p.id;
        qint64 n = 0;
        qint32 floors = 0;
        stream >> way.building >> way.name >> floors >> n;
        require(stream.status() == QDataStream::Ok && n >= 0 && n <= 2000000, "Unreadable building part.");
        way.floors = floors;
        way.nodes.resize(size_t(n));
        const auto bytes = qint64(n * sizeof(Id));
        require(file.read(reinterpret_cast<char *>(way.nodes.data()), bytes) == bytes,
                "Truncated building part.");
        return true;
    }
    template <class F> void leftovers(F emitWay) {
        osm::Way way;
        for (auto &part : entries)
            if (!part.consumed && load(part, way) && active(way.building))
                emitWay(way);
    }
};
struct Chain {
    Ids nodes;
    std::vector<Part *> parts;
};
std::vector<Chain> rings(std::vector<Chain> pieces) {
    std::vector<Chain> result;
    std::unordered_multimap<Id, size_t> ends;
    for (size_t i = 0; i < pieces.size(); ++i) {
        const auto &refs = pieces[i].nodes;
        if (refs.size() >= 2 && refs.front() != refs.back()) {
            ends.emplace(refs.front(), i);
            ends.emplace(refs.back(), i);
        }
    }
    for (auto &segment : pieces) {
        if (segment.nodes.size() < 2)
            continue;
        Chain loop = std::move(segment);
        auto &refs = loop.nodes;
        while (refs.front() != refs.back()) {
            const auto range = ends.equal_range(refs.back());
            auto it = std::find_if(range.first, range.second,
                                   [&](auto &e) { return !pieces[e.second].nodes.empty(); });
            if (it == range.second)
                break;
            auto &tail = pieces[it->second];
            if (refs.back() == tail.nodes.front())
                refs.insert(refs.end(), tail.nodes.begin() + 1, tail.nodes.end());
            else
                refs.insert(refs.end(), tail.nodes.rbegin() + 1, tail.nodes.rend());
            loop.parts.push_back(tail.parts.front());
            tail.nodes.clear();
        }
        if (refs.size() >= 4 && refs.front() == refs.back())
            result.push_back(std::move(loop));
    }
    return result;
}
class Convert {
    cellpack::Writer output;
    Points nodes;
    Parts parts;
    Totals total;
    void building(quint64 id, GeoFeature &feature) {
        if (feature.points.size() < 4 || !feature.points.isClosed() ||
            feature.points.boundingRect().isEmpty()) {
            ++total.incompleteBuildings;
            return;
        }
        total.courtyards += qint64(feature.holes.size());
        if (feature.floors > 0)
            ++total.levels;
        ++total.buildings;
        output.add({id, true, feature});
    }
    void house(const osm::Way &way) {
        if (way.nodes.size() < 4 || way.nodes.front() != way.nodes.back()) {
            ++total.incompleteBuildings;
            return;
        }
        GeoFeature f;
        if (!nodes.resolve(way.nodes, f.points)) {
            ++total.incompleteWays;
            return;
        }
        f.floors = way.floors;
        f.name = way.name;
        f.use = way.building;
        building(quint64(way.id), f);
    }
    void way(const osm::Way &w) {
        ++total.ways;
        if (w.id < 1 || w.nodes.size() < 2)
            return;
        if (auto part = parts.get(w.id))
            parts.store(*part, w);
        else if (active(w.building))
            house(w);
        const bool rail = track(w.railway);
        if (w.area || (!rail && !active(w.highway)))
            return;
        GeoFeature f;
        if (!nodes.resolve(w.nodes, f.points) || f.points.size() < 2) {
            ++total.incompleteWays;
            return;
        }
        f.use = rail ? "railway" : w.highway;
        f.name = w.name.isEmpty() ? w.ref : w.name;
        f.width = rail ? 4 : roadWidth(w);
        if (rail)
            ++total.tracks;
        else
            ++total.streets;
        output.add({quint64(w.id), false, f});
    }
    void assemble(const osm::Relation &r) {
        if (!useful(r))
            return;
        std::vector<Chain> outer, inner;
        QString tag = r.building, name = r.name;
        int levels = r.floors;
        bool incomplete = false;
        for (auto m : r.members) {
            auto part = parts.get(m.way);
            osm::Way w;
            if (!part || !parts.load(*part, w) || w.nodes.size() < 2) {
                incomplete = true;
                continue;
            }
            if (!m.inner) {
                if (tag.isEmpty() && active(w.building))
                    tag = w.building;
                if (name.isEmpty() && active(w.building))
                    name = w.name;
                if (!levels)
                    levels = w.floors;
            }
            (m.inner ? inner : outer).push_back({std::move(w.nodes), {part}});
        }
        if (!active(tag))
            return;
        auto exteriors = rings(std::move(outer));
        auto courtyards = rings(std::move(inner));
        if (incomplete || exteriors.empty())
            ++total.incompleteBuildings;
        std::vector<GeoFeature> features(exteriors.size());
        for (size_t i = 0; i < features.size(); ++i) {
            auto &f = features[i];
            f.name = name;
            f.floors = levels;
            f.use = tag;
            if (!nodes.resolve(exteriors[i].nodes, f.points) || f.points.size() < 4) {
                f.points.clear();
                ++total.incompleteWays;
                continue;
            }
            for (auto p : exteriors[i].parts)
                p->consumed = true;
        }
        for (const auto &ring : courtyards) {
            QPolygonF hole;
            if (!nodes.resolve(ring.nodes, hole) || hole.size() < 4) {
                ++total.incompleteWays;
                continue;
            }
            GeoFeature *best = nullptr;
            double smallest = 1e15;
            for (auto &candidate : features) {
                auto rect = candidate.points.boundingRect();
                double size = rect.width() * rect.height();
                if (size < smallest && rect.contains(hole.front()) &&
                    candidate.points.containsPoint(hole.front(), Qt::OddEvenFill)) {
                    smallest = size;
                    best = &candidate;
                }
            }
            if (best)
                best->holes.push_back(std::move(hole));
        }
        require(quint64(r.id) < (quint64(1) << 47) && features.size() < 65536,
                "Too many parts in one OSM relation.");
        for (size_t i = 0; i < features.size(); ++i)
            if (!features[i].points.isEmpty())
                building((quint64(1) << 63) | (quint64(r.id) << 16) | i, features[i]);
    }

  public:
    explicit Convert(const QString &path)
        : output(path), nodes(QFileInfo(path).absolutePath()), parts(QFileInfo(path).absolutePath()) {}
    Totals run(QFile &file, const Progress &notify) {
        auto report = [&](const QString &name, int step) {
            if (notify)
                notify(name, step);
        };
        report("Indexing coordinates", 0);
        Ids ways, relations;
        osm::Callbacks first;
        first.node = [&](auto point) { nodes.add(point); };
        first.wayBlock = [&](auto offset) { ways.push_back(offset); };
        first.relationBlock = [&](auto offset) { relations.push_back(offset); };
        first.relation = [&](auto &relation) { parts.collect(relation); };
        first.progress = [&](qint64 offset) {
            report("Indexing coordinates", int(300. * offset / file.size()));
        };
        osm::read(file, first);
        total.nodes = nodes.map();
        parts.index();
        require(!ways.empty(), "No OSM geometry blocks.");
        osm::Callbacks second;
        second.way = [&](auto &w) { way(w); };
        size_t count = 0;
        second.progress = [&](qint64) {
            report("Mapping buildings and streets", 300 + int(380. * ++count / ways.size()));
        };
        osm::readBlocks(file, ways, second);
        count = 0;
        osm::Callbacks last;
        last.relation = [&](auto &relation) { assemble(relation); };
        last.progress = [&](qint64) {
            report("Joining courtyards", 680 + int(50. * ++count / relations.size()));
        };
        osm::readBlocks(file, relations, last);
        parts.leftovers([&](auto &w) { house(w); });
        require(total.buildings > 0 && total.streets > 0,
                "The extract does not contain both houses and streets.");
        report("Packing map cells", 730);
        output.finish([&](int p) { report("Packing map cells", 730 + 270 * std::clamp(p, 0, 100) / 100); });
        return total;
    }
};
} // namespace
Totals convert(QString source, QString output, Progress progress) {
    QFile file(source);
    require(file.open(QIODevice::ReadOnly), file.errorString());
    require(file.size() > 0 && QFileInfo(source).absoluteFilePath() != QFileInfo(output).absoluteFilePath(),
            "Choose separate source and output files.");
    require(QDir().mkpath(QFileInfo(output).absolutePath()), "Could not open the map directory.");
    return Convert(output).run(file, progress);
}
} // namespace territory
