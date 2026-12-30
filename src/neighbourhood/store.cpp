#include "store.hpp"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {
constexpr int limit = 16 * 1024 * 1024;
QString fileName(int x, int y) {
    return QString("%1_%2.json").arg(x).arg(y);
}
int longitude(int cell) {
    return cell >= 9000 ? cell - 18000 : cell;
}
QRectF extent(int x, int y) {
    return {x / 50., y / 100., .02, .01};
}
bool valid(QPointF p) {
    return std::isfinite(p.x()) && std::isfinite(p.y()) && p.x() >= -180 && p.x() <= 192 && p.y() >= -90 &&
           p.y() < 90;
}
double metres(QString text) {
    text = text.trimmed();
    if (text.endsWith('m'))
        text.chop(1);
    bool ok = false;
    const auto width = text.toDouble(&ok);
    return ok && width >= .3 && width <= 100 ? width : 0.;
}
} // namespace
NeighbourhoodStore::NeighbourhoodStore(QObject *parent) : QObject(parent), cache(24) {}
void NeighbourhoodStore::report(QString text) {
    if (finished)
        finished(text);
}

bool NeighbourhoodStore::decode(QByteArray const &bytes, int x, int y, Cell &out) {
    if (bytes.size() > limit)
        return false;
    const auto doc = QJsonDocument::fromJson(bytes).object();
    const auto raw = doc["elements"];
    if (!raw.isArray() || doc.contains("remark") || doc["version"].toDouble() != .6)
        return false;
    auto elements = raw.toArray();
    if (elements.size() > 25000)
        return false;
    int points = 0;
    for (const auto item : elements) {
        auto o = item.toObject();
        auto id = o["id"].toInteger();
        if (id <= 0 || o["type"] != "way")
            return false;
        auto tags = o["tags"].toObject();
        QString use = tags["building"].toString();
        bool building = !use.isEmpty() && use != "no";
        if (!building)
            use = tags["highway"].toString();
        if (use.isEmpty() || use == "construction" || use == "proposed" || use == "demolished")
            continue;
        auto line = o["geometry"].toArray();
        if (line.size() < (building ? 4 : 2) || line.size() > 4096)
            continue;
        points += line.size();
        if (points > 280000)
            return false;
        GeoFeature f;
        f.points.reserve(line.size());
        for (const auto node : line) {
            auto fields = node.toObject();
            QPointF p(fields["lon"].toDouble(400), fields["lat"].toDouble(400));
            if (!valid(p) || p.x() > 180)
                return false;
            f.points << p;
        }
        if (building && f.points.first() != f.points.last())
            continue;
        const auto bounds = f.points.boundingRect().adjusted(-1e-8, -1e-8, 1e-8, 1e-8);
        if (!bounds.intersects(extent(x, y)) || bounds.width() > .5 || bounds.height() > .5)
            continue;
        f.use = use.left(60);
        f.name = tags["name"].toString().left(160);
        const auto floors = tags["building:levels"].toString().toDouble();
        if (building && floors >= 1 && floors <= 200)
            f.floors = qRound(floors);
        f.width = metres(tags["width"].toString());
        out.push_back({id, building, bounds, std::move(f)});
    }
    return true;
}
NeighbourhoodStore::Cell *NeighbourhoodStore::load(int x, int y) {
    const QString key = fileName(x, y);
    if (auto *hit = cache.object(key))
        return hit;
    for (const QString &dir :
         {QStringLiteral(":/src/neighbourhood/samples/"), QStringLiteral("neighbourhoods/")}) {
        QFile file(dir + key);
        if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > limit)
            continue;
        Cell cell;
        if (!decode(file.read(limit + 1), x, y, cell))
            continue;
        cache.insert(key, new Cell(std::move(cell)));
        return cache.object(key);
    }
    return nullptr;
}

void NeighbourhoodStore::request(QPointF p) {
    if (pending) {
        report("A neighbourhood is already downloading");
        return;
    }
    if (!valid(p)) {
        report("Invalid geographic position");
        return;
    }
    const int x = longitude(int(std::floor(50 * p.x()))), y = int(std::floor(100 * p.y()));
    if (auto *c = load(x, y)) {
        report(QString("Local detail available · %1 ways").arg(c->size()));
        return;
    }
    if (cooldown.isValid() && cooldown.elapsed() < waitMs) {
        report(QString("Please retry in %1 s").arg(1 + (waitMs - cooldown.elapsed()) / 1000));
        return;
    }
    const auto rect = extent(x, y);
    QString bbox = QString("%1,%2,%3,%4")
                       .arg(rect.top(), 0, 'f', 2)
                       .arg(rect.left(), 0, 'f', 2)
                       .arg(rect.bottom(), 0, 'f', 2)
                       .arg(rect.right(), 0, 'f', 2);
    QString statement =
        QString("[out:json][timeout:35];(way[\"building\"](%1);way[\"highway\"](%1););out tags geom;")
            .arg(bbox);
    QUrl url("https://overpass-api.de/api/interpreter");
    url.setQuery("data=" + QString::fromLatin1(QUrl::toPercentEncoding(statement)), QUrl::StrictMode);
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", "Wisla/1.0 (https://github.com/Gyerchak/Wisla)");
    req.setTransferTimeout(55000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    pending = true;
    cooldown.start();
    waitMs = 8000;
    auto *reply = network.get(req);
    reply->setReadBufferSize(limit + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] {
        if (reply->bytesAvailable() > limit)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, x, y, reply] {
        pending = false;
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 429) {
            waitMs = 60000;
            cooldown.start();
            report("Overpass busy · wait one minute");
            return;
        }
        if (reply->bytesAvailable() > limit || reply->error() == QNetworkReply::OperationCanceledError) {
            report("Cell exceeds 16 MiB or request cancelled");
            return;
        }
        if (status != 200 || reply->error() != QNetworkReply::NoError) {
            report("Overpass request failed · " + reply->errorString());
            return;
        }
        auto data = reply->read(limit + 1);
        Cell cell;
        if (!decode(data, x, y, cell)) {
            report("Invalid or incomplete neighbourhood");
            return;
        }
        const QString key = fileName(x, y);
        QSaveFile file("neighbourhoods/" + key);
        if (!QDir().mkpath("neighbourhoods") || !file.open(QIODevice::WriteOnly) ||
            file.write(data) != data.size() || !file.commit()) {
            report("Cannot save neighbourhood · " + file.errorString());
            return;
        }
        const auto count = cell.size();
        cache.insert(key, new Cell(std::move(cell)));
        report(QString("Saved %1 ways · © OpenStreetMap contributors").arg(count));
    });
}
std::vector<GeoFeature> NeighbourhoodStore::query(QRectF view, bool buildings, std::vector<QRectF> *covered) {
    if (covered)
        covered->clear();
    view = view.normalized();
    std::vector<GeoFeature> result;
    if (!valid(view.topLeft()) || !valid(view.bottomRight()) || view.width() > .5 || view.height() > .5)
        return result;
    QSet<qint64> seen;
    const int west = int(std::floor(view.left() * 50)), east = int(std::floor(view.right() * 50));
    const int south = int(std::floor(view.top() * 100)), north = int(std::floor(view.bottom() * 100));
    if ((east - west + 1) * (north - south + 1) > 144)
        return result;
    for (int col = west; col <= east; ++col) {
        const int x = longitude(col);
        const double offset = (col - x) / 50.;
        QRectF area = view.translated(-offset, 0);
        for (int y = south; y <= north; ++y) {
            auto *cell = load(x, y);
            if (!cell)
                continue;
            bool marked = false;
            for (const auto &way : *cell) {
                if (covered && !marked && way.building == buildings) {
                    covered->push_back(extent(x, y).translated(offset, 0));
                    marked = true;
                }
                if (way.building != buildings || seen.contains(way.id) || !area.intersects(way.box))
                    continue;
                seen.insert(way.id);
                result.push_back(way.feature);
                if (offset != 0)
                    result.back().points.translate(offset, 0);
            }
        }
    }
    return result;
}
