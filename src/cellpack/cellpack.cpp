#include "cellpack.hpp"

#include <QCache>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringList>
#include <QTemporaryDir>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <queue>
#include <stdexcept>

namespace cellpack {
namespace {

// Version 1 stores a 48-byte header, cell blocks and a sorted trailing directory.
// Fixed-width values are little-endian. The header stores directory offset and count,
// road and building counts, and a reserved zero. Entries store key, offset and length.
// A block starts with raw and compressed lengths. A zero compressed length selects
// raw bytes. Nonzero selects Qt's four-byte big-endian size followed by a zlib stream.
// Inside a block each record has an unsigned varint byte length. Signed varints
// zigzag-encode absolute first coordinates and subsequent coordinate deltas.
constexpr char magic[] = "WISLCEL1";
constexpr qint64 scale = 10000000;
constexpr qint64 minLon = -180 * scale;
constexpr qint64 maxLon = 200 * scale;
constexpr qint64 minLat = -90 * scale;
constexpr qint64 maxLat = 90 * scale;
constexpr qint64 firstCell = 200000;
constexpr int levels = 16;
constexpr int headerSize = 48;
constexpr int entrySize = 24;
constexpr int spoolHeaderSize = 12;
constexpr int blockHeaderSize = 8;
constexpr int blockBytes = 128 * 1024;
constexpr int maxRecordBytes = 16 * 1024 * 1024;
constexpr std::size_t refsPerBucket = 1000000;

[[noreturn]] void fail(const char *reason) {
    throw std::runtime_error(reason);
}

void write(QIODevice &file, QByteArrayView data) {
    if (file.write(data.data(), data.size()) != data.size())
        fail("Could not write cell pack");
}

void seek(QIODevice &file, qint64 offset) {
    if (offset < 0 || !file.seek(offset))
        fail("Could not seek in cell pack");
}

QByteArray read(QIODevice &file, qint64 length) {
    auto data = file.read(length);
    if (data.size() != length)
        fail("Truncated cell pack");
    return data;
}

template <class T> void put(QByteArray &bytes, T value) {
    char encoded[sizeof(T)];
    qToLittleEndian(value, encoded);
    bytes.append(encoded, sizeof(T));
}

struct Decoder {
    QByteArrayView remaining;

    template <class T> T get() {
        if (remaining.size() < static_cast<qsizetype>(sizeof(T)))
            fail("Truncated cell pack field");
        auto result = qFromLittleEndian<T>(remaining.data());
        remaining = remaining.sliced(sizeof(T));
        return result;
    }

    quint64 varint() {
        quint64 result = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            auto byte = get<quint8>();
            if (shift == 63 && byte > 1)
                fail("Invalid cell pack integer");
            result |= quint64(byte & 127) << shift;
            if (!(byte & 128))
                return result;
        }
        fail("Invalid cell pack integer");
    }

    QByteArrayView take(quint64 length) {
        if (length > quint64(remaining.size()))
            fail("Truncated cell pack record");
        auto result = remaining.first(qsizetype(length));
        remaining = remaining.sliced(qsizetype(length));
        return result;
    }
};

void putVar(QByteArray &bytes, quint64 value) {
    while (value >= 128) {
        bytes.append(char((value & 127) | 128));
        value >>= 7;
    }
    bytes.append(char(value));
}

void putSigned(QByteArray &bytes, qint64 value) {
    putVar(bytes, value < 0 ? (quint64(-(value + 1)) << 1) | 1 : quint64(value) << 1);
}

qint64 getSigned(Decoder &data) {
    auto value = data.varint();
    auto magnitude = qint64(value >> 1);
    return value & 1 ? -magnitude - 1 : magnitude;
}

struct Box {
    qint64 x0 = maxLon, y0 = maxLat, x1 = minLon, y1 = minLat;

    void extend(qint64 x, qint64 y) {
        x0 = std::min(x0, x);
        y0 = std::min(y0, y);
        x1 = std::max(x1, x);
        y1 = std::max(y1, y);
    }

    bool overlaps(const Box &other) const {
        return x0 <= other.x1 && other.x0 <= x1 && y0 <= other.y1 && other.y0 <= y1;
    }
};

qint64 quantize(double value, qint64 minimum, qint64 maximum) {
    if (!std::isfinite(value) || value < double(minimum) / scale || value > double(maximum) / scale)
        fail("Cell pack coordinate is outside its supported range");
    return std::llround(value * scale);
}

// Geometry is stored once, in the cell containing the top-left of its bounds.
// At the selected level its bounds can extend into at most one neighboring cell
// per axis, so queries include the preceding row and column.
quint64 cell(bool building, int level, qint64 x, qint64 y) {
    return (quint64(building) << 40) | (quint64(level) << 32) | (quint64(y) << 16) | quint64(x);
}

quint64 cellFor(Box box, bool building) {
    int level = 0;
    while ((firstCell << level) < std::max(box.x1 - box.x0, box.y1 - box.y0))
        ++level;
    auto span = firstCell << level;
    return cell(building, level, (box.x0 - minLon) / span, (box.y0 - minLat) / span);
}

void putRing(QByteArray &data, const QPolygonF &ring, bool closed, Box &box) {
    if (ring.size() < (closed ? 3 : 2) || ring.size() > maxRecordBytes / 2)
        fail("Invalid cell pack shape length");
    putVar(data, quint64(ring.size()));
    qint64 lastX = 0, lastY = 0;
    for (QPointF point : ring) {
        auto x = quantize(point.x(), minLon, maxLon);
        auto y = quantize(point.y(), minLat, maxLat);
        putSigned(data, x - lastX);
        putSigned(data, y - lastY);
        box.extend(x, y);
        lastX = x;
        lastY = y;
    }
}

qint64 nextCoord(qint64 previous, qint64 delta, qint64 low, qint64 high) {
    if (delta < low - previous || delta > high - previous)
        fail("Invalid cell pack coordinate");
    return previous + delta;
}

QPolygonF getRing(Decoder &data, bool closed, Box &box) {
    auto count = data.varint();
    if (count < (closed ? 3u : 2u) || count > quint64(data.remaining.size() / 2))
        fail("Invalid cell pack shape length");
    QPolygonF ring;
    ring.reserve(qsizetype(count));
    qint64 x = 0, y = 0;
    while (count--) {
        x = nextCoord(x, getSigned(data), minLon, maxLon);
        y = nextCoord(y, getSigned(data), minLat, maxLat);
        box.extend(x, y);
        ring.append(QPointF(double(x) / scale, double(y) / scale));
    }
    return ring;
}

void putString(QByteArray &data, QString const &value) {
    QByteArray text = value.toUtf8();
    putVar(data, quint64(text.size()));
    data.append(text);
}

QString getString(Decoder &data) {
    return QString::fromUtf8(data.take(data.varint()));
}

QByteArray encode(const Record &record, Box &box) {
    if (!std::isfinite(record.feature.width) || (!record.building && !record.feature.holes.empty()))
        fail("Invalid cell pack attributes");
    QByteArray data;
    putVar(data, record.id);
    putSigned(data, record.feature.floors);
    put(data, std::bit_cast<quint64>(record.feature.width));
    putString(data, record.feature.name);
    putString(data, record.feature.use);
    putRing(data, record.feature.points, record.building, box);
    putVar(data, record.feature.holes.size());
    for (const auto &hole : record.feature.holes)
        putRing(data, hole, true, box);
    if (data.size() > maxRecordBytes)
        fail("Cell pack record exceeds size limit");
    return data;
}

Record decode(QByteArrayView payload, bool building, Box &box) {
    Decoder data{payload};
    Record record{data.varint(), building, {}};
    auto floors = getSigned(data);
    if (floors < std::numeric_limits<int>::min() || floors > std::numeric_limits<int>::max())
        fail("Invalid cell pack floor count");
    record.feature.floors = int(floors);
    record.feature.width = std::bit_cast<double>(data.get<quint64>());
    if (!std::isfinite(record.feature.width))
        fail("Invalid cell pack width");
    record.feature.name = getString(data);
    record.feature.use = getString(data);
    record.feature.points = getRing(data, building, box);
    auto holes = data.varint();
    if ((!building && holes) || holes > quint64(data.remaining.size() / 7))
        fail("Invalid cell pack holes");
    while (holes--)
        record.feature.holes.push_back(getRing(data, true, box));
    if (!data.remaining.isEmpty())
        fail("Trailing cell pack record data");
    return record;
}

struct Entry {
    quint64 key;
    qint64 offset;
    qint64 length;
};

void putEntry(QIODevice &file, Entry entry) {
    QByteArray bytes;
    put(bytes, entry.key);
    put(bytes, entry.offset);
    put(bytes, entry.length);
    write(file, bytes);
}

Entry getEntry(QByteArrayView bytes) {
    Decoder data{bytes};
    return {data.get<quint64>(), data.get<qint64>(), data.get<qint64>()};
}

void writeBlock(QIODevice &output, QByteArray &raw) {
    if (raw.isEmpty())
        return;
    auto compressed = qCompress(raw, 3);
    const bool pack = !compressed.isEmpty() && compressed.size() < raw.size();
    QByteArray head;
    put(head, quint32(raw.size()));
    put(head, quint32(pack ? compressed.size() : 0));
    write(output, head);
    write(output, pack ? compressed : raw);
    raw.clear();
}

// The mixing is bijective, so recursively partitioning on further bits separates distinct cells.
quint64 mix(quint64 key) {
    key = (key ^ (key >> 30)) * 0xbf58476d1ce4e5b9ULL;
    key = (key ^ (key >> 27)) * 0x94d049bb133111ebULL;
    return key ^ (key >> 31);
}

struct Ref {
    quint64 key;
    qint64 offset;
    quint32 length;
};

Ref nextRef(QFile &file) {
    const auto head = read(file, spoolHeaderSize);
    Decoder data{head};
    const auto key = data.get<quint64>();
    const auto length = data.get<quint32>();
    if (!length || length > maxRecordBytes || length > file.size() - file.pos())
        fail("Invalid temporary cell pack record");
    return {key, file.pos(), length};
}

} // namespace

struct Writer::State {
    QSaveFile output;
    QTemporaryDir tmp;
    std::array<QByteArray, 256> pending;
    QStringList directories;
    std::array<qint64, 2> counts{};
    bool done = false;
    bool failed = false;

    explicit State(QString path) : output(path), tmp(QFileInfo(path).absolutePath() + "/.cellpack-XXXXXX") {
        if (!tmp.isValid() || !output.open(QIODevice::WriteOnly))
            fail("Could not create temporary cell pack");
        write(output, QByteArray(headerSize, '\0'));
    }

    QString spool(int bucket) const { return tmp.filePath(QStringLiteral("bucket-%1").arg(bucket)); }

    void flush(int bucket) {
        auto &bytes = pending[bucket];
        if (bytes.isEmpty())
            return;
        QFile file(spool(bucket));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
            fail("Could not create cell pack spool");
        write(file, bytes);
        if (!file.flush())
            fail("Could not flush cell pack spool");
        bytes.clear();
    }

    void add(const Record &record) {
        if (done || failed)
            fail("Cell pack writer is closed");
        Box box;
        auto payload = encode(record, box);
        const auto key = cellFor(box, record.building);
        const auto bucket = int(mix(key) & 255);
        try {
            auto &bytes = pending[bucket];
            put(bytes, key);
            put(bytes, quint32(payload.size()));
            bytes.append(payload);
            if (bytes.size() >= 64 * 1024)
                flush(bucket);
            ++counts[record.building];
        } catch (...) {
            failed = true;
            throw;
        }
    }

    void bucket(QString path, int shift) {
        QFile input(path);
        if (!input.exists())
            return;
        if (!input.open(QIODevice::ReadOnly))
            fail("Could not open cell pack spool");

        std::vector<Ref> refs;
        bool singleKey = true;
        while (!input.atEnd()) {
            auto ref = nextRef(input);
            if (!refs.empty() && ref.key != refs.front().key)
                singleKey = false;
            if (refs.size() < refsPerBucket)
                refs.push_back(ref);
            else if (!singleKey)
                break;
            seek(input, ref.offset + ref.length);
        }

        if (!input.atEnd()) {
            if (shift >= 64)
                fail("Could not partition cell pack spool");
            refs.clear();
            refs.shrink_to_fit();
            seek(input, 0);
            std::array<std::unique_ptr<QFile>, 16> split;
            while (!input.atEnd()) {
                auto ref = nextRef(input);
                const auto part = std::size_t((mix(ref.key) >> shift) & 15);
                auto &file = split[part];
                if (!file) {
                    file = std::make_unique<QFile>(path + QStringLiteral("-%1").arg(part));
                    if (!file->open(QIODevice::WriteOnly))
                        fail("Could not split cell pack spool");
                }
                seek(input, ref.offset - spoolHeaderSize);
                write(*file, read(input, spoolHeaderSize + ref.length));
            }
            input.close();
            if (!QFile::remove(path))
                fail("Could not retire temporary cell pack spool");
            QStringList children;
            for (auto &file : split) {
                if (!file)
                    continue;
                if (!file->flush())
                    fail("Could not flush cell pack spool");
                children.push_back(file->fileName());
                file.reset();
            }
            for (const auto &child : children)
                bucket(child, shift + 4);
            return;
        }

        QString dirPath = tmp.filePath(QStringLiteral("directory-%1").arg(directories.size()));
        QFile directory(dirPath);
        if (!directory.open(QIODevice::WriteOnly))
            fail("Could not create temporary cell directory");
        directories.push_back(dirPath);
        QByteArray raw;
        auto append = [&](const Ref &ref) {
            if (input.pos() != ref.offset)
                seek(input, ref.offset);
            putVar(raw, ref.length);
            raw.append(read(input, ref.length));
            if (raw.size() >= blockBytes)
                writeBlock(output, raw);
        };
        auto endCell = [&](quint64 key, qint64 begin) {
            writeBlock(output, raw);
            putEntry(directory, {key, begin, output.pos() - begin});
        };
        if (singleKey) {
            seek(input, 0);
            const auto begin = output.pos();
            while (!input.atEnd())
                append(nextRef(input));
            endCell(refs.front().key, begin);
        } else {
            std::stable_sort(refs.begin(), refs.end(),
                             [](const Ref &a, const Ref &b) { return a.key < b.key; });
            for (auto it = refs.cbegin(); it != refs.cend();) {
                const auto key = it->key;
                const auto begin = output.pos();
                do {
                    append(*it++);
                } while (it != refs.cend() && it->key == key);
                endCell(key, begin);
            }
        }
        if (!directory.flush())
            fail("Could not flush temporary cell directory");
        input.close();
        if (!QFile::remove(path))
            fail("Could not retire temporary cell pack spool");
    }

    void merge(const QStringList &paths, QIODevice &target) {
        struct Source {
            Entry entry;
            QFile *file;
        };
        auto byKey = [](const Source &a, const Source &b) { return a.entry.key > b.entry.key; };
        std::priority_queue<Source, std::vector<Source>, decltype(byKey)> heap(byKey);
        std::vector<std::unique_ptr<QFile>> opened;
        for (const auto &path : paths) {
            auto file = std::make_unique<QFile>(path);
            if (!file->open(QIODevice::ReadOnly))
                fail("Could not read temporary cell directory");
            heap.push({getEntry(read(*file, entrySize)), file.get()});
            opened.push_back(std::move(file));
        }
        quint64 previous = 0;
        bool first = true;
        while (!heap.empty()) {
            auto [entry, file] = heap.top();
            heap.pop();
            if (!first && entry.key <= previous)
                fail("Cell directory ordering error");
            first = false;
            previous = entry.key;
            putEntry(target, entry);
            if (!file->atEnd())
                heap.push({getEntry(read(*file, entrySize)), file});
        }
    }

    void finish(const std::function<void(int)> &report) {
        if (done || failed)
            fail("Cell pack writer is closed");
        failed = true;
        if (report)
            report(0);
        int lastPercent = 0;
        for (int i = 0; i < 256; ++i) {
            flush(i);
            bucket(spool(i), 8);
            const int percent = (i + 1) * 90 / 256;
            if (report && percent > lastPercent)
                report(percent);
            lastPercent = percent;
        }
        constexpr qsizetype mergeFanIn = 32;
        int pass = 0;
        while (directories.size() > mergeFanIn) {
            QStringList merged;
            for (qsizetype first = 0; first < directories.size(); first += mergeFanIn) {
                auto group = directories.mid(first, mergeFanIn);
                const auto path = tmp.filePath(QStringLiteral("merge-%1-%2").arg(pass).arg(first));
                QFile index(path);
                if (!index.open(QIODevice::WriteOnly))
                    fail("Could not create temporary cell directory merge");
                merge(group, index);
                if (!index.flush())
                    fail("Could not flush temporary cell directory merge");
                index.close();
                for (const auto &old : group) {
                    if (!QFile::remove(old))
                        fail("Could not retire temporary cell directory");
                }
                merged.push_back(path);
            }
            directories = std::move(merged);
            ++pass;
            if (report)
                report(91 + std::min(pass, 7));
        }
        const auto start = output.pos();
        merge(directories, output);
        QByteArray header(magic, 8);
        put(header, start);
        put(header, (output.pos() - start) / entrySize);
        put(header, counts[false]);
        put(header, counts[true]);
        put(header, qint64(0));
        seek(output, 0);
        write(output, header);
        if (report)
            report(100);
        if (!output.commit())
            fail("Could not publish cell pack");
        done = true;
    }
};

Writer::Writer(QString path) : state(std::make_unique<State>(std::move(path))) {}
Writer::~Writer() = default;
void Writer::add(const Record &record) {
    state->add(record);
}
void Writer::finish(std::function<void(int)> report) {
    state->finish(report);
}

struct Reader::State {
    QFile input;
    qint64 directoryOffset;
    qint64 directoryCount;
    std::array<qint64, 2> counts;
    const uchar *mapped = nullptr;
    QCache<qint64, QByteArray> blocks{16 * 1024 * 1024};

    explicit State(QString path) : input(std::move(path)) {
        if (!input.open(QIODevice::ReadOnly))
            fail("Could not open cell pack");
        const auto header = read(input, headerSize);
        if (QByteArrayView(header.constData(), 8) != QByteArrayView(magic, 8))
            fail("Unsupported cell pack version");
        Decoder data{QByteArrayView(header).sliced(8)};
        directoryOffset = data.get<qint64>();
        directoryCount = data.get<qint64>();
        counts[false] = data.get<qint64>();
        counts[true] = data.get<qint64>();
        if (directoryOffset < headerSize || directoryOffset > input.size() || directoryCount < 0 ||
            directoryCount > (input.size() - directoryOffset) / entrySize ||
            directoryCount * entrySize != input.size() - directoryOffset || counts[false] < 0 ||
            counts[true] < 0 || data.get<qint64>() != 0)
            fail("Invalid cell pack index");
        if (directoryCount)
            mapped = input.map(directoryOffset, directoryCount * entrySize);
    }

    Entry at(qint64 index) {
        if (mapped)
            return getEntry(
                QByteArrayView(reinterpret_cast<const char *>(mapped) + index * entrySize, entrySize));
        seek(input, directoryOffset + index * entrySize);
        return getEntry(read(input, entrySize));
    }

    qint64 lowerBound(quint64 key) {
        qint64 lo = 0, hi = directoryCount;
        while (lo < hi) {
            auto mid = lo + (hi - lo) / 2;
            if (at(mid).key < key)
                lo = mid + 1;
            else
                hi = mid;
        }
        return lo;
    }

    void load(Entry entry, Box window, bool buildings, std::vector<Record> &result) {
        if (entry.offset < headerSize || entry.offset >= directoryOffset || entry.length < blockHeaderSize ||
            entry.length > directoryOffset - entry.offset)
            fail("Invalid cell pack data range");
        auto pos = entry.offset;
        const auto end = pos + entry.length;
        while (pos < end) {
            if (end - pos < blockHeaderSize)
                fail("Truncated cell pack block");
            seek(input, pos);
            const auto head = read(input, blockHeaderSize);
            Decoder header{head};
            auto rawSize = header.get<quint32>();
            auto compressedSize = header.get<quint32>();
            auto readSize = compressedSize ? compressedSize : rawSize;
            if (!rawSize || rawSize > blockBytes + maxRecordBytes + 4 ||
                readSize > end - pos - blockHeaderSize || (compressedSize && compressedSize < 5))
                fail("Invalid cell pack block length");

            QByteArray raw;
            if (const auto *cached = blocks.object(pos)) {
                raw = *cached;
            } else {
                raw = read(input, readSize);
                if (compressedSize) {
                    if (qFromBigEndian<quint32>(raw.constData()) != rawSize)
                        fail("Invalid compressed cell pack block");
                    raw = qUncompress(raw);
                }
                if (raw.size() != rawSize)
                    fail("Corrupt cell pack block");
                if (raw.size() <= blocks.maxCost())
                    blocks.insert(pos, new QByteArray(raw), raw.size());
            }
            Decoder data{raw};
            while (!data.remaining.isEmpty()) {
                auto size = data.varint();
                if (!size || size > maxRecordBytes)
                    fail("Invalid cell pack record size");
                Box bounds;
                auto record = decode(data.take(size), buildings, bounds);
                if (cellFor(bounds, buildings) != entry.key)
                    fail("Cell pack record has incorrect index");
                if (bounds.overlaps(window))
                    result.push_back(std::move(record));
            }
            pos += blockHeaderSize + readSize;
        }
    }
};

Reader::Reader(QString path) : state(std::make_unique<State>(std::move(path))) {}
Reader::~Reader() = default;

std::vector<Record> Reader::query(QRectF window, bool buildings) {
    window = window.normalized();
    if (!std::isfinite(window.left()) || !std::isfinite(window.right()) || !std::isfinite(window.top()) ||
        !std::isfinite(window.bottom()))
        fail("Invalid cell pack query");
    if (window.right() < double(minLon) / scale || window.left() > double(maxLon) / scale ||
        window.bottom() < double(minLat) / scale || window.top() > double(maxLat) / scale ||
        !count(buildings))
        return {};
    auto limit = [](double coordinate, qint64 low, qint64 high) {
        return std::clamp(coordinate * scale, double(low), double(high));
    };
    Box box{qint64(std::ceil(limit(window.left(), minLon, maxLon) - 1e-5)),
            qint64(std::ceil(limit(window.top(), minLat, maxLat) - 1e-5)),
            qint64(std::floor(limit(window.right(), minLon, maxLon) + 1e-5)),
            qint64(std::floor(limit(window.bottom(), minLat, maxLat) + 1e-5))};
    if (box.x0 > box.x1 || box.y0 > box.y1)
        return {};
    std::vector<Record> result;
    for (int level = 0; level < levels; ++level) {
        const auto span = firstCell << level;
        const auto x0 = std::max<qint64>(0, (box.x0 - minLon) / span - 1);
        const auto x1 = (box.x1 - minLon) / span;
        const auto y0 = std::max<qint64>(0, (box.y0 - minLat) / span - 1);
        const auto y1 = (box.y1 - minLat) / span;
        for (auto y = y0; y <= y1; ++y) {
            const auto low = cell(buildings, level, x0, y);
            const auto high = cell(buildings, level, x1, y);
            for (auto i = state->lowerBound(low); i < state->directoryCount; ++i) {
                auto entry = state->at(i);
                if (entry.key > high)
                    break;
                if (entry.key < low)
                    fail("Unsorted cell pack directory");
                state->load(entry, box, buildings, result);
            }
        }
    }
    return result;
}

qint64 Reader::count(bool buildings) const {
    return state->counts[buildings];
}

} // namespace cellpack
