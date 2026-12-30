#include "cellpack/fetch.hpp"
#include "library.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QSaveFile>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <filesystem>
#include <stdexcept>
namespace territory {
namespace {
void require(bool ok, const QString &message) {
    if (!ok)
        throw std::runtime_error(message.toStdString());
}
// A completed source survives interruption. Only conversion scratch with
// our ownership marker is retired, and only while this region's lock is held.
void prepare(const QString &source, const QString &dest, const Region &item, const QString &folder,
             const Progress &notify) {
    QDir downloads(folder);
    const auto prefix = item.id + "-assembly-";
    const auto marker = ("Wisla temporary assembly " + item.id + "\n").toUtf8();
    for (const auto &old : downloads.entryInfoList({prefix + "??????"}, QDir::Dirs | QDir::NoSymLinks)) {
        QFile flag(old.absoluteFilePath() + "/.owner");
        if (!flag.open(QIODevice::ReadOnly) || flag.read(512) != marker)
            continue;
        flag.close();
        // OS termination can interrupt QTemporaryDir's own cleanup.
        QDir(old.absoluteFilePath()).removeRecursively();
    }
    const auto free = QStorageInfo(folder).bytesAvailable();
    if (free > 0 && free < QFileInfo(source).size())
        throw std::runtime_error("Insufficient space to build this region. The previous map is unchanged.");
    QTemporaryDir stage(downloads.absoluteFilePath(prefix + "XXXXXX"));
    require(stage.isValid(), stage.errorString());
    QFile flag(stage.filePath(".owner"));
    require(flag.open(QIODevice::WriteOnly) && flag.write(marker) == marker.size() && flag.flush(),
            flag.errorString());
    flag.close();
    const auto pack = stage.filePath(item.id + ".wcity");
    convert(source, pack, notify);
    {
        cellpack::Reader check(pack);
        require(check.count(true) > 0 && check.count(false) > 0, "Incomplete local map.");
    }
    auto native = [](const QString &name) {
#ifdef Q_OS_WIN
        return std::filesystem::path(name.toStdWString());
#else
        return std::filesystem::path(QFile::encodeName(name).toStdString());
#endif
    };
    std::error_code result;
    std::filesystem::rename(native(pack), native(dest), result);
    require(!result,
            "Cannot publish this region. Close any other running copy of Wisła and check free space.");
}
void verifyLocal(QFile &file, const QByteArray &digest, qint64 bytes, QCryptographicHash::Algorithm algorithm,
                 const Progress &notify, QSaveFile *copy) {
    require(file.size() == bytes, "File length does not match the selected region.");
    QCryptographicHash hash(algorithm);
    while (file.pos() < bytes) {
        auto chunk = file.read(2 * 1024 * 1024);
        require(!chunk.isEmpty(), file.errorString());
        hash.addData(chunk);
        if (copy)
            require(copy->write(chunk) == chunk.size(), copy->errorString());
        if (notify)
            notify("Verifying local file", int((copy ? 1000. : 200.) * file.pos() / bytes));
    }
    require(hash.result().toHex() == digest, "Checksum mismatch. Choose the matching map edition.");
}
} // namespace
void install(const Region &r, QString root, QString localFile, Progress progress) {
    auto dest = packFile(root, r.id);
    QDir dir(root);
    require(dir.mkpath("territory/installed") && dir.mkpath("territory/downloads"),
            "Cannot create the atlas folder.");
    QLockFile lock(dest + ".install.lock");
    lock.setStaleLockTime(0);
    require(lock.tryLock(0), "This map is being installed elsewhere.");
    auto part = [&](int base, int size) {
        return [=](QString text, int p) {
            if (progress)
                progress(text, base + size * std::clamp(p, 0, 1000) / 1000);
        };
    };
    const auto folder = dir.absoluteFilePath("territory/downloads");
    if (!localFile.isEmpty()) {
        // Android's document picker can supply a sequential stream with no
        // meaningful size or seek operation. Stage it before the PBF reread.
        QTemporaryFile staged(folder + "/selection-XXXXXX");
        if (localFile.startsWith("content://")) {
            QFile incoming(localFile);
            require(incoming.open(QIODevice::ReadOnly), incoming.errorString());
            require(staged.open(), staged.errorString());
            const qint64 limit = std::max(r.packed, r.bytes);
            for (;;) {
                auto data = incoming.read(1024 * 1024);
                if (data.isEmpty())
                    break;
                require(staged.pos() + data.size() <= limit, "Document is too large for this region.");
                require(staged.write(data) == data.size(), staged.errorString());
                if (progress)
                    progress("Reading selected map", int(100. * staged.pos() / limit));
            }
            require(staged.flush(), staged.errorString());
            localFile = staged.fileName();
            staged.close();
        }
        QFile file(localFile);
        require(file.open(QIODevice::ReadOnly), file.errorString());
        if (r.packed && file.size() == r.packed) {
            if (QFileInfo(file).absoluteFilePath() == QFileInfo(dest).absoluteFilePath()) {
                verifyLocal(file, r.sha256, r.packed, QCryptographicHash::Sha256, progress, nullptr);
                return;
            }
            QSaveFile copy(dest);
            require(copy.open(QIODevice::WriteOnly), copy.errorString());
            verifyLocal(file, r.sha256, r.packed, QCryptographicHash::Sha256, progress, &copy);
            require(copy.commit(), copy.errorString());
            return;
        }
        verifyLocal(file, r.md5, r.bytes, QCryptographicHash::Md5, progress, nullptr);
        file.close();
        prepare(localFile, dest, r, folder, part(200, 800));
    } else if (r.packed) {
        const auto url = "https://github.com/Gyerchak/Wisla/releases/download/v0.5.0/" + r.id + ".wcity";
        cellpack::retrievePack(url, r.packed, r.sha256, dest, progress);
    } else {
        const auto file = dir.absoluteFilePath("territory/downloads/" + r.id + ".osm.pbf");
        cellpack::retrieve({r.dated, r.bytes, r.md5}, {r.url, r.bytes, {}}, file, part(0, 420));
        prepare(file, dest, r, folder, part(420, 580));
        // Retire only the game's own completed transfer. Keep the source if
        // conversion was cancelled and never alter input selected by a player.
        QTemporaryDir scratch(dir.absoluteFilePath("territory/downloads/completed-XXXXXX"));
        if (scratch.isValid())
            QFile::rename(file, scratch.filePath("converted.osm.pbf"));
    }
}
} // namespace territory
