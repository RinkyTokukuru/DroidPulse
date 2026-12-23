#include "profiles/inc/profile_manager.hpp"
#include "profiles/inc/profile_validator.hpp"
#include "core/inc/paths.hpp"

#include <QCoreApplication>
#include <QUuid>

namespace Lab {
namespace {
QString protectedProfile()
{
    return QCoreApplication::translate("ProfileManager", "Этот профиль защищён. Создайте копию для редактирования.");
}

QString missingProfile()
{
    return QCoreApplication::translate("ProfileManager", "Профиль не найден. Обновите список профилей.");
}
}

ProfileManager::ProfileManager(const Config &config, QObject *parent)
    : QObject(parent), base(config), repository(dataRoot())
{
    loadError = repository.load(custom, preferred);
    refreshDefaults();
}

void ProfileManager::refreshDefaults()
{
    builtins = Profile::templates(base);
    for (auto &item : custom) {
        if (item.inheritedWidth) item.width = 0;
        if (item.inheritedHeight) item.height = 0;
        item.applyDefaults(base);
    }
}

void ProfileManager::setConfig(const Config &config)
{
    if (base == config) return;
    base = config;
    refreshDefaults();
    emit profilesChanged();
}

QList<Profile> ProfileManager::profiles() const
{
    auto result = builtins;
    for (auto &item : result) item.title = Profile::builtinTitle(item.id);
    result.append(custom);
    return result;
}

Profile ProfileManager::find(const QString &uuid) const
{
    if (!uuid.isEmpty()) {
        for (const auto &profile : custom)
            if (profile.uuid == uuid) return profile;
        for (const auto &item : builtins) {
            if (item.uuid != uuid) continue;
            auto profile = item;
            profile.title = Profile::builtinTitle(item.id);
            return profile;
        }
    }
    return {};
}

QString ProfileManager::defaultId() const
{
    if (!preferred.isEmpty()) return preferred;
    if (!find(base.profileUuid).uuid.isEmpty()) return base.profileUuid;
    for (const auto &profile : builtins)
        if (profile.avd == base.name && profile.imageId == base.imageId
            && profile.isolated == base.isIsolated()) return profile.uuid;
    return QStringLiteral("current");
}

QString ProfileManager::prepareDefaultAvd() const
{
    if (!loadError.isEmpty()) return loadError;
    const auto selected = find(defaultId());
    if (selected.uuid.isEmpty()) return missingProfile();
    if (const auto error = validate(selected); !error.isEmpty()) return error;
    return selected.target(base).createProfile();
}

QString ProfileManager::validate(const Profile &profile) const
{
    if (profile.id == "custom" && !profile.uuid.isEmpty()) {
        const auto saved = find(profile.uuid);
        if (saved.uuid.isEmpty()) return missingProfile();
        if (!saved.editable()) return protectedProfile();
    }
    return ProfileValidator::validate(profile, base, profiles());
}

QString ProfileManager::commit(const QList<Profile> &profiles, const QString &defaultUuid)
{
    if (!loadError.isEmpty()) return loadError;
    const auto error = repository.save(profiles, defaultUuid);
    if (!error.isEmpty()) return error;
    custom = profiles;
    preferred = defaultUuid;
    return {};
}

QString ProfileManager::save(Profile &profile)
{
    if (!profile.editable()) return protectedProfile();
    if (const auto error = validate(profile); !error.isEmpty()) return error;
    auto next = custom;
    auto saved = profile;
    saved.inheritedWidth = saved.inheritedHeight = 0;
    if (saved.avd == Config::isolatedAvd) saved.isolated = true;
    saved.applyDefaults(base);
    saved.title = saved.title.trimmed();
    if (saved.uuid.isEmpty()) {
        saved.uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
        next.append(saved);
    } else {
        for (auto &item : next)
            if (item.uuid == saved.uuid) {
                item = saved;
                break;
            }
    }
    if (const auto error = commit(next, preferred); !error.isEmpty()) return error;
    profile = saved;
    emit profilesChanged();
    return {};
}

QString ProfileManager::remove(const QString &uuid)
{
    const auto item = find(uuid);
    if (item.uuid.isEmpty()) return missingProfile();
    if (!item.editable()) return protectedProfile();
    auto next = custom;
    next.removeIf([&](const Profile &profile) { return profile.uuid == uuid; });
    if (const auto error = commit(next, preferred == uuid ? QString() : preferred); !error.isEmpty()) return error;
    emit profilesChanged();
    return {};
}

QString ProfileManager::setDefault(const QString &uuid)
{
    const auto item = find(uuid);
    if (item.uuid.isEmpty()) return missingProfile();
    if (const auto error = validate(item); !error.isEmpty()) return error;
    if (preferred == uuid) return {};
    if (const auto error = commit(custom, uuid); !error.isEmpty()) return error;
    emit profilesChanged();
    return {};
}
}
