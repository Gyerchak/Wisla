#include "cellpack.hpp"

#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>

#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace {

void require(bool condition, const char *description) {
    if (!condition)
        throw std::runtime_error(description);
}

template <class Test> void rejects(Test test, const char *description) {
    try {
        test();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error(description);
}

cellpack::Record segment(quint64 id, QPointF a, QPointF b) {
    return {id, false, {{a, b}, 0, 3.125, QStringLiteral("Droga"), QStringLiteral("residential"), {}}};
}

} // namespace

int main(int argc, char **argv) {
    try {
        require(argc == 2 || argc == 3, "Pass a scratch folder and optionally --stress");
        const auto root = QString::fromLocal8Bit(argv[1]);
        QTemporaryDir tmp(root + QStringLiteral("/cellpack-test-XXXXXX"));
        require(tmp.isValid(), "Could not create test folder");
        const auto path = tmp.filePath(QStringLiteral("test.cells"));
        const auto id = std::numeric_limits<quint64>::max();
        const cellpack::Record building{
            id,
            true,
            {{{19.9912345, 50.0076543}, {20.002, 50.008}, {20.0005, 50.019}, {19.9912345, 50.0076543}},
             4,
             17.625,
             QStringLiteral("Żółć"),
             QStringLiteral("house"),
             {{{19.999, 50.01}, {20.0001, 50.011}, {19.9999, 50.012}, {19.999, 50.01}}}}};
        {
            cellpack::Writer writer(path);
            writer.add(segment(7, {180.001, 61.001}, {191.005382, 61.002}));
            writer.add(building);
            writer.add(segment(9, {19.992, 49.999}, {20.011, 50.002}));
            writer.add(segment(10, {19.002, 50.000}, {19.002, 50.001}));
            writer.add(segment(11, {19.001, 50.001}, {19.002, 50.001}));
            rejects([&] { writer.add(segment(1, {std::numeric_limits<double>::quiet_NaN(), 50}, {19, 50})); },
                    "Accepted NaN");
            require(!QFile::exists(path), "Published before finish");
            writer.finish();
        }
        {
            cellpack::Reader reader(path);
            require(reader.count(true) == 1 && reader.count(false) == 4, "Incorrect counts");
            auto houses = reader.query(QRectF(20.0, 50.01, .005, .005), true);
            require(houses.size() == 1 && houses.front().id == id, "Building across cell edge missing");
            const auto &geo = houses.front().feature;
            require(geo.points == building.feature.points && geo.holes == building.feature.holes &&
                        geo.width == 17.625 && geo.floors == 4 && geo.name == building.feature.name &&
                        geo.use == building.feature.use,
                    "Building attributes failed round trip");
            auto streets = reader.query(QRectF(20.003, 50.001, .01, .01), false);
            require(streets.size() == 1 && streets.front().id == 9, "Road across cell edge missing");
            require(reader.query(QRectF(160, 59, .01, .01), false).empty(), "Returned a distant road");
            const auto east = reader.query(QRectF(191, 61, .1, .1), false);
            require(east.size() == 1 && east.front().id == 7, "Lost east longitude or long road");
            require(reader.query(QRectF(19.002, 50.001, 0, 0), false).size() == 2,
                    "Lost degenerate road envelope");
            require(reader.query(QRectF(20.01, 50.01, -.02, -.02), false).size() == 1,
                    "Negative query dimensions");
        }
        {
            cellpack::Writer abandoned(path);
            abandoned.add(segment(22, {19, 50}, {20, 50}));
        }
        require(cellpack::Reader(path).count(false) == 4, "Abandoned writer replaced pack");
        {
            cellpack::Writer cancelled(path);
            cancelled.add(segment(23, {19, 50}, {20, 50}));
            int latest = -1;
            rejects(
                [&] {
                    cancelled.finish([&](int percent) {
                        require(percent >= 0 && percent <= 100 && percent >= latest, "Invalid progress");
                        latest = percent;
                        if (percent == 100)
                            throw std::runtime_error("Cancelled");
                    });
                },
                "Callback cancellation ignored");
            require(latest == 100, "Progress did not reach 100");
        }
        require(cellpack::Reader(path).count(false) == 4, "Cancelled writer replaced pack");

        QFile bad(path);
        require(bad.open(QIODevice::ReadWrite) && bad.resize(bad.size() - 1), "Could not truncate test pack");
        bad.close();
        rejects([&] { cellpack::Reader corrupt(path); }, "Accepted truncated directory");
        {
            cellpack::Writer writer(path);
            writer.add(segment(12, {19, 50}, {20, 50}));
            writer.finish();
        }
        require(bad.open(QIODevice::ReadWrite) && bad.seek(48), "Could not corrupt test block");
        char corruptLength[4];
        qToLittleEndian(quint32(0xffffffff), corruptLength);
        require(bad.write(corruptLength, sizeof(corruptLength)) == sizeof(corruptLength),
                "Could not corrupt block");
        bad.close();
        rejects([&] { cellpack::Reader(path).query(QRectF(18.9, 49, 2, 2), false); },
                "Accepted corrupt block");

        {
            cellpack::Writer empty(path);
            empty.finish();
        }
        require(cellpack::Reader(path).query(QRectF(10, 40, 5, 5), false).empty(),
                "Empty pack should be readable");

        if (argc == 3) {
            {
                cellpack::Writer writer(path);
                for (int repeat = 0; repeat < 10; ++repeat)
                    for (int y = 0; y < 300; ++y)
                        for (int x = 0; x < 300; ++x) {
                            double lon = 14 + x * .015 + repeat * .0002;
                            double lat = 49 + y * .012;
                            writer.add(segment(quint64((repeat * 300 + y) * 300 + x), {lon, lat},
                                               {lon + .0001, lat + .0001}));
                        }
                writer.finish();
            }
            cellpack::Reader reader(path);
            require(reader.count(false) == 900000, "Stress pack count mismatch");
            require(reader.query(QRectF(13.9999, 48.9999, .004, .004), false).size() == 10,
                    "Stress pack query lost records");
            std::printf("900000 shapes, %lld bytes\n", static_cast<long long>(QFile(path).size()));
            const auto densePath = tmp.filePath(QStringLiteral("dense.cells"));
            {
                cellpack::Writer writer(densePath);
                // Both cells hash to the same primary spool and force a secondary partition.
                for (quint64 i = 0; i < 1000010; ++i) {
                    const double lon = i % 2 ? 14.001 : 15.081;
                    const double lat = i >= 1000000 ? 49.015 : 49.001;
                    writer.add(segment(i, {lon, lat}, {lon + .0002, lat + .0002}));
                }
                writer.finish();
            }
            cellpack::Reader dense(densePath);
            require(dense.count(false) == 1000010, "Partitioned pack count mismatch");
            require(dense.query(QRectF(15.0809, 49.0149, .004, .004), false).size() == 5,
                    "Partitioned pack query lost records");
        }
        std::puts("Cell pack checks passed");
        return 0;
    } catch (const std::exception &error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
