#pragma once

#include <QVariantMap>

namespace AndroidParsers {
bool validPackage(const QString &name);
QStringList onlineDevices(const QString &output);
QVariantMap manifest(const QString &badging, QString *iconPath);
QStringList components(const QString &xmlTree);
QVariantMap measurements(const QString &output, const QString &packageName);
}
