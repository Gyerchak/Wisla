#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
namespace bootstrap {
// Return true only if a verified map directory is ready and the game should start.
QJsonArray provinces();
bool installed(const QJsonObject &);
bool obtain(const QJsonObject &, QString path = {});
bool prepare(const QStringList &arguments);
} // namespace bootstrap
