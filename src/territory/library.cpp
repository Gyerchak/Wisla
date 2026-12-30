#include "library.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <stdexcept>

namespace territory {
namespace {
QJsonDocument embedded(const char *path) {
    QFile file(QString::fromLatin1(path));
    if (!file.open(QIODevice::ReadOnly))
        throw std::runtime_error("Missing atlas street catalogue");
    return QJsonDocument::fromJson(file.readAll());
}
} // namespace
const std::vector<Region> &catalogue() {
    static const std::vector<Region> items = [] {
        auto files = embedded(":/territory/ready.json");
        if (!files.isObject())
            throw std::runtime_error("Unreadable atlas pack list");
        auto published = files.object();
        std::vector<Region> result;
        for (auto v : embedded(":/territory/catalog.json").array()) {
            auto o = v.toObject();
            Region r;
            r.id = o["id"].toString();
            r.name = o["name"].toString();
            r.label = o["label"].toString();
            for (auto c : o["countries"].toArray())
                r.countries << c.toString();
            for (auto c : o["nearby"].toArray())
                r.nearby << c.toString();
            auto box = o["bounds"].toArray();
            if (box.size() != 4)
                throw std::runtime_error("Missing atlas extents");
            r.bounds = QRectF(QPointF(box[0].toDouble(), box[1].toDouble()),
                              QPointF(box[2].toDouble(), box[3].toDouble()));
            r.url = o["url"].toString();
            r.dated = o["dated"].toString();
            r.md5 = o["md5"].toString().toLatin1();
            r.bytes = o["bytes"].toInteger();
            r.places = o["places"].toInt();
            const auto pack = published.value(r.id).toObject();
            r.packed = pack["bytes"].toInteger();
            r.sha256 = pack["sha256"].toString().toLatin1();
            if (!r.bounds.isValid() || r.bytes <= 0 || r.md5.size() != 32 || r.id.isEmpty() ||
                r.countries.isEmpty() || (!pack.isEmpty() && (r.packed <= 0 || r.sha256.size() != 64)))
                throw std::runtime_error("Invalid atlas detail catalogue");
            result.push_back(std::move(r));
        }
        if (result.size() != 69)
            throw std::runtime_error("Incomplete atlas street catalogue");
        return result;
    }();
    return items;
}
const Region &region(QString key) {
    for (auto &r : catalogue())
        if (r.id == key)
            return r;
    throw std::runtime_error("Unknown territory identifier.");
}
QString sourceFor(QString code, QPointF where, QString site) {
    if (code.isEmpty() || code == "PL")
        return {};
    if (!site.isEmpty())
        for (auto &r : catalogue())
            if (r.nearby.contains(site))
                return r.id;
    QString fallback;
    for (const auto &r : catalogue())
        if (r.countries.contains(code)) {
            if (r.bounds.contains(where))
                return r.id;
            fallback = r.id;
        }
    return fallback;
}
QString packFile(QString root, QString key) {
    return QDir(root).filePath("territory/installed/" + key + ".wcity");
}
Library::Library(QString folder) : root(folder.isEmpty() ? QDir::currentPath() : folder) {
    refresh();
}
void Library::refresh() {
    readers.clear();
    installed.clear();
    for (const auto &r : catalogue()) {
        auto path = packFile(root, r.id);
        auto file = QFileInfo(path);
        if (!file.isFile())
            continue;
        Local local;
        try {
            cellpack::Reader inspect(path);
            local.buildings = inspect.count(true);
            local.lines = inspect.count(false);
            local.bytes = file.size();
            if (!local.buildings || !local.lines)
                local.failure = "Incomplete file";
        } catch (const std::exception &e) {
            local.failure = QString::fromUtf8(e.what());
        }
        installed.insert(r.id, local);
    }
}
bool Library::available(QString country, QPointF where) const {
    return ready(sourceFor(country, where));
}
std::vector<GeoFeature> Library::query(QRectF window, bool buildings) {
    std::vector<GeoFeature> result;
    if (installed.isEmpty() || !window.isValid() || window.width() > 8 || window.height() > 2)
        return result;
    QSet<quint64> seen;
    QHash<quint64, std::vector<QRectF>> relationBounds;
    for (const auto &r : catalogue()) {
        if (!ready(r.id) || !window.intersects(r.bounds.adjusted(-.05, -.05, .05, .05)))
            continue;
        try {
            auto *file = readers.object(r.id);
            if (!file) {
                file = new cellpack::Reader(packFile(root, r.id));
                readers.insert(r.id, file);
            }
            // A feature on a border can occur in two official extracts.
            auto candidates = file->query(window, buildings);
            for (auto &rec : candidates) {
                if (rec.id & (quint64(1) << 63)) {
                    // Clipping can leave different subsets of one multi-outer
                    // relation in neighbouring files. Match surviving rings
                    // by relation and extent, never their extract-local order.
                    auto &boxes = relationBounds[rec.id >> 16];
                    const auto box = rec.feature.points.boundingRect();
                    if (std::find(boxes.cbegin(), boxes.cend(), box) != boxes.cend())
                        continue;
                    boxes.push_back(box);
                } else {
                    if (seen.contains(rec.id))
                        continue;
                    seen.insert(rec.id);
                }
                result.push_back(std::move(rec.feature));
            }
        } catch (const std::exception &e) {
            readers.remove(r.id);
            installed[r.id].failure = QString::fromUtf8(e.what());
            if (error)
                error("Map error in " + r.name + ". Open Map packs to repair.");
        }
    }
    return result;
}
} // namespace territory
