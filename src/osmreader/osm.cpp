#include "osm.hpp"

#include <QByteArrayView>
#include <QtEndian>
#include <algorithm>
#include <climits>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace osm {
namespace {
using Bytes = QByteArrayView;
using UInt = quint64;
using Int = qint64;
constexpr int maxHeader = 64 * 1024;
constexpr int maxBlock = 32 * 1024 * 1024;

[[noreturn]] void error(const char *reason) {
    throw std::runtime_error(std::string("OSM PBF: ") + reason);
}

Int delta(UInt v) {
    return Int(v >> 1) ^ -Int(v & 1);
}
Int add(Int a, Int b) {
    if ((b > 0 && a > std::numeric_limits<Int>::max() - b) ||
        (b < 0 && a < std::numeric_limits<Int>::min() - b))
        error("delta overflow");
    return a + b;
}

// Non-owning protobuf cursor. Each submessage is bounded by its parent.
struct Cursor {
    Bytes bytes;
    Bytes take(qsizetype n) {
        if (n > bytes.size())
            error("truncated field");
        auto data = bytes.first(n);
        bytes = bytes.sliced(n);
        return data;
    }
    UInt number() {
        UInt n = 0;
        for (unsigned shift = 0; shift <= 63; shift += 7) {
            if (bytes.empty())
                error("truncated varint");
            auto b = static_cast<unsigned char>(bytes.front());
            bytes = bytes.sliced(1);
            if (shift == 63 && b > 1)
                error("varint overflow");
            n |= UInt(b & 127) << shift;
            if (!(b & 128))
                return n;
        }
        error("invalid varint");
    }
};

struct Field {
    unsigned id, wire;
    Bytes data;
    UInt value;
    bool next(Cursor &c) {
        if (c.bytes.empty())
            return false;
        UInt key = c.number();
        if (key < 8 || key > UINT32_MAX)
            error("invalid field key");
        id = unsigned(key >> 3);
        wire = key & 7;
        switch (wire) {
        case 0: {
            auto start = c.bytes;
            value = c.number();
            data = start.first(start.size() - c.bytes.size());
            break;
        }
        case 1:
            data = c.take(8);
            break;
        case 2: {
            UInt len = c.number();
            if (len > UInt(c.bytes.size()))
                error("invalid field size");
            data = c.take(qsizetype(len));
            break;
        }
        case 5:
            data = c.take(4);
            break;
        default:
            error("unsupported wire type");
        }
        return true;
    }
    UInt integer() const {
        if (wire != 0)
            error("expected integer");
        return value;
    }
    Bytes message() const {
        if (wire != 2)
            error("expected message");
        return data;
    }
};

// The common packed case needs no allocation. Protobuf also allows repeated
// chunks and unpacked values in any combination.
struct Packed : Cursor {
    QByteArray joined;
    void append(const Field &f) {
        if (f.wire != 0 && f.wire != 2)
            error("expected packed numbers");
        if (bytes.empty()) {
            bytes = f.data;
        } else {
            if (joined.isEmpty())
                joined.append(bytes);
            joined.append(f.data);
            bytes = joined;
        }
    }
    bool more() const { return !bytes.empty(); }
    Int advance(Int previous) { return add(previous, delta(number())); }
};

struct Block {
    std::vector<Bytes> strings;
    Int granularity = 100, lonOffset = 0, latOffset = 0;
    Bytes string(UInt index) const {
        if (index >= strings.size())
            error("invalid string index");
        return strings[index];
    }
    qint32 coord(Int x, Int offset, int bound) const {
        if (granularity == 100 && !offset) {
            if (x < -bound || x > bound)
                error("coordinate out of range");
            return qint32(x);
        }
        if (granularity <= 0 || x > std::numeric_limits<Int>::max() / granularity ||
            x < std::numeric_limits<Int>::min() / granularity)
            error("coordinate overflow");
        Int n = add(x * granularity, offset);
        if (std::abs(double(n)) > bound * 100LL)
            error("coordinate out of range");
        return qint32((n + (n < 0 ? -50 : 50)) / 100);
    }
    Node node(Int id, Int lon, Int lat) const {
        return {id, coord(lon, lonOffset, 1800000000), coord(lat, latOffset, 900000000)};
    }
};

void dense(Cursor c, const Block &block, const Callbacks &cb) {
    Packed ids{}, lons{}, lats{};
    for (Field f; f.next(c);) {
        switch (f.id) {
        case 1:
            ids.append(f);
            break;
        case 8:
            lats.append(f);
            break;
        case 9:
            lons.append(f);
            break;
        }
    }
    Int id = 0, lon = 0, lat = 0;
    while (ids.more()) {
        id = ids.advance(id);
        lon = lons.advance(lon);
        lat = lats.advance(lat);
        cb.node(block.node(id, lon, lat));
    }
    if (lons.more() || lats.more())
        error("dense coordinate count mismatch");
}

void single(Cursor c, const Block &block, const Callbacks &cb) {
    Int id = 0, lat = 0, lon = 0;
    unsigned seen = 0;
    for (Field f; f.next(c);) {
        switch (f.id) {
        case 1:
            id = delta(f.integer());
            seen |= 1;
            break;
        case 8:
            lat = delta(f.integer());
            seen |= 2;
            break;
        case 9:
            lon = delta(f.integer());
            seen |= 4;
            break;
        }
    }
    if (seen != 7)
        error("incomplete node");
    cb.node(block.node(id, lon, lat));
}

double positive(Bytes value, bool metres) {
    auto number = value.trimmed();
    if (metres && number.endsWith('m'))
        number = number.chopped(1).trimmed();
    bool ok;
    auto d = number.toDouble(&ok);
    return ok && std::isfinite(d) && d > 0 ? d : 0;
}

void parseObject(Cursor c, const Block &block, const Callbacks &cb, Way &way, Relation &relation,
                 bool isRelation) {
    Packed keys{}, values{}, refs{}, ids{}, types{};
    Int id = 0;
    bool hasId = false;
    for (Field f; f.next(c);) {
        switch (f.id) {
        case 1:
            id = Int(f.integer());
            hasId = true;
            break;
        case 2:
            keys.append(f);
            break;
        case 3:
            values.append(f);
            break;
        case 8:
            refs.append(f);
            break; // roles for relations, node IDs for ways
        case 9:
            if (isRelation)
                ids.append(f);
            break;
        case 10:
            if (isRelation)
                types.append(f);
            break;
        }
    }
    if (!hasId)
        error("missing object ID");
    Bytes name, building, highway, railway, ref;
    bool area = false, multipolygon = false, plain = true;
    double levels = 0, height = 0, width = 0;
    while (keys.more()) {
        auto k = block.string(keys.number()), v = block.string(values.number());
        if (isRelation && k != "type" && k != "name" && k != "building:levels" && k != "height" &&
            k != "source" && k != "note" && k != "fixme")
            plain = false;
        if (k == "building")
            building = v;
        else if (k == "name")
            name = v;
        else if (k == "highway")
            highway = v;
        else if (k == "railway")
            railway = v;
        else if (k == "ref")
            ref = v;
        else if (k == "area")
            area = v == "yes" || v == "true" || v == "1";
        else if (k == "type")
            multipolygon = v == "multipolygon";
        else if (k == "building:levels")
            levels = positive(v, false);
        else if (k == "height")
            height = positive(v, true);
        else if (k == "width")
            width = positive(v, true);
    }
    if (values.more())
        error("unpaired tag values");
    if (isRelation && !multipolygon)
        return;
    if (!levels)
        levels = height / 3.0;
    int floors = levels > 0 && levels <= INT_MAX ? std::max(1, int(std::round(levels))) : 0;
    Int previous = 0;
    if (!isRelation) {
        way.id = id;
        way.nodes.clear();
        way.building = QString::fromUtf8(building);
        way.highway = QString::fromUtf8(highway);
        way.railway = QString::fromUtf8(railway);
        way.name = QString::fromUtf8(name);
        way.ref = QString::fromUtf8(ref);
        way.floors = floors;
        way.width = width;
        way.area = area;
        while (refs.more()) {
            previous = refs.advance(previous);
            way.nodes.push_back(previous);
        }
        cb.way(way);
    } else {
        relation.id = id;
        relation.members.clear();
        relation.building = QString::fromUtf8(building);
        relation.name = QString::fromUtf8(name);
        relation.floors = floors;
        relation.plain = plain;
        while (ids.more()) {
            previous = ids.advance(previous);
            auto role = block.string(refs.number());
            auto type = types.number();
            if (type > 2)
                error("invalid member type");
            if (type == 1 && (role.empty() || role == "outer" || role == "inner"))
                relation.members.push_back({previous, role == "inner"});
        }
        if (refs.more() || types.more())
            error("relation member count mismatch");
        cb.relation(relation);
    }
}

void primitive(Cursor c, const Callbacks &cb, Int offset) {
    Block b;
    Bytes table;
    std::vector<Bytes> groups;
    for (Field f; f.next(c);) {
        switch (f.id) {
        case 1:
            table = f.message();
            break;
        case 2:
            groups.push_back(f.message());
            break;
        case 17:
            if (!f.integer() || f.integer() > INT_MAX)
                error("invalid granularity");
            b.granularity = Int(f.integer());
            break;
        case 19:
            b.latOffset = Int(f.integer());
            break;
        case 20:
            b.lonOffset = Int(f.integer());
            break;
        }
    }
    if (table.empty())
        error("missing string table");
    Way way;
    Relation relation;
    bool announced = false, announcedWay = false;
    for (auto bytes : groups) {
        Cursor group{bytes};
        for (Field f; f.next(group);) {
            if (f.id == 1 && cb.node)
                single({f.message()}, b, cb);
            if (f.id == 2 && cb.node)
                dense({f.message()}, b, cb);
            if (f.id == 3 && !announcedWay && cb.wayBlock) {
                cb.wayBlock(offset);
                announcedWay = true;
            }
            if (f.id == 4 && !announced && cb.relationBlock) {
                cb.relationBlock(offset);
                announced = true;
            }
            if ((f.id == 3 && cb.way) || (f.id == 4 && cb.relation)) {
                if (b.strings.empty()) {
                    Cursor strings{table};
                    for (Field s; s.next(strings);)
                        if (s.id == 1)
                            b.strings.push_back(s.message());
                    if (b.strings.empty() || !b.strings.front().empty())
                        error("invalid string table");
                }
                parseObject({f.message()}, b, cb, way, relation, f.id == 4);
            }
        }
    }
}

void header(Cursor c) {
    bool schema = false;
    for (Field f; f.next(c);) {
        if (f.id != 4)
            continue;
        auto feature = f.message();
        if (feature == "OsmSchema-V0.6")
            schema = true;
        else if (feature != "DenseNodes" && feature != "LocationsOnWays")
            error("unsupported required header feature");
    }
    if (!schema)
        error("missing OsmSchema-V0.6");
}

Bytes decompress(QByteArray &blob, QByteArray &output) {
    Cursor c{blob};
    Bytes raw, zlib;
    UInt size = 0;
    for (Field f; f.next(c);) {
        switch (f.id) {
        case 1:
            raw = f.message();
            break;
        case 2:
            size = f.integer();
            break;
        case 3:
            zlib = f.message();
            break;
        case 4:
        case 5:
        case 6:
        case 7:
            error("unsupported compression");
        }
    }
    if (size >= maxBlock)
        error("block size limit exceeded");
    if (!raw.isNull()) {
        if (!zlib.isNull() || UInt(raw.size()) >= maxBlock || (size && UInt(raw.size()) != size))
            error("invalid raw blob");
        return raw;
    }
    if (!size || zlib.empty())
        error("missing blob data or size");
    // The protobuf size can follow the zlib field, so spare prefix space
    // is not guaranteed. Reuse the consumed header when possible.
    auto start = zlib.data() - blob.constData();
    if (start >= 4) {
        char *data = blob.data() + start - 4;
        qToBigEndian(quint32(size), data);
        output = qUncompress(reinterpret_cast<const uchar *>(data), int(zlib.size() + 4));
    } else {
        QByteArray compressed(4, Qt::Uninitialized);
        qToBigEndian(quint32(size), compressed.data());
        compressed.append(zlib);
        output = qUncompress(compressed);
    }
    if (UInt(output.size()) != size)
        error("invalid zlib payload");
    return output;
}

bool exact(QIODevice &input, char *out, qint64 length, bool allowEnd = false) {
    while (length > 0) {
        auto n = input.read(out, length);
        if (n < 0)
            error("read failed");
        if (!n) {
            if (allowEnd && input.atEnd())
                return false;
            error("unexpected end of file");
        }
        allowEnd = false;
        out += n;
        length -= n;
    }
    return true;
}

bool nextBlock(QIODevice &input, const Callbacks &cb, Int &offset, bool first) {
    char prefix[4];
    if (!exact(input, prefix, 4, !first))
        return false;
    auto length = qFromBigEndian<quint32>(prefix);
    if (!length || length >= maxHeader)
        error("invalid blob header size");
    QByteArray metadata(length, Qt::Uninitialized);
    exact(input, metadata.data(), length);
    Cursor c{metadata};
    Bytes type;
    UInt size = 0;
    for (Field f; f.next(c);) {
        if (f.id == 1)
            type = f.message();
        if (f.id == 3)
            size = f.integer();
    }
    if (type != (first ? "OSMHeader" : "OSMData"))
        error("unexpected block type");
    if (!size || size > maxBlock + maxHeader)
        error("invalid blob size");
    QByteArray blob(qsizetype(size), Qt::Uninitialized), output;
    exact(input, blob.data(), Int(size));
    auto data = decompress(blob, output);
    if (first)
        header({data});
    else
        primitive({data}, cb, offset);
    offset = add(offset, Int(size) + length + 4);
    if (cb.progress)
        cb.progress(offset);
    return true;
}
} // namespace

void read(QIODevice &input, const Callbacks &cb) {
    Int offset = input.isSequential() ? 0 : input.pos();
    nextBlock(input, cb, offset, true);
    while (nextBlock(input, cb, offset, false)) {
    }
}

void readBlocks(QIODevice &input, const std::vector<qint64> &offsets, const Callbacks &cb) {
    if (input.isSequential())
        error("readBlocks requires seekable input");
    for (auto offset : offsets) {
        if (offset < 0 || !input.seek(offset) || !nextBlock(input, cb, offset, false))
            error("invalid block offset");
    }
}
} // namespace osm
