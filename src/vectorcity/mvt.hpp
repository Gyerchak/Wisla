#pragma once
#include "../neighbourhood/store.hpp"
#include <QByteArrayView>
#include <vector>

namespace citytile {
constexpr int grid = 16384;
constexpr int maxBytes = 8 * 1024 * 1024;
struct Item {
    QRectF bounds;
    GeoFeature feature;
};
struct Shapes {
    std::vector<Item> buildings, roads;
};
// Only z14 XYZ tiles are decoded. On malformed input the output is unchanged.
bool decode(QByteArrayView bytes, int x, int y, Shapes &result);
// Keep complete cached ways. Add live geometry only where there is no local cell.
void merge(std::vector<GeoFeature> &local, const std::vector<QRectF> &covered, std::vector<GeoFeature> live,
           bool buildings);
} // namespace citytile
