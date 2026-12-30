#pragma once

#include <QByteArray>
#include <QString>

#include <functional>

namespace cellpack {

struct Download {
    QString url;
    qint64 size;
    QByteArray md5;
};

void retrieve(const Download &dated, const Download &latest, const QString &destination,
              std::function<void(QString, int)> progress);

void retrievePack(const QString &url, qint64 size, const QByteArray &sha256hex, const QString &destination,
                  std::function<void(QString, int)> progress);

} // namespace cellpack
