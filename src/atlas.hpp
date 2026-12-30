#pragma once
#include <QPainterPath>
#include <QPolygonF>
#include <QtCore>
#include <vector>

// The Poland detail tiles keep their original EPSG:2180 plane. Beyond Central
// Europe a smooth transition leads to a cylindrical map. Measurement is geodesic.
namespace geo {
using Point = QPointF;
Point project(Point lonLat);
Point degrees(Point xy);
double scaleX(Point xy);
double distance(Point a, Point b);
double length(const QPolygonF &path);
bool within(Point p);
inline constexpr int width = 13680, height = 4680;
inline constexpr double mx = 68500, my = 111195;
inline constexpr double cx = 500000, cy = 459000;
inline bool polishGrid(Point p) {
    return p.x() >= 90400 && p.y() >= 90400 && p.x() < 909600 && p.y() < 909600;
}
inline QString searchable(QString s) {
    return s.toLower()
        .replace("ł", "l")
        .replace("ø", "o")
        .replace("ß", "ss")
        .normalized(QString::NormalizationForm_D)
        .remove(QRegularExpression("\\p{Mn}"));
}
struct Place {
    QString name, code, country, sortKey;
    Point pos;
    int people = 0, hub = -1;
};
struct Hub {
    QString name, code, country, region, regionName, county, countyName;
    Point pos;
    int people = 0, population = 0;
};
struct Nation {
    QString name, code;
    QRectF bounds;
    QPainterPath border, overview;
    std::vector<int> hubs;
    int population = 0, year = 0;
};
class Atlas {
    struct Cut {
        double x, y, y2, slope;
        int country;
    };
    QHash<int, std::vector<Cut>> cuts;
    QHash<qint64, std::vector<int>> gazetteer;
    void append(Place p);
    void indexRing(const QPolygonF &, int nation);
    int nearestHub(int nation, Point p) const;

  public:
    std::vector<Nation> nations;
    std::vector<Hub> hubs;
    std::vector<Place> places;
    QHash<QString, int> countryIndex, hubIndex;
    QHash<QString, QString> aliases;
    QMap<QString, QString> names;
    Atlas();
    int countryAt(Point pos) const;
    int hubAt(Point pos) const;
    std::vector<int> nearby(QRectF box) const;
    static const Atlas &get();
};
} // namespace geo
