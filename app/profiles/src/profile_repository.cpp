#include "profiles/inc/profile_repository.hpp"
#include "profiles/inc/profile_validator.hpp"
#include "core/inc/paths.hpp"
#include "core/inc/settings_keys.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QUuid>

namespace Lab {
namespace {
constexpr int currentVersion = 4;

QString invalidData(const QString &path)
{
    return QCoreApplication::translate("ProfileRepository", "Не удалось прочитать профили из %1. Проверьте формат и версию файла. Данные не изменены.").arg(QDir::toNativeSeparators(path));
}

QString writeError()
{
    return QCoreApplication::translate("EnvironmentProfile", "Не удалось записать профили среды.");
}

bool readFile(const QString &path, QByteArray &bytes)
{
    const QFileInfo info(path);
    if (info.isSymbolicLink() || info.isJunction()) return false;
    if (!info.exists()) {
        bytes.clear();
        return true;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    bytes = file.readAll();
    return !bytes.isEmpty() && file.error() == QFile::NoError;
}

QJsonObject encode(const Profile &p)
{
    return {{"uuid", p.uuid}, {"title", p.title}, {"avd", p.avd},
            {"imageId", p.imageId},
            {"options", QJsonObject::fromVariantMap(p.options)}, {"ramMiB", p.ramMiB},
            {"cores", p.cores}, {"width", p.inheritedWidth ? 0 : p.width},
            {"height", p.inheritedHeight ? 0 : p.height}, {"dpi", p.dpi},
            {"coldBoot", p.coldBoot}, {"logLevels", p.logLevels}, {"isolated", p.isolated}};
}

bool decode(QJsonObject object, int version, Profile &profile)
{
    profile.id = "custom";
    profile.uuid = object.value("uuid").toString();
    const QUuid id(profile.uuid);
    if (id.isNull() || profile.uuid != id.toString(QUuid::WithoutBraces)) return false;
    profile.title = object.value("title").toString();
    profile.avd = object.value("avd").toString();
    profile.options = object.value("options").toObject().toVariantMap();
    profile.ramMiB = object.value("ramMiB").toInt();
    profile.cores = object.value("cores").toInt();
    profile.width = object.value("width").toInt();
    profile.height = object.value("height").toInt();
    profile.dpi = object.value("dpi").toInt();
    profile.coldBoot = object.value("coldBoot").toBool();
    if (version == 1) {
        if (object.contains("logLevels")) return false;
        const int threshold = object.take("logLevel").toInt(-1);
        object.insert("logLevels", LogLevels::fromThreshold(threshold));
    }
    profile.logLevels = object.value("logLevels").toInt();
    if (!LogLevels::valid(profile.logLevels)) return false;
    if (version < 3) {
        if (object.contains("apiLevel") || object.contains("isolated")) return false;
        object.insert("apiLevel", 34);
        object.insert("isolated", profile.avd == Config::isolatedAvd);
    }
    if (version < 4) {
        if (object.contains("imageId")) return false;
        const auto mode = object.take("mode").toString();
        const auto api = object.take("apiLevel").toInt();
        object.insert("imageId", ImageCatalog::fromLegacy(mode, api));
    }
    profile.imageId = object.value("imageId").toString();
    if (!profile.image().valid()) return false;
    profile.isolated = object.value("isolated").toBool();
    // Отсутствующий ключ, другой тип или неизвестное поле не должны исчезнуть при следующей записи.
    return encode(profile) == object && ProfileValidator::optionsError(profile.options).isEmpty();
}

bool decodeDocument(const QByteArray &bytes, QList<Profile> &profiles, QString &preferred)
{
    const auto doc = QJsonDocument::fromJson(bytes).object();
    const auto version = doc.value("version").toInt();
    if (doc.size() != 3 || (version < 1 || version > currentVersion) ||
        !doc.value("defaultId").isString() || !doc.value("profiles").isArray()) return false;
    QSet<QString> ids{"minimal", "standard", "isolated", "integration", "current"};
    for (const auto &value : doc.value("profiles").toArray()) {
        Profile profile;
        if (!decode(value.toObject(), version, profile) || ids.contains(profile.uuid)) return false;
        profiles.append(profile);
        ids.insert(profile.uuid);
    }
    preferred = doc.value("defaultId").toString();
    return preferred.isEmpty() || ids.contains(preferred);
}
}

ProfileRepository::ProfileRepository(const QString &root) : directory(root) {}

QString ProfileRepository::load(QList<Profile> &profiles, QString &defaultUuid)
{
    const auto path = profilesPath(directory);
    if (!readFile(path, snapshot)) return invalidData(path);
    QList<Profile> loaded;
    QString selection;
    if (!snapshot.isEmpty()) {
        if (!decodeDocument(snapshot, loaded, selection)) return invalidData(path);
    } else {
        const auto ini = settingsPath(directory);
        const QSettings settings(ini, QSettings::IniFormat);
        const auto old = settings.value(SettingsKeys::environmentProfiles);
        if (settings.status() != QSettings::NoError) return invalidData(ini);
        if (!old.isValid()) return {};
        const auto doc = QJsonDocument::fromJson(old.toByteArray());
        if (!doc.isObject()) return invalidData(ini);
        const auto items = doc.object();
        for (auto it = items.constBegin(); it != items.constEnd(); ++it) {
            const auto source = it.value().toObject();
            if (source.size() != 3 || !source.value("avd").isString() ||
                !source.value("google").isBool() || !source.value("options").isObject()) return invalidData(ini);
            Profile p;
            p.id = "custom";
            p.uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
            p.title = it.key();
            p.avd = source.value("avd").toString();
            p.isolated = p.avd == Config::isolatedAvd;
            p.imageId = source.value("google").toBool() ? ImageCatalog::google34Id() : ImageCatalog::aosp34Id();
            p.options = source.value("options").toObject().toVariantMap();
            if (!ProfileValidator::optionsError(p.options).isEmpty()) return invalidData(ini);
            loaded.append(p);
        }
        // Даже пустой документ остаётся маркером переноса. Исходный ключ сохраняем для старых сборок.
        if (const auto error = save(loaded, {}); !error.isEmpty()) return error;
    }
    profiles = loaded;
    defaultUuid = selection;
    return {};
}

QString ProfileRepository::save(const QList<Profile> &profiles, const QString &defaultUuid)
{
    if (!QDir().mkpath(directory)) return writeError();
    const auto path = profilesPath(directory);
    QLockFile lock(path + ".lock");
    if (!lock.tryLock(0)) return writeError();
    QByteArray current;
    if (!readFile(path, current)) return invalidData(path);
    if (current != snapshot)
        return QCoreApplication::translate("ProfileRepository", "Профили были изменены в другом окне. Откройте настройки заново.");
    QJsonArray rows;
    for (const auto &profile : profiles) rows.append(encode(profile));
    const auto bytes = QJsonDocument(QJsonObject{{"version", currentVersion}, {"defaultId", defaultUuid}, {"profiles", rows}})
        .toJson(QJsonDocument::Indented);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) return writeError();
    snapshot = bytes;
    return {};
}
}
