#include "window/inc/profile_labels.hpp"
#include "android/inc/packages.hpp"

#include <QCoreApplication>

namespace UiLab {
namespace Packages = Lab::Android::Packages;

QString profileDisplayName(const Lab::Profile &profile, const QList<Lab::Profile> &items)
{
    if (profile.editable()) {
        for (const auto &other : items)
            if (!other.editable() && other.title.compare(profile.title, Qt::CaseInsensitive) == 0)
                return QCoreApplication::translate("ProfileLabels", "%1 (мой)").arg(profile.title);
    }
    return profile.title;
}

QString serviceTitle(const QString &key)
{
    if (key == "wifi") return QStringLiteral("Wi-Fi");
    if (key == "mobile") return QCoreApplication::translate("ProfileLabels", "Мобильные данные");
    if (key == "location") return QCoreApplication::translate("ProfileLabels", "Геолокация");
    if (key == Packages::googlePlayServices) return QStringLiteral("Google Play Services");
    if (key == Packages::googleFramework) return QStringLiteral("Google Services Framework");
    if (key == Packages::googleTts) return QCoreApplication::translate("ProfileLabels", "Синтез речи Google");
    if (key == Packages::googleCalendar) return QCoreApplication::translate("ProfileLabels", "Google Календарь");
    if (key == Packages::androidCalendar) return QCoreApplication::translate("ProfileLabels", "Календарь Android");
    return key;
}
}
