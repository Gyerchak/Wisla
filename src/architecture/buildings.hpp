#pragma once
#include <QPainter>
#include <QPolygonF>
#include <vector>

namespace architecture {
// Inputs are projected screen-space rings. Draw all shadows before the
// back-to-front structure pass. Variation must be independent of the camera.
void shadow(QPainter &, const QPolygonF &foot, const std::vector<QPolygonF> &holes, double lift,
            bool lite = false);
void structure(QPainter &, const QPolygonF &foot, const std::vector<QPolygonF> &holes, int levels, int style,
               double lift, double scale, bool lite, quint32 variation = 0);
} // namespace architecture
