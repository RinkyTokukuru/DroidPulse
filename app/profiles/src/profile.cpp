#include "profiles/inc/profile.hpp"
#include "android/inc/packages.hpp"

#include <QCoreApplication>
#include <QJsonValue>

namespace Lab {
namespace {

// В снимке сеанса осталось название на языке записи. Проверяем и идентификатор,
// и записанное имя, чтобы не подменить пользовательское название шаблона.
constexpr struct { const char *id, *source, *english; } presets[] = {
    {"minimal", QT_TRANSLATE_NOOP("EnvironmentProfile", "Минимальный"), "Minimal"},
    {"standard", QT_TRANSLATE_NOOP("EnvironmentProfile", "Стандартный"), "Standard"},
    {"isolated", QT_TRANSLATE_NOOP("EnvironmentProfile", "Изолированный"), "Isolated"},
    {"integration", QT_TRANSLATE_NOOP("EnvironmentProfile", "Интеграционный"), "Integration"},
    {"current", QT_TRANSLATE_NOOP("EnvironmentProfile", "Пользовательский"), "Custom"},
    {"history", QT_TRANSLATE_NOOP("EnvironmentProfile", "Из истории"), "From history"}
};

QString ordinaryName(const Config &cfg, const QString &imageId, const QString &saved)
{
    if (cfg.imageId == imageId && !cfg.dedicated() && cfg.profileUuid.isEmpty()) return cfg.name;
    return saved;
}

QVariantMap changedValues(const QVariantMap &current, const QVariantMap &desired)
{
    QVariantMap result;
    for (auto it=desired.cbegin(); it!=desired.cend(); ++it) {
        if (current.contains(it.key()) && it.value().typeId() == QMetaType::Bool &&
            current.value(it.key()).toBool() != it.value().toBool())
            result.insert(it.key(),it.value());
    }
    return result;
}
}

QString Profile::builtinTitle(const QString &id)
{
    for (const auto &item : presets)
        if (id == item.id) return QCoreApplication::translate("EnvironmentProfile", item.source);
    return {};
}

bool Profile::reservedTitle(const QString &title)
{
    for (const auto &item : presets)
        if (title.compare(QString::fromUtf8(item.source), Qt::CaseInsensitive) == 0
            || title.compare(QString::fromLatin1(item.english), Qt::CaseInsensitive) == 0) return true;
    return false;
}

QString Profile::displayTitle(const QString &id, const QString &saved)
{
    for (const auto &item : presets)
        if (id == item.id && (saved == QString::fromUtf8(item.source) || saved == item.english))
            return builtinTitle(id);
    return saved;
}

QList<Profile> Profile::templates(const Config &cfg)
{
    const auto aosp = ImageCatalog::aosp34Id();
    const auto google = ImageCatalog::google34Id();
    QList<Profile> result{
        {"minimal",builtinTitle("minimal"),ordinaryName(cfg,aosp,cfg.lightName),aosp,{}},
        {"standard",builtinTitle("standard"),ordinaryName(cfg,google,cfg.compatibleName),google,{}},
        {"isolated",builtinTitle("isolated"),Config::isolatedAvd,aosp,{}},
        {"integration",builtinTitle("integration"),Config::integrationAvd,google,{}},
        {"current",builtinTitle("current"),cfg.name,cfg.imageId,{}}
    };
    for (auto &item : result) {
        item.uuid = item.id;
        if (item.id == "current") {
            item.isolated = cfg.isIsolated();
        } else {
            item.isolated = item.id == "isolated";
            item.applyDefaults(cfg);
        }
    }
    return result;
}

void Profile::applyDefaults(const Config &base)
{
    for (const auto *key : {"wifi", "mobile", "location"})
        if (!options.contains(key)) options.insert(key, true);
    auto services = options.value("services").toMap();
    for (const auto &name : Android::Packages::services())
        if (!services.contains(name)) services.insert(name, true);
    options.insert("services", services);

    if (width && height) return;
    auto device = base;
    device.name = avd;
    device.imageId = imageId;
    const auto size = device.screenSize();
    if (!width) width = inheritedWidth = size.width();
    if (!height) height = inheritedHeight = size.height();
}

QVariantMap Profile::controls(const QVariantMap &snapshot, const QString &tested)
{
    QVariantMap values;
    for (const auto key : {"wifi","mobile","location","services"})
        if (snapshot.contains(key)) values[key]=snapshot.value(key);
    QVariantMap apps;
    const auto disabled=snapshot.value("disabled").toStringList();
    const auto packages=snapshot.value("packages").toStringList();
    for (const auto &name : packages)
        if (name!=tested) apps[name]=!disabled.contains(name);
    values["apps"]=apps;
    return values;
}

QString Profile::sessionImageId(const QVariantMap &snapshot)
{
    const auto settings = snapshot.value("profileSettings").toMap();
    if (snapshot.contains("imageId")) {
        if (snapshot.contains("mode") || settings.contains("apiLevel")) return {};
        return ImageCatalog::get(snapshot.value("imageId").toString()).id;
    }
    // У прежних сеансов до появления параметров профиля был только измеренный API.
    // При явном выборе образа измерение никогда не меняет этот выбор.
    const int measured = snapshot.value("api").toInt();
    const int api = settings.contains("apiLevel")
        ? QJsonValue::fromVariant(settings.value("apiLevel")).toInt()
        : (measured > 0 ? measured : 34);
    return ImageCatalog::fromLegacy(snapshot.value("mode").toString(), api);
}

Profile Profile::fromSession(const QVariantMap &snapshot)
{
    Profile profile{"history",builtinTitle("history"),snapshot.value("avd").toString(),sessionImageId(snapshot),
            controls(snapshot,snapshot.value("package").toString())};
    const auto settings = snapshot.value("profileSettings").toMap();
    profile.isolated = settings.value("isolated").toBool() || profile.avd == Config::isolatedAvd;
    const auto levels = settings.value("logLevels").toInt();
    if (LogLevels::valid(levels)) profile.logLevels = levels;
    if (profile.isolated) profile.options.remove("apps");
    return profile;
}

QVariantMap Profile::changes(const QVariantMap &actual,const QVariantMap &desired)
{
    QVariantMap simple;
    for (const auto key : {"wifi","mobile","location"})
        if (desired.contains(key)) simple[key]=desired.value(key);
    auto result=changedValues(actual,simple);
    for (const auto key : {"services","apps"}) {
        const auto changes=changedValues(actual.value(key).toMap(),desired.value(key).toMap());
        if (!changes.isEmpty()) result[key]=changes;
    }
    return result;
}

Config Profile::target(Config base) const
{
    if (!base.dedicated() && base.profileUuid.isEmpty()) {
        if (base.imageId == ImageCatalog::aosp34Id()) base.lightName=base.name;
        if (base.imageId == ImageCatalog::google34Id()) base.compatibleName=base.name;
    }
    base.imageId=imageId;
    base.name=avd;
    base.isolated=isolated;
    base.profileUuid=uuid;
    base.ramMiB=ramMiB;
    base.cores=cores;
    // Размер подставлен для редактора. Старый профиль не меняет общий AVD до явного сохранения.
    base.width = width == inheritedWidth ? 0 : width;
    base.height = height == inheritedHeight ? 0 : height;
    base.dpi=dpi;
    base.coldBoot=coldBoot;
    base.logLevels=logLevels;
    return base;
}

bool Profile::available(const Config &base) const
{
    const auto cfg = target(base);
    return cfg.avdError().isEmpty() && cfg.hardwareError().isEmpty();
}
}
