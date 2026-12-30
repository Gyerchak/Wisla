#include "fetch.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <exception>
#include <filesystem>
#include <limits>
#include <memory>
#include <stdexcept>

namespace cellpack {
namespace {

const QString official = QStringLiteral("download.geofabrik.de");
const QString mirror = QStringLiteral("ftp.gwdg.de");
const QString mirrorPath = QStringLiteral("/pub/misc/openstreetmap/download.geofabrik.de/");
const QString github = QStringLiteral("github.com");
const QString releaseAssets = QStringLiteral("release-assets.githubusercontent.com");
constexpr qint64 chunkSize = 128 * 1024;
constexpr qint64 sidecarLimit = 4096;
using Progress = std::function<void(QString, int)>;

[[noreturn]] void error(QString message) {
    throw std::runtime_error(message.toStdString());
}

void notify(const Progress &progress, QString message, int perMille) {
    if (progress)
        progress(std::move(message), perMille);
}

bool canonicalPath(const QUrl &url) {
    const auto path = url.path();
    if (!path.startsWith('/') || path.contains(QStringLiteral("//")))
        return false;
    for (const auto &part : path.split('/', Qt::SkipEmptyParts)) {
        if (part == QStringLiteral(".") || part == QStringLiteral("..") || part.contains('\\'))
            return false;
    }
    return true;
}

bool secure(const QUrl &url, bool allowQuery = false) {
    return url.isValid() && url.scheme() == QStringLiteral("https") && url.port(443) == 443 &&
           !url.authority().contains('@') && !url.hasFragment() && (allowQuery || !url.hasQuery()) &&
           canonicalPath(url);
}

QUrl catalogUrl(const QString &url) {
    const QUrl result(url, QUrl::StrictMode);
    if (!secure(result) || result.host() != official || !result.path().endsWith(QStringLiteral(".osm.pbf")))
        error(QStringLiteral("Invalid Geofabrik download URL"));
    return result;
}

bool hashValid(QByteArrayView hash, qsizetype digits = 32) {
    return hash.size() == digits && std::all_of(hash.begin(), hash.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

void write(QIODevice &file, QByteArrayView data) {
    if (file.write(data.data(), data.size()) != data.size())
        error(QStringLiteral("Could not write OpenStreetMap download"));
}

int request(QNetworkAccessManager &network, QUrl url, qint64 resume,
            const std::function<void(QNetworkReply &)> &headers,
            const std::function<void(QByteArrayView)> &consume, const std::function<void()> &heartbeat) {
    const bool pack = url.host() == github;
    for (int hop = 0; hop <= 5; ++hop) {
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setTransferTimeout(30000);
        req.setRawHeader("User-Agent", "Wisla atlas/1.0");
        req.setRawHeader("Accept-Encoding", "identity");
        if (resume)
            req.setRawHeader("Range", QByteArray("bytes=") + QByteArray::number(resume) + '-');
        std::unique_ptr<QNetworkReply> reply(network.get(req));
        reply->setReadBufferSize(chunkSize);
        QEventLoop loop;
        std::exception_ptr failure;
        int status = 0;
        bool started = false;
        auto update = [&] {
            if (failure)
                return;
            try {
                status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if (status != 200 && status != 206) {
                    while (reply->bytesAvailable() && !reply->read(chunkSize).isEmpty()) {
                    }
                    return;
                }
                if (!started) {
                    const auto encoding = reply->rawHeader("Content-Encoding").trimmed().toLower();
                    if (!encoding.isEmpty() && encoding != "identity")
                        error(QStringLiteral("Unexpected compression in download response"));
                    headers(*reply);
                    started = true;
                }
                while (reply->bytesAvailable()) {
                    auto data = reply->read(chunkSize);
                    if (data.isEmpty())
                        break;
                    consume(data);
                }
            } catch (...) {
                failure = std::current_exception();
                reply->abort();
            }
        };
        QTimer timer;
        timer.setInterval(250);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
            if (failure)
                return;
            try {
                heartbeat();
            } catch (...) {
                failure = std::current_exception();
                reply->abort();
            }
        });
        timer.start();
        QObject::connect(reply.get(), &QNetworkReply::readyRead, &loop, update);
        QObject::connect(reply.get(), &QNetworkReply::finished, &loop, [&] {
            update();
            loop.quit();
        });
        if (!reply->isFinished())
            loop.exec();
        else
            update();
        if (failure)
            std::rethrow_exception(failure);
        const auto location = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            const auto next = url.resolved(location);
            const bool allowed = pack ? next.host() == releaseAssets && secure(next, true)
                                      : secure(next) && (next.host() == official ||
                                                         (url.host() == official && next.host() == mirror &&
                                                          next.path().startsWith(mirrorPath)));
            if (location.isEmpty() || !allowed)
                error(QStringLiteral("Rejected download redirect"));
            url = next;
            continue;
        }
        if (status != 404 && status != 410 && status != 416 && reply->error() != QNetworkReply::NoError)
            error(reply->errorString());
        if (status != 200 && status != 206 && status != 404 && status != 410 && status != 416)
            error(QStringLiteral("Download server replied with HTTP %1").arg(status));
        return status;
    }
    error(QStringLiteral("Too many Geofabrik download redirects"));
}

qint64 unsignedValue(QByteArrayView bytes) {
    if (bytes.isEmpty() ||
        !std::all_of(bytes.begin(), bytes.end(), [](char c) { return c >= '0' && c <= '9'; }))
        error(QStringLiteral("Invalid download response size"));
    bool parsed = false;
    const auto size = bytes.toByteArray().toLongLong(&parsed);
    if (!parsed)
        error(QStringLiteral("Invalid download response size"));
    return size;
}

qint64 responseSize(QNetworkReply &reply, qint64 offset, qint64 exact, qint64 maximum) {
    const auto status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    qint64 size = -1;
    const auto lengthHeader = reply.rawHeader("Content-Length");
    if (status == 206) {
        static const QRegularExpression contentRange(QStringLiteral("^bytes ([0-9]+)-([0-9]+)/([0-9]+)$"));
        const auto range = contentRange.match(QString::fromLatin1(reply.rawHeader("Content-Range")));
        if (!range.hasMatch() || !offset)
            error(QStringLiteral("Unexpected download Content-Range"));
        auto number = [&](int field) { return unsignedValue(range.captured(field).toLatin1()); };
        const auto begin = number(1);
        const auto end = number(2);
        size = number(3);
        if (size <= offset || begin != offset || end != size - 1 ||
            (!lengthHeader.isEmpty() && unsignedValue(lengthHeader) != size - begin))
            error(QStringLiteral("Download server did not resume at the requested byte"));
    } else {
        if (reply.hasRawHeader("Content-Range"))
            error(QStringLiteral("Unexpected download Content-Range"));
        if (!lengthHeader.isEmpty())
            size = unsignedValue(lengthHeader);
    }
    if (!size || size > maximum || (exact && size > 0 && exact != size))
        error(QStringLiteral("Downloaded file size does not match the catalog"));
    return size;
}

bool matchingFile(const QString &path, QByteArrayView digest, QCryptographicHash::Algorithm algorithm,
                  qint64 exact, qint64 maximum, const Progress &progress) {
    QFile file(path);
    if (!file.exists() || file.size() <= 0 || file.size() > maximum || (exact && file.size() != exact))
        return false;
    if (!file.open(QIODevice::ReadOnly))
        error(QStringLiteral("Could not verify local OpenStreetMap download"));

    const auto size = file.size();
    QCryptographicHash hash(algorithm);
    int last = -1;
    while (!file.atEnd()) {
        auto bytes = file.read(chunkSize);
        if (bytes.isEmpty())
            error(QStringLiteral("Could not read local OpenStreetMap download"));
        hash.addData(bytes);
        const int percent = 900 + int(double(file.pos()) / double(size) * 90);
        if (percent > last) {
            notify(progress, QStringLiteral("Verifying map data"), percent);
            last = percent;
        }
    }
    return file.pos() == size && hash.result().toHex() == digest;
}

void removeStaging(const QString &path) {
    if (QFile::exists(path) && !QFile::remove(path))
        error(QStringLiteral("Could not remove stale OpenStreetMap download staging"));
}

void saveMarker(QString path, QByteArrayView identity) {
    QSaveFile marker(std::move(path));
    if (!marker.open(QIODevice::WriteOnly))
        error(QStringLiteral("Could not stage OpenStreetMap download identity"));
    write(marker, identity);
    if (!marker.commit())
        error(QStringLiteral("Could not save OpenStreetMap download identity"));
}

bool missing(int status) {
    return status == 404 || status == 410;
}

QByteArray latestHash(QNetworkAccessManager &network, QUrl url, const Progress &progress) {
    const QString name = url.fileName();
    url.setPath(url.path() + QStringLiteral(".md5"));
    QByteArray bytes;
    const auto response = request(
        network, url, 0, [&](QNetworkReply &reply) { responseSize(reply, 0, 0, sidecarLimit); },
        [&](QByteArrayView data) {
            if (bytes.size() + data.size() > sidecarLimit)
                error(QStringLiteral("Geofabrik checksum response exceeds size limit"));
            bytes.append(data);
        },
        [&] { notify(progress, QStringLiteral("Checking the latest Geofabrik snapshot"), 0); });
    if (response != 200)
        error(QStringLiteral("Geofabrik checksum is unavailable"));
    bytes = bytes.trimmed();
    auto hash = bytes.left(32);
    auto filename = bytes.mid(32).trimmed();
    if (filename.startsWith('*'))
        filename.remove(0, 1);
    if (!hashValid(hash) ||
        (bytes.size() > 32 && ((bytes[32] != ' ' && bytes[32] != '\t') || filename != name.toUtf8())))
        error(QStringLiteral("Invalid Geofabrik checksum response"));
    return hash;
}

std::filesystem::path nativePath(const QString &path) {
#ifdef Q_OS_WIN
    return path.toStdWString();
#else
    return QFile::encodeName(path).toStdString();
#endif
}

void publish(const QString &staged, const QString &destination, const Progress &progress) {
    notify(progress, QStringLiteral("Map data verified"), 1000);
    // Staging is a sibling of the destination. Use a single native rename, with no copy fallback.
    std::error_code result;
    std::filesystem::rename(nativePath(staged), nativePath(destination), result);
    if (result)
        error(QStringLiteral("Could not publish verified map data: %1")
                  .arg(QString::fromStdString(result.message())));
}

bool transfer(QNetworkAccessManager &network, const QUrl &url, QByteArrayView digest,
              QCryptographicHash::Algorithm algorithm, qint64 exact, qint64 maximum,
              const QString &destination, const QString &suffix, const Progress &progress) {
    if (matchingFile(destination, digest, algorithm, exact, maximum, progress)) {
        notify(progress, QStringLiteral("Using verified map data"), 1000);
        return true;
    }
    const auto staged = destination + suffix;
    const auto marker = staged + QStringLiteral(".identity");
    const auto identity = url.toEncoded() + '\n' + digest.toByteArray() + '\n' + QByteArray::number(exact) +
                          '\n' + QByteArray::number(maximum) + '\n';
    QFile previous(marker);
    const bool same = previous.open(QIODevice::ReadOnly) && previous.size() == identity.size() &&
                      previous.readAll() == identity;
    previous.close();
    if (!same) {
        removeStaging(staged);
        saveMarker(marker, identity);
    }

    QFile partial(staged);
    auto position = partial.exists() ? partial.size() : 0;
    if (position > maximum) {
        removeStaging(staged);
        position = 0;
    }
    if (position && matchingFile(staged, digest, algorithm, exact, maximum, {})) {
        publish(staged, destination, progress);
        removeStaging(marker);
        return true;
    }
    if (position == maximum) {
        removeStaging(staged);
        position = 0;
    }
    notify(progress,
           position ? QStringLiteral("Resuming map download") : QStringLiteral("Downloading map data"), 0);
    qint64 announced = -1;
    auto download = [&](qint64 resume) {
        int last = -1;
        return request(
            network, url, resume,
            [&](QNetworkReply &reply) {
                announced = responseSize(reply, resume, exact, maximum);
                const auto status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if (status == 200)
                    position = 0;
                const auto mode = position ? QIODevice::Append : QIODevice::Truncate;
                if (!partial.open(QIODevice::WriteOnly | mode) || partial.size() != position)
                    error(QStringLiteral("Could not open OpenStreetMap download staging"));
            },
            [&](QByteArrayView bytes) {
                const auto limit = announced < 0 ? maximum : announced;
                if (bytes.size() > limit - position)
                    error(QStringLiteral("Download response exceeds expected size"));
                write(partial, bytes);
                position += bytes.size();
                const auto percent = int(double(position) / double(limit) * 900);
                if (percent > last) {
                    if (!partial.flush())
                        error(QStringLiteral("Could not flush OpenStreetMap download"));
                    notify(progress, QStringLiteral("Downloading map data"), percent);
                    last = percent;
                }
            },
            [&] { notify(progress, QStringLiteral("Downloading map data"), std::max(last, 0)); });
    };
    auto result = download(position);
    if (result == 416 && position) {
        removeStaging(staged);
        position = 0;
        result = download(0);
    }
    if (result == 416)
        error(QStringLiteral("Download server could not serve the requested byte range"));
    if (missing(result)) {
        removeStaging(staged);
        removeStaging(marker);
        return false;
    }
    if (!partial.isOpen() || !partial.flush())
        error(QStringLiteral("Could not flush OpenStreetMap download"));
    partial.close();
    if (!position || (announced >= 0 && position != announced) || (exact && position != exact))
        error(QStringLiteral("Incomplete OpenStreetMap download"));
    if (!matchingFile(staged, digest, algorithm, exact, maximum, progress)) {
        removeStaging(staged);
        removeStaging(marker);
        error(QStringLiteral("OpenStreetMap download checksum mismatch"));
    }
    publish(staged, destination, progress);
    removeStaging(marker);
    return true;
}

} // namespace

void retrieve(const Download &dated, const Download &latest, const QString &destination,
              std::function<void(QString, int)> progress) {
    const auto datedUrl = catalogUrl(dated.url);
    const auto latestUrl = catalogUrl(latest.url);
    static const QRegularExpression snapshot(QStringLiteral("^(.*)-[0-9]{6}\\.osm\\.pbf$"));
    const auto dateMatch = snapshot.match(datedUrl.path());
    if (!QCoreApplication::instance() || destination.isEmpty() || !dateMatch.hasMatch() ||
        latestUrl.path() != dateMatch.captured(1) + QStringLiteral("-latest.osm.pbf") || dated.size <= 0 ||
        latest.size <= 0 || !hashValid(dated.md5) || !latest.md5.isEmpty() ||
        latest.size > std::numeric_limits<qint64>::max() - latest.size / 5)
        error(QStringLiteral("Invalid OpenStreetMap download configuration"));

    QLockFile lock(destination + QStringLiteral(".lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
        error(QStringLiteral("This OpenStreetMap download is already open"));

    QNetworkAccessManager network;
    if (transfer(network, datedUrl, dated.md5, QCryptographicHash::Md5, dated.size, dated.size, destination,
                 QStringLiteral(".dated.part"), progress))
        return;
    notify(progress, QStringLiteral("Checking the latest Geofabrik snapshot"), 0);
    const auto md5 = latestHash(network, latestUrl, progress);
    const auto maximum = latest.size + latest.size / 5;
    if (!transfer(network, latestUrl, md5, QCryptographicHash::Md5, 0, maximum, destination,
                  QStringLiteral(".latest.part"), progress))
        error(QStringLiteral("The Geofabrik snapshot is unavailable"));
}

void retrievePack(const QString &source, qint64 size, const QByteArray &sha256hex, const QString &destination,
                  std::function<void(QString, int)> progress) {
    const QUrl url(source, QUrl::StrictMode);
    static const QRegularExpression path(
        QStringLiteral("^/Gyerchak/Wisla/releases/download/v0\\.5\\.0/[a-z0-9][a-z0-9-]*\\.wcity$"));
    if (!QCoreApplication::instance() || destination.isEmpty() || !secure(url) || url.host() != github ||
        !path.match(url.path()).hasMatch() || size <= 0 || !hashValid(sha256hex, 64))
        error(QStringLiteral("Invalid prepared map pack download configuration"));
    QLockFile lock(destination + QStringLiteral(".lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
        error(QStringLiteral("This map pack download is already open"));

    QNetworkAccessManager network;
    if (!transfer(network, url, sha256hex, QCryptographicHash::Sha256, size, size, destination,
                  QStringLiteral(".pack.part"), progress))
        error(QStringLiteral("The prepared map pack is unavailable"));
}

} // namespace cellpack
