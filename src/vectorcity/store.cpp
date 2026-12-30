#include "store.hpp"
#include "mvt.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QNetworkReply>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
constexpr int grid = citytile::grid;
constexpr qint64 keepSeconds = 7 * 24 * 60 * 60;
constexpr int cellBudget = 20;
constexpr double mercatorLatitude = 85.0511287798066;

double northing(double latitude) {
    double radians = std::clamp(latitude, -mercatorLatitude, mercatorLatitude) * std::numbers::pi / 180.;
    return std::clamp((1 - std::asinh(std::tan(radians)) / std::numbers::pi) * .5 * grid, 0., double(grid));
}
double easting(double longitude) {
    return (longitude + 180) / 360. * grid;
}
QString path(const QString &dir, int x, int y) {
    return dir + QString("/14_%1_%2.mvt").arg(x).arg(y);
}
bool mayUse(const QFileInfo &info) {
    return info.isFile() && !info.isSymLink() && info.size() <= citytile::maxBytes &&
           info.lastModified().toSecsSinceEpoch() + keepSeconds > QDateTime::currentSecsSinceEpoch();
}
bool valid(QRectF r) {
    return std::isfinite(r.left()) && std::isfinite(r.right()) && std::isfinite(r.top()) &&
           std::isfinite(r.bottom()) && !r.isEmpty() && r.left() >= -360 && r.right() <= 360 &&
           r.width() <= 1.5 && r.height() <= 1.5 && r.bottom() > -mercatorLatitude &&
           r.top() < mercatorLatitude;
}
QUrl expand(QString pattern, int x, int y) {
    pattern.replace("{z}", "14").replace("{x}", QString::number(x)).replace("{y}", QString::number(y));
    return QUrl(pattern, QUrl::StrictMode);
}
} // namespace
struct VectorCity::Tile {
    citytile::Shapes shapes;
    qint64 expires = 0;
};
VectorCity::VectorCity(QObject *parent) : QObject(parent), cache(cellBudget + 4) {
    provider = qEnvironmentVariable("WISLA_VECTOR_URL",
                                    "https://vector.openstreetmap.org/shortbread_v1/{z}/{x}/{y}.mvt");
    const auto id = QCryptographicHash::hash(provider.toUtf8(), QCryptographicHash::Sha256).toHex().left(24);
    base = QStringLiteral("vector-cache/") + QString::fromLatin1(id);
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (!active)
                return;
            if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended) {
                cancel();
                visible.clear();
            } else if (changed)
                changed();
        });
    }
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, [this] { pump(); });
}
VectorCity::~VectorCity() {
    cancel();
}
void VectorCity::cancel() {
    timer.stop();
    if (live) {
        auto *reply = live;
        live = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}
void VectorCity::stop(QString reason) {
    blocked = true;
    setEnabled(false);
    if (message)
        message(reason);
}
void VectorCity::setEnabled(bool value) {
    if (value && blocked) {
        if (message)
            message("Live map unavailable for this session.");
        return;
    }
    if (active == value)
        return;
    if (value) {
        const auto url = expand(provider, 0, 0);
        if (!provider.contains("{z}") || !provider.contains("{x}") || !provider.contains("{y}") ||
            !url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() || url.scheme() != "https") {
            stop("Live map needs a valid HTTPS XYZ provider.");
            return;
        }
    }
    active = value;
    if (!value) {
        cancel();
        visible.clear();
    }
    if (changed)
        changed();
}

void VectorCity::view(QRectF view, double mpp) {
    if (!active)
        return;
    view = view.normalized();
    QList<Key> keys;
    if (valid(view) && mpp > 0 && mpp < 4) {
        // Half-open intersection. No ring of neighbours is fetched.
        const auto left = easting(view.left()), right = easting(view.right());
        const auto top = northing(view.bottom()), bottom = northing(view.top());
        const double centerX = (left + right) * .5, centerY = (top + bottom) * .5;
        auto priority = [&](Key k) {
            double dx = std::remainder(k.x + .5 - centerX, grid);
            double dy = k.y + .5 - centerY;
            return dx * dx + dy * dy;
        };
        // At high latitudes, many tiles can be visible. Only service the central ones.
        for (int x = std::max(int(std::floor(left)), int(std::floor(centerX)) - cellBudget);
             x < std::min(int(std::ceil(right)), int(std::floor(centerX)) + cellBudget + 1); ++x)
            for (int y = std::max(int(std::floor(top)), int(std::floor(centerY)) - cellBudget);
                 y < std::min(int(std::ceil(bottom)), int(std::floor(centerY)) + cellBudget + 1); ++y)
                keys.append(Key{(x + grid) % grid, y});
        std::stable_sort(keys.begin(), keys.end(), [&](Key a, Key b) { return priority(a) < priority(b); });
        if (keys.size() > cellBudget)
            keys.resize(cellBudget);
    }
    if (visible == keys) {
        if (!live && !timer.isActive()) {
            for (auto k : visible) {
                auto *item = cache.object(k.id());
                if (!item || item->expires <= QDateTime::currentSecsSinceEpoch()) {
                    timer.start(500);
                    break;
                }
            }
        }
        return;
    }
    // Cancel pending dispatches immediately if the player leaves or changes area.
    timer.stop();
    if (live && !keys.contains(Key{live->property("x").toInt(), live->property("y").toInt()}))
        cancel();
    visible = keys;
    if (!keys.empty() && !live)
        timer.start(550);
}
void VectorCity::pump() {
    if (!active || live || visible.empty())
        return;
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        auto state = app->applicationState();
        if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended)
            return;
    }
    if (!QDir().mkpath(base)) {
        stop("Cannot create the live vector cache.");
        return;
    }
    bool loaded = false;
    for (const auto key : std::as_const(visible)) {
        auto *existing = cache.object(key.id());
        if (existing && existing->expires > QDateTime::currentSecsSinceEpoch())
            continue;
        const QString file = path(base, key.x, key.y);
        auto tile = std::make_unique<Tile>();
        QFileInfo info(file);
        if (mayUse(info)) {
            QFile input(file);
            if (!input.open(QIODevice::ReadOnly) ||
                !citytile::decode(input.read(citytile::maxBytes + 1), key.x, key.y, tile->shapes)) {
                stop("Invalid cached vector tile. Check vector-cache before retrying.");
                return;
            }
            tile->expires = info.lastModified().toSecsSinceEpoch() + keepSeconds;
            cache.insert(key.id(), tile.release());
            loaded = true;
            continue;
        }
        auto url = expand(provider, key.x, key.y);
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setRawHeader("User-Agent", "Wisla/0.5.0 (+https://github.com/Gyerchak/Wisla/issues)");
        request.setTransferTimeout(25000);
        auto *reply = network.get(request);
        live = reply;
        reply->setProperty("x", key.x);
        reply->setProperty("y", key.y);
        reply->setReadBufferSize(citytile::maxBytes + 1);
        connect(reply, &QNetworkReply::readyRead, this, [reply] {
            if (reply->bytesAvailable() > citytile::maxBytes)
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, key, file, reply] {
            reply->deleteLater();
            if (reply != live)
                return;
            live = nullptr;
            if (!active || !visible.contains(key))
                return;
            int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 429) {
                stop("Live tile rate limit. Requests stopped for this session.");
                return;
            }
            if (reply->error() != QNetworkReply::NoError || (status != 200 && status != 204)) {
                stop(QString("Live tile provider unavailable (%1). Streaming stopped.").arg(status));
                return;
            }
            if (reply->rawHeader("Cache-Control").toLower().contains("no-store")) {
                stop("Live tile provider disallows caching. Streaming stopped.");
                return;
            }
            auto bytes = reply->read(citytile::maxBytes + 1);
            auto received = std::make_unique<Tile>();
            if (!citytile::decode(bytes, key.x, key.y, received->shapes)) {
                stop("Malformed or oversized vector tile. Streaming stopped.");
                return;
            }
            QSaveFile out(file);
            if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
                stop("Unable to persist vector tiles. Streaming stopped.");
                return;
            }
            received->expires = QDateTime::currentSecsSinceEpoch() + keepSeconds;
            cache.insert(key.id(), received.release());
            timer.start(350);
            if (changed)
                changed();
        });
        break;
    }
    if (loaded && changed)
        changed();
}
std::vector<GeoFeature> VectorCity::query(QRectF view, bool buildings) {
    std::vector<GeoFeature> out;
    view = view.normalized();
    if (!active || !valid(view))
        return out;
    for (auto key : std::as_const(visible)) {
        auto *cell = cache.object(key.id());
        if (!cell)
            continue;
        const auto &items = buildings ? cell->shapes.buildings : cell->shapes.roads;
        const double center = (key.x + .5) * 360. / grid - 180;
        double shift = 360 * std::round((view.center().x() - center) / 360);
        auto range = view.translated(-shift, 0);
        for (auto &item : items) {
            if (!item.bounds.intersects(range))
                continue;
            out.push_back(item.feature);
            if (shift) {
                out.back().points.translate(shift, 0);
                for (auto &hole : out.back().holes)
                    hole.translate(shift, 0);
            }
        }
    }
    return out;
}

namespace {
// Intersect the interval a + t*(b-a), 0<=t<=1, with a closed local cell.
bool interval(QPointF a, QPointF b, const QRectF &rect, double &lo, double &hi) {
    lo = 0;
    hi = 1;
    auto axis = [&](double start, double step, double left, double right) {
        if (step == 0)
            return start >= left && start <= right;
        double first = (left - start) / step, last = (right - start) / step;
        if (first > last)
            std::swap(first, last);
        lo = std::max(lo, first);
        hi = std::min(hi, last);
        return lo < hi;
    };
    return axis(a.x(), b.x() - a.x(), rect.left(), rect.right()) &&
           axis(a.y(), b.y() - a.y(), rect.top(), rect.bottom());
}
} // namespace

void citytile::merge(std::vector<GeoFeature> &local, const std::vector<QRectF> &covered,
                     std::vector<GeoFeature> live, bool buildings) {
    local.reserve(local.size() + live.size());
    std::vector<std::pair<double, double>> cut;
    for (auto &feature : live) {
        if (feature.points.size() < 2)
            continue;
        const auto bounds = feature.points.boundingRect().adjusted(-1e-10, -1e-10, 1e-10, 1e-10);
        if (std::none_of(covered.begin(), covered.end(),
                         [&](const QRectF &r) { return r.intersects(bounds); })) {
            local.push_back(std::move(feature));
            continue;
        }
        if (buildings) {
            // A building way with a node in a cached cell is already represented
            // there as a complete polygon. Avoid slicing off roofs or courtyards.
            bool known = false;
            for (const auto &rect : covered) {
                if (!rect.intersects(bounds))
                    continue;
                if (rect.contains(bounds.center()) ||
                    std::any_of(feature.points.cbegin(), feature.points.cend(),
                                [&](QPointF p) { return rect.contains(p); })) {
                    known = true;
                    break;
                }
            }
            if (!known)
                local.push_back(std::move(feature));
            continue;
        }
        // Live strokes can span several cached cells. Split only at their edges,
        // never bridge separate outside fragments through an offline street.
        QPolygonF part;
        auto finish = [&] {
            if (part.size() > 1) {
                local.push_back(feature);
                local.back().points = std::move(part);
            }
            part.clear();
        };
        for (int i = 1; i < feature.points.size(); ++i) {
            const auto a = feature.points.at(i - 1), b = feature.points.at(i);
            if (a == b)
                continue;
            cut.clear();
            for (auto &r : covered) {
                double lo, hi;
                if (interval(a, b, r, lo, hi))
                    cut.emplace_back(lo, hi);
            }
            std::sort(cut.begin(), cut.end());
            auto emitPiece = [&](double start, double end) {
                if (end - start <= 1e-10)
                    return;
                auto first = start == 0 ? a : a + (b - a) * start;
                auto last = end == 1 ? b : a + (b - a) * end;
                if (!part.empty() && part.last() != first)
                    finish();
                if (part.empty())
                    part << first;
                part << last;
            };
            double cursor = 0;
            for (auto [lo, hi] : cut) {
                emitPiece(cursor, lo);
                cursor = std::max(cursor, hi);
            }
            emitPiece(cursor, 1);
        }
        finish();
    }
}

std::vector<GeoFeature> VectorCity::query(QRectF view, bool buildings, NeighbourhoodStore &local) {
    if (!active)
        return local.query(view, buildings);
    std::vector<QRectF> covered;
    auto cached = local.query(view, buildings, &covered);
    auto liveFeatures = query(view, buildings);
    if (covered.empty())
        return liveFeatures;
    citytile::merge(cached, covered, std::move(liveFeatures), buildings);
    return cached;
}
