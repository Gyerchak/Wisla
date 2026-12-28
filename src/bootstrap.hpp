#pragma once
#include <QStringList>
namespace bootstrap {
// Return true only if a verified map directory is ready and the game should start.
bool prepare(const QStringList &arguments);
} // namespace bootstrap
