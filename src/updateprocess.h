#pragma once
#include <QStringList>

namespace Updates {
bool portable();
QString prepare(const QString &stage, const QString &version);
int apply(const QStringList &args);
bool finish(const QStringList &args);
}
