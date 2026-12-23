#include "history/inc/session_environment.hpp"
#include "android/inc/android_parsers.hpp"
#include "android/inc/packages.hpp"
#include "profiles/inc/profile.hpp"
#include "core/inc/log_levels.hpp"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

namespace History {
namespace {
QString field(const QVariantMap &data, const QString &key)
{
    const auto value = data.value(key);
    return value.typeId() == QMetaType::QString ? value.toString().trimmed() : QString();
}

void copyPackages(QVariantMap &out, const QVariantMap &source, const QString &key, const QString &target)
{
    const auto list = source.value(key);
    if (list.typeId() != QMetaType::QStringList && list.typeId() != QMetaType::QVariantList)
        return;
    QStringList names;
    // A malformed list must not be interpreted as a known empty device.
    for (const auto &item : list.toList()) {
        if (item.typeId() != QMetaType::QString || !AndroidParsers::validPackage(item.toString()))
            return;
        if (item.toString() != target)
            names.append(item.toString());
    }
    names.removeDuplicates();
    out.insert(key, names);
}

QVariantMap profileSettings(const QVariantMap &source, const QString &target)
{
    QVariantMap out;
    auto number = [&](const char *key) {
        const auto value = source.value(key);
        const auto type = value.typeId();
        if (type != QMetaType::Int && type != QMetaType::LongLong && type != QMetaType::Double)
            return -1;
        const int n = value.toInt();
        return value.toDouble() == n ? n : -1;
    };
    Lab::Config hardware;
    auto copy = [&](const char *key, int &setting) {
        const int n = number(key);
        if (n <= 0) return;
        setting = n;
        if (hardware.hardwareError().isEmpty()) out.insert(key, n);
        else setting = 0;
    };
    copy("ramMiB", hardware.ramMiB);
    copy("cores", hardware.cores);
    copy("width", hardware.width);
    copy("height", hardware.height);
    copy("dpi", hardware.dpi);
    if (source.value("isolated").typeId() == QMetaType::Bool) out.insert("isolated", source.value("isolated"));
    const int levels = source.contains("logLevels") ? number("logLevels")
        : Lab::LogLevels::fromThreshold(number("logLevel"));
    if (Lab::LogLevels::valid(levels)) out.insert("logLevels", levels);
    if (source.value("coldBoot").typeId() == QMetaType::Bool)
        out.insert("coldBoot", source.value("coldBoot"));

    const auto options = source.value("options").toMap();
    QVariantMap flags;
    for (const auto *key : {"wifi", "mobile", "location"})
        if (options.value(key).typeId() == QMetaType::Bool) flags.insert(key, options.value(key));
    const auto &services = Lab::Android::Packages::services();
    for (const auto &key : {QStringLiteral("services"), QStringLiteral("apps")}) {
        const auto values = options.value(key).toMap();
        QVariantMap allowed;
        for (auto it = values.cbegin(); it != values.cend(); ++it) {
            if (it.key() != target && it.value().typeId() == QMetaType::Bool &&
                AndroidParsers::validPackage(it.key()) && (key == "apps" || services.contains(it.key())))
                allowed.insert(it.key(), it.value());
        }
        if (!allowed.isEmpty()) flags.insert(key, allowed);
    }
    if (!flags.isEmpty()) out.insert("options", flags);
    return out;
}
} // namespace

QVariantMap sessionEnvironment(const QVariantMap &source, const QString &packageName)
{
    if (source.isEmpty())
        return {};
    QVariantMap out;
    const auto target = packageName.isEmpty() ? field(source, "package") : packageName;
    static const QStringList profiles{"minimal", "standard", "isolated", "integration", "current", "custom", "history"};
    if (source.contains("profileId")) {
        const auto id = field(source, "profileId");
        out.insert("profileId", profiles.contains(id) ? id : QStringLiteral("custom"));
        const auto uuid = field(source, "profileUuid");
        const auto parsed = QUuid::fromString(uuid);
        if (id=="custom" ? (!parsed.isNull() && parsed.toString(QUuid::WithoutBraces)==uuid)
                         : (profiles.contains(id) && uuid==id))
            out.insert("profileUuid",uuid);
        if (source.value("profileMatched").typeId()==QMetaType::Bool)
            out.insert("profileMatched",source.value("profileMatched"));
    }
    const auto profile = field(source, "profile").simplified();
    static const QRegularExpression apkPath(R"((?i)[/\\].*\.apk\b)");
    if (!profile.isEmpty() && !apkPath.match(profile).hasMatch())
        out.insert("profile", profile);
    const auto avd = field(source, "avd");
    if (!avd.isEmpty() && avd != "." && avd != ".." && AndroidParsers::avdName(avd) == avd)
        out.insert("avd", avd);
    const auto imageId = Lab::Profile::sessionImageId(source);
    if (!imageId.isEmpty()) out.insert("imageId", imageId);
    const auto abi = field(source, "abi");
    static const QRegularExpression architecture(R"(\A[A-Za-z0-9_., -]+\z)");
    if (architecture.match(abi).hasMatch())
        out.insert("abi", abi);
    for (const auto *key : {"api", "ramMiB"}) {
        const int value = source.value(key).toInt();
        if (value > 0)
            out.insert(key, value);
    }
    for (const auto *key : {"managed", "captured", "location", "wifi", "mobile"}) {
        const auto value = source.value(key);
        if (value.typeId() == QMetaType::Bool)
            out.insert(key, value);
    }
    const auto google = field(source, "google");
    if (google == "enabled" || google == "disabled" || google == "missing" || google == "unknown")
        out.insert("google", google);
    if (!out.isEmpty() && AndroidParsers::validPackage(target))
        out.insert("package", target);
    if (!out.value("managed").toBool() || !out.value("captured").toBool())
        return out;

    if (out.contains("profileUuid") && source.contains("profileSettings")) {
        const auto requested = profileSettings(source.value("profileSettings").toMap(), target);
        if (!requested.isEmpty()) out.insert("profileSettings", requested);
    }
    copyPackages(out, source, "packages", target);
    copyPackages(out, source, "disabled", target);
    const auto packages = out.value("packages").toStringList();
    const auto disabled = out.value("disabled").toStringList();
    const QSet<QString> installed(packages.cbegin(), packages.cend());
    if (!installed.contains(QSet<QString>(disabled.cbegin(), disabled.cend())))
        out.remove("disabled");
    if (source.value("services").typeId() == QMetaType::QVariantMap) {
        const auto services = source.value("services").toMap();
        for (auto it = services.cbegin(); it != services.cend(); ++it) {
            if (!AndroidParsers::validPackage(it.key()) || it.value().typeId() != QMetaType::Bool)
                return out;
        }
        out.insert("services", services);
    }
    return out;
}

bool canRestoreEnvironment(const QVariantMap &environment)
{
    return environment.value("managed").toBool() && environment.value("captured").toBool()
        && environment.contains("avd") && !Lab::Profile::sessionImageId(environment).isEmpty() && environment.contains("package")
        && environment.contains("packages") && environment.contains("disabled") && environment.contains("services");
}

QString describeEnvironment(const QVariantMap &environment)
{
    QStringList lines;
    auto add = [&](const QString &label, const QString &value) {
        if (!value.isEmpty())
            lines.append(label + "   " + value);
    };
    const auto title = Lab::Profile::displayTitle(environment.value("profileId").toString(),
                                                             environment.value("profile").toString());
    add(QCoreApplication::translate("SessionEnvironment", "Профиль"), title);
    if (environment.value("profileId")=="custom")
        add(QCoreApplication::translate("SessionEnvironment", "UUID профиля"),environment.value("profileUuid").toString());
    auto setting = [&](const QVariantMap &map, const QString &label, const QString &key) {
        if (map.contains(key))
            add(label, map.value(key).toBool() ? QCoreApplication::translate("SessionEnvironment", "вкл.")
                                              : QCoreApplication::translate("SessionEnvironment", "выкл."));
    };
    auto network = [&](const QVariantMap &flags) {
        setting(flags, QCoreApplication::translate("SessionEnvironment", "Геолокация"), "location");
        setting(flags, "Wi-Fi", "wifi");
        setting(flags, QCoreApplication::translate("SessionEnvironment", "Мобильные данные"), "mobile");
    };
    const auto requested = profileSettings(environment.value("profileSettings").toMap(), environment.value("package").toString());
    if (!requested.isEmpty()) {
        lines << QString() << QCoreApplication::translate("SessionEnvironment", "Параметры профиля");
        setting(requested, QCoreApplication::translate("SessionEnvironment", "Изолированный запуск"), "isolated");
        if (requested.contains("ramMiB"))
            add(QCoreApplication::translate("SessionEnvironment", "Оперативная память"),
                QCoreApplication::translate("SessionEnvironment", "%1 МиБ").arg(requested.value("ramMiB").toString()));
        add(QCoreApplication::translate("SessionEnvironment", "Ядра процессора"), requested.value("cores").toString());
        if (requested.contains("width") || requested.contains("height"))
            add(QCoreApplication::translate("SessionEnvironment", "Разрешение"),
                requested.value("width", "–").toString() + " × " + requested.value("height", "–").toString());
        add("DPI", requested.value("dpi").toString());
        setting(requested, QCoreApplication::translate("SessionEnvironment", "Холодный старт"), "coldBoot");
        if (requested.contains("logLevels")) {
            const int mask = requested.value("logLevels").toInt();
            const QStringList names{"Verbose", "Debug", "Info", "Warn", "Error", "Fatal"};
            QStringList visible;
            for (int i = 0; i < names.size(); ++i)
                if (mask & (1 << i)) visible.append(names.at(i));
            add(QCoreApplication::translate("SessionEnvironment", "Начальный фильтр журнала"),
                mask == Lab::LogLevels::all ? QCoreApplication::translate("SessionEnvironment", "Все уровни")
                                            : visible.join(", "));
        }
        const auto options = requested.value("options").toMap();
        network(options);
        for (const auto *key : {"services", "apps"}) {
            const auto flags = options.value(key).toMap();
            for (auto it = flags.cbegin(); it != flags.cend(); ++it) setting(flags, it.key(), it.key());
        }
        lines << QString() << QCoreApplication::translate("SessionEnvironment", "Состояние Android при запуске");
    }
    if (environment.contains("profileMatched") && !environment.value("profileMatched").toBool())
        lines.append(QCoreApplication::translate("SessionEnvironment", "Условия профиля применены не полностью. Ниже показано состояние Android при запуске."));
    add(QCoreApplication::translate("SessionEnvironment", "Проверяемое приложение"), environment.value("package").toString());
    add("AVD", environment.value("avd").toString());
    const auto imageId = Lab::Profile::sessionImageId(environment);
    const auto &image = Lab::ImageCatalog::get(imageId);
    if (image.valid()) add(QCoreApplication::translate("SessionEnvironment", "Образ Android"), image.label());
    add("Android API", environment.value("api").toString());
    add("ABI", environment.value("abi").toString());
    if (environment.contains("ramMiB"))
        add(QCoreApplication::translate("SessionEnvironment", "Оперативная память"),
            QCoreApplication::translate("SessionEnvironment", "%1 МиБ").arg(environment.value("ramMiB").toString()));
    const auto google = environment.value("google").toString();
    if (!google.isEmpty())
        add(QCoreApplication::translate("SessionEnvironment", "Сервисы Google"),
            google == "enabled" ? QCoreApplication::translate("SessionEnvironment", "включены")
            : google == "disabled" ? QCoreApplication::translate("SessionEnvironment", "отключены")
            : google == "missing" ? QCoreApplication::translate("SessionEnvironment", "отсутствуют")
            : QCoreApplication::translate("SessionEnvironment", "нет данных"));
    network(environment);
    if (!environment.value("managed").toBool()) {
        lines.append(QCoreApplication::translate("SessionEnvironment", "\nВнешнее устройство. Список приложений не сохраняется."));
    } else {
        if (!canRestoreEnvironment(environment))
            lines.append(QCoreApplication::translate("SessionEnvironment", "\nНе удалось получить полные сведения о среде при запуске."));
        const auto services = environment.value("services").toMap();
        if (!services.isEmpty()) {
            lines.append(QCoreApplication::translate("SessionEnvironment", "\nСистемные пакеты"));
            for (auto it = services.cbegin(); it != services.cend(); ++it)
                add(it.key(), it.value().toBool() ? QCoreApplication::translate("SessionEnvironment", "включён") : QCoreApplication::translate("SessionEnvironment", "отключён"));
        }
        if (environment.contains("packages")) {
            const auto packages = environment.value("packages").toStringList();
            const auto disabled = environment.value("disabled").toStringList();
            const QSet<QString> off(disabled.cbegin(), disabled.cend());
            lines.append(QCoreApplication::translate("SessionEnvironment", "\nДругие сторонние приложения   %1").arg(packages.size()));
            for (const auto &package : packages)
                lines.append(off.contains(package) ? QCoreApplication::translate("SessionEnvironment", "%1   ·   отключено").arg(package) : package);
        }
    }
    return lines.join('\n');
}
} // namespace History
