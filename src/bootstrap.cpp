#include "bootstrap.hpp"
#include "territory/library.hpp"
#include <QApplication>
#include <QFileDialog>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressDialog>
#include <QPushButton>
#include <QSslSocket>
#include <QtCore>
#include <stdexcept>

namespace {
constexpr qint64 block = 4 * 1024 * 1024;
void require(bool ok, const QString &message) {
    if (!ok)
        throw std::runtime_error(message.toStdString());
}
QJsonObject manifest(QString path = ":/packaging/release/map.json") {
    QFile f(path);
    require(f.open(QIODevice::ReadOnly), "Missing map manifest");
    const auto doc = QJsonDocument::fromJson(f.readAll()).object();
    require(doc["bytes"].toInteger() > 0 && !doc["files"].toArray().isEmpty(), "Invalid map manifest");
    return doc;
}
void update(QProgressDialog *bar, qint64 done, qint64 size) {
    if (!bar)
        return;
    bar->setValue(int(done * 1000 / size));
    QApplication::processEvents();
    require(!bar->wasCanceled(), "Map installation cancelled.");
}
void install(QFile &source, const QDir &target, const QJsonObject &spec, QProgressDialog *bar) {
    const auto bytes = spec["bytes"].toInteger();
    require(source.size() == bytes && source.seek(0),
            "Incomplete map. Download the matching release asset again.");
    QCryptographicHash sha(QCryptographicHash::Sha256);
    if (bar)
        bar->setLabelText("Verifying the map download…");
    while (source.pos() < bytes) {
        auto part = source.read(block);
        require(!part.isEmpty(), source.errorString());
        sha.addData(part);
        update(bar, source.pos(), bytes);
    }
    require(sha.result().toHex() == spec["sha256"].toString().toLatin1(),
            "Map checksum mismatch. No data installed.");
    require(source.seek(0), "Cannot rewind the map file");
    if (bar)
        bar->setLabelText("Installing terrain, settlements and networks…");
    // All paths, stream sizes and digests come from the compiled release manifest.
    for (const auto item : spec["files"].toArray()) {
        const auto record = item.toObject();
        auto name = target.filePath(record["path"].toString());
        require(QDir().mkpath(QFileInfo(name).absolutePath()), "Cannot create the data directory");
        QSaveFile out(name);
        require(out.open(QIODevice::WriteOnly), out.errorString());
        sha.reset();
        qint64 left = record["size"].toInteger();
        while (left > 0) {
            auto header = source.read(4);
            require(header.size() == 4, "Incomplete block");
            auto length = qFromBigEndian<quint32>(header.data());
            require(length >= 5 && length <= block + 65536, "Invalid block length");
            auto compressed = source.read(length);
            auto count = std::min(left, block);
            require(compressed.size() == length && qFromBigEndian<quint32>(compressed.data()) == count,
                    "Invalid block size");
            auto data = qUncompress(compressed);
            require(data.size() == count, "Cannot decode map data");
            require(out.write(data) == count, "Insufficient storage or write error in " + name);
            sha.addData(data);
            left -= count;
            update(bar, source.pos(), bytes);
        }
        require(sha.result().toHex() == record["sha256"].toString().toLatin1(),
                "Invalid file in map: " + name);
        require(out.commit(), out.errorString());
    }
    require(source.pos() == bytes, "Unexpected trailing map bytes");
}
void download(QTemporaryFile &file, const QJsonObject &spec, QProgressDialog &bar) {
    QNetworkAccessManager manager;
    const auto base = QStringLiteral("https://github.com/Gyerchak/Wisla/releases/download/v0.4.0/");
    QNetworkRequest request{QUrl(base + spec["filename"].toString(spec["name"].toString()))};
    request.setTransferTimeout(120000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto *reply = manager.get(request);
    reply->setReadBufferSize(block);
    QEventLoop loop;
    const auto size = spec["bytes"].toInteger();
    bool failed = false;
    auto read = [&] {
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
            return;
        auto data = reply->readAll();
        if (file.pos() + data.size() > size || file.write(data) != data.size()) {
            failed = true;
            reply->abort();
            return;
        }
        bar.setValue(int(file.pos() * 1000 / size));
    };
    QObject::connect(&bar, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
    QObject::connect(reply, &QNetworkReply::readyRead, &loop, read);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec();
    require(!failed, "Cannot store the map download. Check free space and retry.");
    require(reply->error() == QNetworkReply::NoError, "Download failed: " + reply->errorString());
    read();
    require(file.flush() && file.size() == size, "Incomplete download");
}
bool ready(const QDir &root, const QJsonObject &spec) {
    for (auto item : spec["files"].toArray()) {
        const auto rec = item.toObject();
        if (QFileInfo(root.filePath(rec["path"].toString())).size() != rec["size"].toInteger())
            return false;
    }
    return true;
}
} // namespace
QJsonArray bootstrap::provinces() {
    QFile f(":/national/provinces.json");
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).array();
}
bool bootstrap::installed(const QJsonObject &spec) {
    return !spec["files"].toArray().isEmpty() && ready(QDir::current(), spec);
}
bool bootstrap::obtain(const QJsonObject &spec, QString path) {
    if (installed(spec))
        return true;
    QProgressDialog bar("Retrieving " + spec["name"].toString() + "…", "Cancel", 0, 1000);
    bar.setWindowTitle("Wisła · Map setup");
    bar.setWindowModality(Qt::ApplicationModal);
    bar.setAutoClose(false);
    bar.setAutoReset(false);
    bar.setMinimumDuration(0);
    const auto root = QDir::current();
    if (path.isEmpty()) {
        QTemporaryFile cache(root.filePath(".download-XXXXXX"));
        require(cache.open(), cache.errorString());
        download(cache, spec, bar);
        install(cache, root, spec, &bar);
    } else {
        QFile source(path);
        require(source.open(QIODevice::ReadOnly), source.errorString());
        install(source, root, spec, &bar);
    }
    require(installed(spec), "Map installation incomplete");
    return true;
}
bool bootstrap::prepare(const QStringList &args) {
    const auto spec = manifest(), landscape = manifest(":/landscape/pack.json");
    if (args.contains("--smoke")) {
        require(territory::catalogue().size() == 69, "Missing atlas detail catalogue");
        require(provinces().size() == 16, "Missing Poland province manifest");
        for (const auto *name :
             {":/src/dwellings.json", ":/src/survey.json", ":/atlas/population.json", ":/atlas/admin.json"}) {
            QFile table(QString::fromLatin1(name));
            require(table.open(QIODevice::ReadOnly) &&
                        !QJsonDocument::fromJson(table.readAll()).object().isEmpty(),
                    "Missing embedded housing table: " + table.fileName());
        }
        require(QSslSocket::supportsSsl(), "Qt TLS backend unavailable");
        return false;
    }
    if (int at = args.indexOf("--install-detail"); at >= 0) {
        require(at + 3 < args.size(), "Expected --install-detail REGION FILE DIRECTORY");
        territory::install(territory::region(args[at + 1]), args[at + 3], args[at + 2]);
        return false;
    }
    if (int at = args.indexOf("--install-map"); at >= 0) {
        require(at + 2 < args.size(), "Expected --install-map FILE DIRECTORY");
        QFile source(args[at + 1]);
        require(source.open(QIODevice::ReadOnly), source.errorString());
        QJsonArray options = provinces();
        options.append(spec);
        options.append(landscape);
        bool match = false;
        for (auto item : options)
            if (item.toObject()["bytes"].toInteger() == source.size()) {
                install(source, QDir(args[at + 2]), item.toObject(), nullptr);
                match = true;
                break;
            }
        require(match, "No matching map pack");
        return false;
    }
#ifdef WISLA_TESTS
    // Development builds can use a locally prepared or independently rebuilt map.
    for (const auto &root : {QDir::current(), QDir(QCoreApplication::applicationDirPath() + "/..")}) {
        if (root.exists("geography/dem.dat") && root.exists("settlements/streets.ndjson") &&
            root.exists("landscape/relief.grid") && root.exists("landscape/land.grid")) {
            require(QDir::setCurrent(root.absolutePath()), "Cannot enter the game directory");
            return true;
        }
    }
    require(!args.contains("--test"), "The test fixture needs a prepared Poland map.");
#endif
    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    require(!data.isEmpty() && QDir().mkpath(data) && QDir::setCurrent(data),
            "Cannot open application storage.");
    bool firstSetup = false;
    for (const auto &item : {spec, landscape}) {
        if (installed(item))
            continue;
        QString name = item["name"].toString();
        QString text =
            QString("Install %1 to play.\n\nDownload %2 MB from GitHub or choose the matching local file. "
                    "Allow 4 GB free for both core packs. Full Polish street and building detail is optional "
                    "after setup.\n\n© OpenStreetMap contributors · GUGiK · GUS · Copernicus · ESA "
                    "WorldCover · GEBCO · Natural Earth · GeoNames. See the supplied data notices.")
                .arg(name)
                .arg((item["bytes"].toInteger() + 999999) / 1000000);
        QMessageBox prompt(QMessageBox::Information, "Wisła · Map setup", text, QMessageBox::Cancel);
        auto *get = prompt.addButton("Download", QMessageBox::AcceptRole);
        auto *choose = prompt.addButton("Open file…", QMessageBox::ActionRole);
        prompt.setDefaultButton(get);
        prompt.exec();
        if (prompt.clickedButton() != get && prompt.clickedButton() != choose)
            return false;
        QString path;
        if (prompt.clickedButton() == choose) {
            path = QFileDialog::getOpenFileName(nullptr, "Open " + name, {},
                                                "Map packs (*.wmap);;All files (*)");
            if (path.isEmpty())
                return false;
        }
        obtain(item, path);
        firstSetup = true;
    }
    if (firstSetup) {
        qint64 transfer = 0, expanded = 0;
        const auto maps = provinces();
        for (const auto &entry : maps) {
            const auto part = entry.toObject();
            if (installed(part))
                continue;
            transfer += part["bytes"].toInteger();
            for (auto file : part["files"].toArray())
                expanded += file.toObject()["size"].toInteger();
        }
        if (!transfer)
            return true;
        QMessageBox detail(
            QMessageBox::Information, "Wisła · Local detail",
            QString("Install streets and buildings for all 380 Polish counties?\n\nThe two core maps are "
                    "ready. Full detail needs another %1 GB to download and %2 GB on disk. You can also "
                    "choose provinces or open local files later under Map packs.")
                .arg(transfer / 1e9, 0, 'f', 2)
                .arg(expanded / 1e9, 0, 'f', 2),
            QMessageBox::NoButton);
        auto all = detail.addButton("Full Poland", QMessageBox::AcceptRole);
        auto later = detail.addButton("Choose later", QMessageBox::RejectRole);
        detail.setDefaultButton(later);
        detail.exec();
        if (detail.clickedButton() == all) {
            try {
                for (auto entry : maps)
                    obtain(entry.toObject());
            } catch (const std::exception &e) {
                QMessageBox::information(nullptr, "Wisła · Map packs",
                                         QString::fromUtf8(e.what()) +
                                             "\nThe core maps are ready. Resume under Map packs.");
            }
        }
    }
    return true;
}
