#pragma once
#include "../neighbourhood/store.hpp"
#include <QSet>
#include <QTimer>
#include <memory>

class VectorCity final : public QObject {
  public:
    explicit VectorCity(QObject *parent = nullptr);
    ~VectorCity() override;
    void view(QRectF strictlyVisibleLonLatBounds, double mpp);
    void setEnabled(bool value);
    bool enabled() const { return active; }
    std::vector<GeoFeature> query(QRectF lonLatView, bool buildings);
    std::vector<GeoFeature> query(QRectF lonLatView, bool buildings, NeighbourhoodStore &local);
    std::function<void()> changed;
    std::function<void(QString)> message;

  private:
    struct Tile;
    struct Key {
        int x, y;
        bool operator==(const Key &) const = default;
        int id() const { return x + 16384 * y; }
    };
    void pump();
    void stop(QString reason);
    void cancel();
    bool active = false, blocked = false;
    QNetworkAccessManager network;
    QNetworkReply *live = nullptr;
    QTimer timer;
    QList<Key> visible;
    QString provider, base;
    QCache<int, Tile> cache;
};
