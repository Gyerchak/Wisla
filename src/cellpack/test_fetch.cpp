#include "fetch.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <cstdio>
#include <stdexcept>

namespace {

void require(bool check, const char *why) {
    if (!check)
        throw std::runtime_error(why);
}

template <class Test> void rejects(Test test, const char *why) {
    try {
        test();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error(why);
}

QByteArray bytes(const QString &path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Could not read test data");
    return file.readAll();
}

void put(const QString &path, QByteArrayView data) {
    QFile file(path);
    require(file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
                file.write(data.data(), data.size()) == data.size(),
            "Could not write test file");
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        const auto args = app.arguments();
        require(args.size() == 2 || args.size() == 4, "Pass scratch folder [Monaco catalog JSON and PBF]");
        QTemporaryDir tmp(args[1] + QStringLiteral("/map-fetch-test-XXXXXX"));
        require(tmp.isValid(), "Could not create test folder");
        const auto packUrl =
            QStringLiteral("https://github.com/Gyerchak/Wisla/releases/download/v0.5.0/test.wcity");
        const auto pack = tmp.filePath(QStringLiteral("test.wcity"));
        const QByteArray example("Synthetic fixture, verified without network.\n");
        const auto sha256 = QCryptographicHash::hash(example, QCryptographicHash::Sha256).toHex();
        put(pack, example);
        cellpack::retrievePack(packUrl, example.size(), sha256, pack, {});
        require(bytes(pack) == example, "Cached map pack was not reused");
        rejects([&] { cellpack::retrievePack(packUrl, example.size(), QByteArray(64, 'G'), pack, {}); },
                "Accepted an invalid SHA-256");
        rejects(
            [&] {
                cellpack::retrievePack(packUrl + QStringLiteral("?probe=1"), example.size(), sha256, pack,
                                       {});
            },
            "Accepted a prepared pack URL with query");
        rejects(
            [&] {
                auto bad = packUrl;
                bad.replace(QStringLiteral("Gyerchak"), QStringLiteral("Other"));
                cellpack::retrievePack(bad, example.size(), sha256, pack, {});
            },
            "Accepted a different GitHub repository");

        if (args.size() == 4) {
            const auto catalog = QJsonDocument::fromJson(bytes(args[2])).object();
            const auto size = catalog.value(QStringLiteral("bytes")).toInteger();
            const cellpack::Download dated{catalog.value(QStringLiteral("dated")).toString(), size,
                                           catalog.value(QStringLiteral("md5")).toString().toLatin1()};
            const cellpack::Download latest{catalog.value(QStringLiteral("url")).toString(), size, {}};
            const auto expected = bytes(args[3]);
            require(expected.size() == size &&
                        QCryptographicHash::hash(expected, QCryptographicHash::Md5).toHex() == dated.md5,
                    "Local Monaco reference does not match the catalog");
            const auto destination = tmp.filePath(QStringLiteral("monaco.osm.pbf"));
            bool cancelled = false;
            rejects(
                [&] {
                    cellpack::retrieve(dated, latest, destination, [&](const QString &, int progress) {
                        if (progress >= 50 && progress < 900) {
                            cancelled = true;
                            throw std::runtime_error("Cancelled");
                        }
                    });
                },
                "Cancellation was ignored");
            const auto staged = destination + QStringLiteral(".dated.part");
            require(cancelled && !QFile::exists(destination) && QFile(staged).size() > 0 &&
                        QFile(staged).size() < size && bytes(staged) == expected.left(QFile(staged).size()),
                    "Cancellation lost or published partial Monaco data");

            bool resumed = false;
            cellpack::retrieve(dated, latest, destination, [&](const QString &phase, int percent) {
                if (phase.contains(QStringLiteral("Resuming")) && percent == 0)
                    resumed = true;
            });
            require(resumed && bytes(destination) == expected && !QFile::exists(staged),
                    "Could not resume Monaco to the original bytes");

            bool reused = false;
            cellpack::retrieve(dated, latest, destination, [&](const QString &phase, int percent) {
                if (phase.contains(QStringLiteral("Using verified")) && percent == 1000)
                    reused = true;
            });
            require(reused, "Verified Monaco download was not reused");

            auto missing = dated;
            missing.url.replace(QRegularExpression(QStringLiteral("-[0-9]{6}\\.osm\\.pbf$")),
                                QStringLiteral("-990101.osm.pbf"));
            bool fallback = false;
            const auto alternate = tmp.filePath(QStringLiteral("latest.osm.pbf"));
            cellpack::retrieve(missing, latest, alternate, [&](const QString &phase, int) {
                fallback |= phase.contains(QStringLiteral("latest Geofabrik"));
            });
            require(fallback && QFile(alternate).size() > 0 && QFile(alternate).size() <= size + size / 5,
                    "Missing dated Monaco download did not use latest");
        }
        std::puts("Map download checks passed");
        return 0;
    } catch (const std::exception &error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
