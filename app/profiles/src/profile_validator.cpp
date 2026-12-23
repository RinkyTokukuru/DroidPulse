#include "profiles/inc/profile_validator.hpp"
#include "android/inc/android_parsers.hpp"
#include "android/inc/packages.hpp"

#include <QCoreApplication>
#include <QRegularExpression>
#include <algorithm>

namespace Lab {
QString ProfileValidator::optionsError(const QVariantMap &options)
{
    for (const auto &[key, value] : options.asKeyValueRange()) {
        if (key == "apps" || key == "services") {
            if (value.typeId() != QMetaType::QVariantMap)
                return QCoreApplication::translate("Environment", "Ожидался список пакетов.");
            const auto group = value.toMap();
            for (const auto &[name, enabled] : group.asKeyValueRange()) {
                if (enabled.typeId() != QMetaType::Bool || !AndroidParsers::validPackage(name)
                    || (key == "services" && !Android::Packages::services().contains(name)))
                    return QCoreApplication::translate("Environment", "Недопустимый пакет или состояние приложения.");
            }
        } else if ((key != "wifi" && key != "mobile" && key != "location")
                   || value.typeId() != QMetaType::Bool) {
            return QCoreApplication::translate("Environment", "Недопустимый параметр среды эмулятора.");
        }
    }
    return {};
}

QString ProfileValidator::avdError(const Profile &profile, const Config &base, const QList<Profile> &profiles)
{
    const auto target = profile.target(base);
    if (const auto error = target.avdError(); !error.isEmpty()) return error;
    bool conflict = profile.isolated != target.isIsolated(), existing = false;
    for (const auto &other : profiles) {
        if (profile.avd.compare(other.avd, Qt::CaseInsensitive) != 0) continue;
        if (profile.imageId != other.imageId)
            return QCoreApplication::translate("AndroidConfig", "Для другого образа Android выберите отдельный AVD.");
        if (target.isIsolated() != other.target(base).isIsolated()) conflict = true;
        else if (profile.uuid == other.uuid && !profile.uuid.isEmpty()) existing = true;
    }
    // У ранее сохранённых наборов может быть одно имя AVD. При подключении каждый
    // процесс проходит отдельную проверку режима, даже если его имя совпало.
    if (conflict && !existing)
        return QCoreApplication::translate("EnvironmentProfile", "Для обычного и изолированного запуска нужны разные AVD. Выберите новое имя.");
    return {};
}

QString ProfileValidator::validate(const Profile &profile, const Config &base, const QList<Profile> &profiles)
{
    const auto title = profile.title.trimmed();
    static const QRegularExpression control(QStringLiteral(R"([\p{Cc}])"));
    if (title.isEmpty() || title.size() > 64 || control.match(title).hasMatch())
        return QCoreApplication::translate("EnvironmentProfile", "Задайте название длиной до 64 символов.");
    // У старых наборов могли быть названия встроенных шаблонов. Смена других полей допустима.
    const bool renamed = profile.uuid.isEmpty() || std::none_of(profiles.cbegin(), profiles.cend(),
        [&](const Profile &item) { return item.uuid == profile.uuid && item.title == title; });
    const auto duplicate = [] {
        return QCoreApplication::translate("ProfileManager", "Профиль с таким названием уже существует.");
    };
    if (renamed && profile.editable() && Profile::reservedTitle(title)) return duplicate();
    if (const auto error = avdError(profile, base, profiles); !error.isEmpty()) return error;
    const auto apps = profile.options.value("apps").toMap();
    if (profile.target(base).isIsolated() && !apps.isEmpty()) {
        // Ранее сохранённые правила храним без изменений, но не применяем.
        const auto unchanged = std::any_of(profiles.cbegin(), profiles.cend(), [&](const Profile &item) {
            return !profile.uuid.isEmpty() && item.uuid == profile.uuid && item.target(base).isIsolated()
                && item.options.value("apps").toMap() == apps;
        });
        if (!unchanged)
            return QCoreApplication::translate("Environment", "В изолированном профиле дополнительные APK недоступны.");
    }
    for (const auto &other : profiles) {
        if (!profile.uuid.isEmpty() && profile.uuid == other.uuid) continue;
        if (renamed && profile.editable() && other.editable() && title.compare(other.title.trimmed(), Qt::CaseInsensitive) == 0)
            return duplicate();
    }
    if (!LogLevels::valid(profile.logLevels))
        return QCoreApplication::translate("ProfileManager", "Выберите хотя бы один уровень журнала.");
    if (profile.editable() && (!profile.width || !profile.height))
        return Config::dimensionError();
    auto cfg = profile.target(base);
    cfg.width = profile.width;
    cfg.height = profile.height;
    if (const auto error = cfg.hardwareError(); !error.isEmpty()) return error;
    return optionsError(profile.options);
}
}
