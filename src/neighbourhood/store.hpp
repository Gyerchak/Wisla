#pragma once
#include <QCache>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QPolygonF>
#include <QString>
#include <functional>
#include <vector>

struct GeoFeature {
    QPolygonF points;
    int floors = 0;
    double width = 0;
    QString name;
    QString use;
    std::vector<QPolygonF> holes;
};

class NeighbourhoodStore : public QObject {
  public:
    explicit NeighbourhoodStore(QObject *parent = nullptr);
    void request(QPointF lonlat);
    bool busy() const { return pending; }
    std::function<void(QString)> finished;
    std::vector<GeoFeature> query(QRectF normalizedGeoBounds, bool buildings,
                                  std::vector<QRectF> *covered = nullptr);

  private:
    struct Way {
        qint64 id;
        bool building;
        QRectF box;
        GeoFeature feature;
    };
    using Cell = std::vector<Way>;
    static bool decode(QByteArray const &, int x, int y, Cell &);
    Cell *load(int x, int y);
    void report(QString text);
    QNetworkAccessManager network;
    QCache<QString, Cell> cache;
    QElapsedTimer cooldown;
    int waitMs = 8000;
    bool pending = false;
};
