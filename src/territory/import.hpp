#pragma once
#include <QString>
#include <functional>
namespace territory {
struct Totals {
    qint64 nodes = 0, ways = 0, buildings = 0, streets = 0, tracks = 0, courtyards = 0, levels = 0;
    qint64 incompleteWays = 0, incompleteBuildings = 0;
};
// Reports stage and total progress in thousandths. Throw inside the callback
// to abandon the new pack and retain the previous installation.
using Progress = std::function<void(QString, int)>;
Totals convert(QString source, QString output, Progress progress = {});
} // namespace territory
