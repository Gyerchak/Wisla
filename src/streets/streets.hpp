#pragma once
#include <QPainter>
#include <QPolygonF>
#include <QString>
#include <vector>

namespace streets {
// Screen coordinates already include camera tilt. Width stays in ground metres.
// 0 street, 1 avenue, 2 motorway, 3 walking/cycling path.
struct Segment {
    QPolygonF screen;
    double width = 6;
    QString name;
    int type = 0;
};
void detail(QPainter &, const std::vector<Segment> &segments, double mpp, bool lite, QString country);
} // namespace streets
