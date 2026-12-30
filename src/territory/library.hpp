#pragma once
#include "cellpack/cellpack.hpp"
#include "import.hpp"
#include <QCache>
#include <QHash>
#include <QJsonObject>
#include <QStringList>

namespace territory {
struct Region {
    QString id, name, label, url, dated;
    QStringList countries, nearby;
    QRectF bounds;
    qint64 bytes = 0;
    int places = 0;
    QByteArray md5;
    qint64 packed = 0;
    QByteArray sha256;
    qint64 downloadSize() const { return packed > 0 ? packed : bytes; }
};
struct Local {
    qint64 buildings = 0, lines = 0, bytes = 0;
    QString failure;
    bool ready() const { return buildings > 0 && lines > 0 && failure.isEmpty(); }
};
const std::vector<Region> &catalogue();
QString sourceFor(QString country, QPointF position, QString site = {});
QString packFile(QString root, QString key);
const Region &region(QString id);
class Library {
    QString root;
    QHash<QString, Local> installed;
    QCache<QString, cellpack::Reader> readers{6};

  public:
    explicit Library(QString folder = {});
    void refresh();
    Local status(QString id) const { return installed.value(id); }
    bool ready(QString id) const { return status(id).ready(); }
    bool available(QString country, QPointF where) const;
    std::vector<GeoFeature> query(QRectF window, bool buildings);
    std::function<void(QString)> error;
};
void install(const Region &item, QString root, QString localFile = {}, Progress progress = {});
} // namespace territory
