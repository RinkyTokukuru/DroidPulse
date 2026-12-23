#include "setup/inc/system_image_manager.hpp"
#include "core/inc/paths.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSet>
#include <QUuid>

namespace Lab {
namespace {
constexpr auto receipt = ".droidpulse-image.json";

bool linked(const QFileInfo &info)
{
    return info.isSymbolicLink() || info.isJunction() || info.isShortcut();
}

QString changed()
{
    return QCoreApplication::translate("SystemImageManager", "Состав файлов изменился. Проверьте SDK и обновите список.");
}

QString dependent(const QString &name)
{
    return QCoreApplication::translate("SystemImageManager", "Образ нужен устройству %1. Удаление недоступно.").arg(name);
}

// В опись входят и пустые каталоги. Дополнительные пользовательские файлы не удаляются.
bool inventory(const QString &root, const QString &prefix, QJsonObject &entries, qint64 &bytes)
{
    const QDir folder(root + "/" + prefix);
    if (!folder.isReadable() || prefix.count('/') > 32) return false;
    const auto files = folder.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const auto &file : files) {
        if (linked(file) || !file.isReadable()) return false;
        const auto key = prefix + file.fileName();
        if (file.isDir()) {
            entries.insert(key + "/", true);
            if (!inventory(root, key + "/", entries, bytes)) return false;
        } else if (file.isFile()) {
            if (key == receipt) continue;
            entries.insert(key, QString::number(file.size()) + ":" + QString::number(file.lastModified().toMSecsSinceEpoch()));
            bytes += file.size();
        } else return false;
    }
    return true;
}

QJsonObject recordData(const AndroidImage &image, int revision, const QJsonObject &entries)
{
    // В описях формата 1 пакет обозначен путём в SDK, ревизия может быть старше каталога.
    return {{"format", 1}, {"package", image.target()}, {"revision", revision}, {"entries", entries}};
}

int readReceipt(const QString &dir, const AndroidImage &image, const QJsonObject &entries)
{
    QFile file(dir + "/" + receipt);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 2 * 1024 * 1024) return 0;
    const auto data = QJsonDocument::fromJson(file.readAll()).object();
    const auto revision = data.value("revision").toInt();
    return revision > 0 && data == recordData(image, revision, entries) ? revision : 0;
}

QString property(const QString &fileName, const QString &name)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) return {};
    while (!file.atEnd()) {
        const auto line = QString::fromUtf8(file.readLine());
        const auto eq = line.indexOf('=');
        if (eq > 0 && line.first(eq).trimmed() == name) return line.mid(eq + 1).trimmed();
    }
    return {};
}

// Учитываем записи с внешним path=, отдельные *.avd и ранее настроенный стандартный каталог.
void checkDevices(const Config &cfg, const AndroidImage &image, ImageStatus &state, AvdGuard &guard)
{
    const auto unknown = QCoreApplication::translate("SystemImageManager", "Не удалось проверить зависимости AVD. Проверьте файлы виртуальных устройств.");
    QSet<QString> homes{cfg.avd, defaultAvdPath()};
    const auto external = qEnvironmentVariable("ANDROID_AVD_HOME");
    if (!external.isEmpty()) homes.insert(QDir::fromNativeSeparators(external));
    QSet<QString> devices;
    for (const auto &home : homes) {
        if (home.isEmpty()) continue;
        QDir dir(home);
        if (!SystemImageManager::safePath(home) || (dir.exists() && !dir.isReadable())) {
            state.block = unknown;
            return;
        }
        const auto indexes = dir.entryInfoList({"*.ini"}, QDir::Files | QDir::System | QDir::Hidden);
        for (const auto &index : indexes) {
            if (linked(index) || !index.isReadable()) { state.block = unknown; return; }
            const auto path = QDir::fromNativeSeparators(property(index.filePath(), "path"));
            devices.insert(dir.absoluteFilePath(path.isEmpty() ? index.completeBaseName() + ".avd" : path));
        }
        const auto folders = dir.entryInfoList({"*.avd"}, QDir::Dirs | QDir::Hidden | QDir::System);
        for (const auto &folder : folders) devices.insert(folder.absoluteFilePath());
    }
    for (const auto &path : devices) {
        const QDir avd(path);
        const auto file = avd.filePath("config.ini");
        if (!SystemImageManager::safePath(file)) { state.block = unknown; return; }
        const auto location = QDir::fromNativeSeparators(property(file, "image.sysdir.1"));
        if (location.isEmpty()) { state.block = unknown; return; }
        const auto clean = QDir::cleanPath(location);
        if (clean.compare(image.target(), Qt::CaseInsensitive) &&
            !clean.endsWith("/" + image.target(), Qt::CaseInsensitive)) continue;
        state.device = QFileInfo(path).completeBaseName();
        if (!guard.tryLock(path)) {
            state.block = QCoreApplication::translate("SystemImageManager", "Остановите устройство %1 перед обновлением образа.").arg(state.device);
            return;
        }
    }
}
}

QString SystemImageManager::detach(const Config &cfg, const QString &prepared)
{
    const auto &image = cfg.image();
    if (!image.valid() || !SystemImageManager::safePath(cfg.sdk + "/.droidpulse-images.lock") ||
        QDir::cleanPath(cfg.sdk) != defaultSdkPath()) return changed();
    QLockFile lock(cfg.sdk + "/.droidpulse-images.lock");
    if (!lock.tryLock(0)) return QCoreApplication::translate("SystemImageManager", "Другая операция с образами ещё не завершена.");
    AvdGuard guard;
    const auto state = inspect(cfg, guard);
    if (!state.block.isEmpty()) return state.block;
    if (!state.managed || !state.installed) return changed();
    const auto target = cfg.imageDir();
    if (prepared.isEmpty()) {
        if (!state.device.isEmpty()) return dependent(state.device);
    } else {
        const QDir parent(QFileInfo(prepared).absolutePath());
        if (state.revision >= image.revision || !SystemImageManager::safePath(prepared) ||
            QDir::cleanPath(prepared) != prepared || !prepared.startsWith(cfg.sdk + "/.apk-lab-sdk-") ||
            QDir(cfg.sdk).relativeFilePath(prepared).count('/') != 2 || !prepared.endsWith("/out/" + image.abi) ||
            parent.dirName() != "out" || !image.complete(prepared)) return changed();
        QJsonObject entries;
        qint64 bytes = 0;
        if (!inventory(prepared, {}, entries, bytes) || readReceipt(prepared, image, entries) != image.revision)
            return changed();
    }
    const auto old = cfg.sdk + "/.droidpulse-backup-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!QDir().rename(target, old)) return changed();
    const auto restore = [&] {
        if (QDir().rename(old, target)) return changed();
        return QCoreApplication::translate("SystemImageManager", "Не удалось вернуть предыдущий образ. Резервная копия сохранена в %1.").arg(QDir::toNativeSeparators(old));
    };
    QJsonObject entries;
    qint64 bytes = 0;
    if (!SystemImageManager::safePath(old) || !inventory(old, {}, entries, bytes) ||
        readReceipt(old, image, entries) != state.revision) return restore();
    if (!prepared.isEmpty() && !QDir().rename(prepared, target)) return restore();

    // Удаляем только проверенные имена. Неизвестные файлы сохранятся в резервном каталоге.
    const auto leftover = QCoreApplication::translate("SystemImageManager", "Не удалось полностью убрать резервную копию %1.").arg(QDir::toNativeSeparators(old));
    auto paths = entries.keys();
    for (auto it = paths.crbegin(); it != paths.crend(); ++it) {
        const auto path = old + "/" + *it;
        if (!SystemImageManager::safePath(path) ||
            !(it->endsWith('/') ? QDir().rmdir(path) : QFile::remove(path))) return leftover;
    }
    if (!QFile::remove(old + "/" + receipt) || !QDir().rmdir(old)) return leftover;
    return {};
}

bool SystemImageManager::safePath(const QString &path)
{
    const auto clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    if (!QDir::isAbsolutePath(clean) || clean.startsWith("//")) return false;
    for (auto current = clean; !QDir(current).isRoot(); ) {
        const QFileInfo item(current);
        if (linked(item)) return false;
        const auto parent = item.absolutePath();
        if (parent == current) return false;
        current = parent;
    }
    return true;
}

bool SystemImageManager::record(const QString &dir, const AndroidImage &image)
{
    QJsonObject entries;
    qint64 bytes = 0;
    if (!safePath(dir) || !inventory(dir, {}, entries, bytes) || !image.complete(dir)) return false;
    QFile file(dir + "/" + receipt);
    const auto data = QJsonDocument(recordData(image, image.revision, entries)).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(data) == data.size() && file.flush();
}

ImageStatus SystemImageManager::inspect(const Config &cfg)
{
    AvdGuard guard;
    return inspect(cfg, guard);
}

ImageStatus SystemImageManager::inspect(const Config &cfg, AvdGuard &guard)
{
    ImageStatus state;
    const auto &image = cfg.image();
    if (!image.valid()) {
        state.block = QCoreApplication::translate("SdkInstaller", "Этот образ Android не поддерживается.");
        return state;
    }
    const auto dir = cfg.imageDir();
    if (!safePath(dir)) {
        state.block = QCoreApplication::translate("SystemImageManager", "Проверьте путь к SDK. Управление образами по ссылкам недоступно.");
        return state;
    }
    if (QDir::cleanPath(cfg.sdk) != defaultSdkPath())
        state.block = QCoreApplication::translate("SystemImageManager", "Внешний SDK доступен только для просмотра. Используйте его менеджер пакетов.");
    state.present = QFileInfo::exists(dir);
    if (!state.present) return state;
    QJsonObject entries;
    if (!inventory(dir, {}, entries, state.bytes) || !image.complete(dir)) {
        state.block = QCoreApplication::translate("SystemImageManager", "Образ неполный или содержит ссылки. Существующие файлы сохранены.");
        return state;
    }
    state.installed = true;
    state.revision = readReceipt(dir, image, entries);
    if (!state.revision) {
        state.revision = property(dir + "/source.properties", "Pkg.Revision").section('.', 0, 0).toInt();
        if (state.block.isEmpty()) state.block = QCoreApplication::translate("SystemImageManager", "Образ можно использовать. Изменять можно только образы с подтверждённой установкой DroidPulse.");
        return state;
    }
    if (state.block.isEmpty()) {
        state.managed = true;
        checkDevices(cfg, image, state, guard);
    }
    return state;
}

QString SystemImageManager::remove(const Config &cfg) { return detach(cfg, {}); }
QString SystemImageManager::replace(const Config &cfg, const QString &prepared) { return detach(cfg, prepared); }
}
