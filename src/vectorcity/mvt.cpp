#include "mvt.hpp"
#include <QHash>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>

namespace citytile {
namespace {
using Bytes = QByteArrayView;
struct Invalid {};
void require(bool v) {
    if (!v)
        throw Invalid{};
}
struct Value {
    unsigned tag = 0, wire = 0;
    quint64 number = 0;
    Bytes bytes;
};
struct Cursor {
    Bytes remaining;
    bool more() const { return !remaining.empty(); }
    Bytes take(qsizetype len) {
        require(len >= 0 && len <= remaining.size());
        auto r = remaining.first(len);
        remaining = remaining.sliced(len);
        return r;
    }
    quint64 var() {
        quint64 result = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            const auto part = static_cast<unsigned char>(take(1)[0]);
            require(shift != 63 || part <= 1);
            result |= quint64(part & 127) << shift;
            if (part < 128)
                return result;
        }
        throw Invalid{};
    }
    quint32 small() {
        auto x = var();
        require(x <= 0xffffffffu);
        return quint32(x);
    }
    Value next() {
        const auto key = small();
        Value f;
        f.tag = key >> 3;
        f.wire = key & 7;
        require(f.tag != 0);
        switch (f.wire) {
        case 0:
            f.number = var();
            break;
        case 1:
            f.number = qFromLittleEndian<quint64>(take(8).data());
            break;
        case 2:
            f.bytes = take(small());
            break;
        case 5:
            f.number = qFromLittleEndian<quint32>(take(4).data());
            break;
        default:
            throw Invalid{};
        }
        return f;
    }
};
qint64 zig(quint64 n) {
    return (n & 1) ? -qint64(n >> 1) - 1 : qint64(n >> 1);
}
QString string(Bytes b) {
    return QString::fromUtf8(b.first(std::min<qsizetype>(512, b.size())));
}
QString value(Bytes data) {
    Cursor c{data};
    while (c.more()) {
        auto f = c.next();
        if (f.tag == 1 && f.wire == 2)
            return string(f.bytes);
        if (f.tag == 2 && f.wire == 5)
            return QString::number(std::bit_cast<float>(quint32(f.number)));
        if (f.tag == 3 && f.wire == 1)
            return QString::number(std::bit_cast<double>(f.number));
        if (f.wire == 0) {
            if (f.tag == 6)
                return QString::number(zig(f.number));
            if (f.tag == 7)
                return f.number ? "true" : "false";
            if (f.tag == 4 || f.tag == 5)
                return QString::number(f.number);
        }
    }
    return {};
}
struct Properties {
    QString kind, name, ref;
    bool rail = false;
    int floors = 0;
    double height = 0, width = 0;
    void add(const QString &key, const QString &v) {
        if (key == "name")
            name = v;
        else if (key == "ref")
            ref = v;
        else if (key == "kind" || key == "building" || key == "highway")
            kind = v;
        else if (key == "rail")
            rail = v == "true" || v == "1";
        else if (key == "building:levels" || key == "levels") {
            double n = v.toDouble();
            if (n >= 1 && n <= 250)
                floors = qRound(n);
        } else if (key == "height" || key == "render_height") {
            auto h = v.toDouble();
            if (h >= 1 && h <= 1100)
                height = h;
        } else if (key == "width") {
            auto w = v.toDouble();
            if (w >= .3 && w <= 100)
                width = w;
        }
    }
};
struct Raw {
    quint64 id = 0;
    quint64 type = 0;
    Bytes commands;
    Properties attrs;
};
struct Layer {
    QString name;
    int extent = 4096;
    std::vector<QString> keys, values;
    std::vector<Bytes> features;
    bool parse(Bytes bytes) {
        Cursor c{bytes};
        while (c.more()) {
            auto f = c.next();
            if (f.tag == 1 && f.wire == 2)
                name = string(f.bytes);
            if (f.tag == 5 && f.wire == 0) {
                require(f.number > 0 && f.number <= 65536);
                extent = int(f.number);
            }
        }
        if (name != "buildings" && name != "streets" && name != "street_labels")
            return false;
        c = {bytes};
        while (c.more()) {
            auto f = c.next();
            if (f.wire != 2)
                continue;
            if (f.tag == 2)
                features.push_back(f.bytes);
            if (f.tag == 3)
                keys.push_back(string(f.bytes));
            if (f.tag == 4)
                values.push_back(value(f.bytes));
            require(keys.size() <= 4096 && values.size() <= 65536 && features.size() <= 70000);
        }
        return true;
    }
    Raw read(Bytes bytes) const {
        Raw feature;
        Cursor c{bytes};
        int pairs = 0;
        while (c.more()) {
            auto f = c.next();
            if (f.tag == 1 && f.wire == 0)
                feature.id = f.number;
            if (f.tag == 3 && f.wire == 0)
                feature.type = f.number;
            if (f.tag == 4 && f.wire == 2)
                feature.commands = f.bytes;
            if (f.tag == 2 && f.wire == 2) {
                Cursor attrs{f.bytes};
                while (attrs.more()) {
                    auto key = attrs.small();
                    auto v = attrs.small();
                    require(++pairs <= 128 && key < keys.size() && v < values.size());
                    feature.attrs.add(keys[key], values[v]);
                }
            }
        }
        return feature;
    }
};
// MVT coordinates are y-down. Keep that coordinate system until rings have
// been grouped and geometry in the renderer's overlap buffer has been clipped.
double twiceArea(const QPolygonF &poly) {
    double area = 0;
    for (int i = 1; i < poly.size(); ++i)
        area += poly[i - 1].x() * poly[i].y() - poly[i].x() * poly[i - 1].y();
    return area;
}
QPolygonF clipRing(QPolygonF poly, double size) {
    if (poly.isClosed())
        poly.removeLast();
    for (int side = 0; side < 4 && !poly.empty(); ++side) {
        const auto distance = [&](QPointF p) {
            double x = side < 2 ? p.x() : p.y();
            return side % 2 == 0 ? x : size - x;
        };
        QPolygonF clipped;
        auto prev = poly.last();
        for (auto point : std::as_const(poly)) {
            const auto old = distance(prev), now = distance(point);
            if ((old < 0) != (now < 0))
                clipped << prev + (point - prev) * (old / (old - now));
            if (now >= 0)
                clipped << point;
            prev = point;
        }
        poly.swap(clipped);
    }
    if (!poly.empty() && !poly.isClosed())
        poly.append(poly.front());
    return poly;
}
bool clipSegment(QPointF &a, QPointF &b, double size) {
    double lo = 0, hi = 1;
    auto d = b - a;
    for (int axis = 0; axis < 2; ++axis) {
        double start = axis ? a.y() : a.x(), step = axis ? d.y() : d.x();
        if (step == 0) {
            if (start < 0 || start >= size)
                return false;
            continue;
        }
        double u = -start / step, v = (size - start) / step;
        if (u > v)
            std::swap(u, v);
        lo = std::max(lo, u);
        hi = std::min(hi, v);
    }
    if (lo >= hi)
        return false;
    b = a + d * hi;
    a += d * lo;
    return a != b;
}
struct Decoder {
    int x, y;
    Shapes result;
    int vertices = 0, parts = 0;
    using Segment = std::pair<quint64, quint64>;
    QHash<Segment, QString> labels;
    QHash<quint64, QString> byId;
    // Exact segment keys provide a conservative join for stroke/label layers
    // whose provider does not publish feature IDs.
    static Segment segment(QPointF a, QPointF b) {
        auto key = [](QPointF p) { return (quint64(quint32(qRound(p.x()))) << 32) | quint32(qRound(p.y())); };
        auto u = key(a), v = key(b);
        return {std::min(u, v), std::max(u, v)};
    }
    QPolygonF geographic(QPolygonF poly, double extent) const {
        for (auto &p : poly) {
            p.setX(360. * (x + p.x() / extent) / grid - 180);
            double lat = std::atan(std::sinh(std::numbers::pi * (1 - 2 * (y + p.y() / extent) / grid)));
            p.setY(lat * 180. / std::numbers::pi);
        }
        return poly;
    }
    void append(std::vector<Item> &to, QPolygonF poly, double extent, const GeoFeature &model) {
        require(++parts <= 100000);
        GeoFeature f = model;
        f.points = geographic(std::move(poly), extent);
        auto bounds = f.points.boundingRect().adjusted(-1e-10, -1e-10, 1e-10, 1e-10);
        to.push_back({bounds, std::move(f)});
    }
    void line(const QPolygonF &poly, const Raw &raw, const Layer &layer) {
        if (layer.name == "street_labels") {
            auto name = raw.attrs.name.isEmpty() ? raw.attrs.ref : raw.attrs.name;
            if (name.isEmpty())
                return;
            if (raw.id)
                byId.insert(raw.id, name);
            for (int i = 1; i < poly.size(); ++i) {
                require(labels.size() <= 180000);
                labels.insert(segment(poly[i - 1], poly[i]), name);
            }
            return;
        }
        if (raw.attrs.rail)
            return;
        GeoFeature f;
        f.width = raw.attrs.width;
        f.use = raw.attrs.kind;
        f.name = raw.attrs.name;
        if (f.name.isEmpty() && raw.id)
            f.name = byId.value(raw.id);
        QPolygonF part;
        for (int i = 1; i < poly.size(); ++i) {
            auto a = poly[i - 1], b = poly[i];
            if (f.name.isEmpty())
                f.name = labels.value(segment(a, b));
            if (!clipSegment(a, b, layer.extent))
                continue;
            if (!part.empty() && part.last() != a) {
                append(result.roads, std::move(part), layer.extent, f);
                part.clear();
            }
            if (part.empty())
                part << a;
            part << b;
        }
        if (!part.empty())
            append(result.roads, std::move(part), layer.extent, f);
    }
    void feature(const Raw &raw, const Layer &layer) {
        const bool building = layer.name == "buildings";
        if (raw.type != (building ? 3u : 2u))
            return;
        Cursor c{raw.commands};
        qint64 px = 0, py = 0;
        QPolygonF poly;
        bool haveOuter = false;
        while (c.more()) {
            const auto op = c.small(), count = op >> 3, kind = op & 7;
            require(count && count <= 100000);
            if (kind == 7) {
                require(building && count == 1 && poly.size() >= 3);
                if (!poly.isClosed())
                    poly.append(poly.front());
                double area = twiceArea(poly);
                auto ring = clipRing(poly, layer.extent);
                poly.clear();
                bool usable = ring.size() >= 4 && std::abs(twiceArea(ring)) > .0001;
                if (area > 0) {
                    haveOuter = usable;
                    if (!usable)
                        continue;
                    GeoFeature f;
                    f.use = raw.attrs.kind.isEmpty() ? "yes" : raw.attrs.kind;
                    f.name = raw.attrs.name;
                    f.floors = raw.attrs.floors;
                    if (f.floors == 0 && raw.attrs.height > 0)
                        f.floors = std::clamp(qRound(raw.attrs.height / 3.15), 1, 250);
                    append(result.buildings, std::move(ring), layer.extent, f);
                } else if (area < 0 && usable && haveOuter) {
                    result.buildings.back().feature.holes.push_back(
                        geographic(std::move(ring), layer.extent));
                }
                continue;
            }
            require(kind == 1 || kind == 2);
            if (kind == 1) {
                require(count == 1);
                if (!poly.empty()) {
                    require(!building && poly.size() >= 2);
                    line(poly, raw, layer);
                    poly.clear();
                }
            } else
                require(!poly.empty());
            for (quint32 k = 0; k < count; ++k) {
                require(++vertices <= 600000);
                px += zig(c.small());
                py += zig(c.small());
                require(std::abs(px) <= 1048576 && std::abs(py) <= 1048576);
                poly << QPointF(px, py);
            }
        }
        if (!poly.empty()) {
            require(!building && poly.size() >= 2);
            line(poly, raw, layer);
        }
    }
};
} // namespace
bool decode(QByteArrayView bytes, int x, int y, Shapes &result) {
    if (bytes.size() > maxBytes || x < 0 || x >= grid || y < 0 || y >= grid)
        return false;
    try {
        Cursor cursor{bytes};
        std::vector<Layer> layers;
        while (cursor.more()) {
            auto f = cursor.next();
            if (f.tag == 3 && f.wire == 2) {
                Layer layer;
                if (layer.parse(f.bytes)) {
                    require(layers.size() < 3);
                    layers.push_back(std::move(layer));
                }
            }
        }
        Decoder decoder{x, y, {}, 0, 0, {}, {}};
        for (bool names : {true, false})
            for (const auto &layer : layers) {
                if ((layer.name == "street_labels") != names)
                    continue;
                for (Bytes data : layer.features)
                    decoder.feature(layer.read(data), layer);
            }
        result = std::move(decoder.result);
        return true;
    } catch (const Invalid &) {
        return false;
    }
}
} // namespace citytile
