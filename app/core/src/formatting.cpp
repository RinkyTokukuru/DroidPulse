#include "core/inc/formatting.hpp"
#include "core/inc/localization.hpp"

#include <QDateTime>
#include <QLocale>

namespace Lab {
QString clockText(qint64 ts) {
    return QDateTime::fromMSecsSinceEpoch(ts).toString(
        languageCode()=="en" ? "yyyy-MM-dd  HH:mm:ss" : "dd.MM.yyyy  HH:mm:ss");
}
QString prettySize(qint64 size) {
    return QLocale(languageCode()=="en" ? QLocale::English : QLocale::Russian).formattedDataSize(size,1);
}
}
