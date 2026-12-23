#include "updates/inc/updatefiles.hpp"
#include "updates/inc/update_limits.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <cerrno>
#include <sys/stat.h>
#endif

namespace {
const QString manifest = QStringLiteral("DroidPulse.files");
const QString executable = QStringLiteral("DroidPulse.exe");
using Files = QMap<QString, QByteArray>;
enum class Kind { Missing, Directory, File, Unsafe };

// QFileInfo::exists() alone would also report a dangling link as a missing file.
Kind kind(const QString &path)
{
#ifdef Q_OS_WIN
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    const auto attr = GetFileAttributesW(native.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        const auto err = GetLastError();
        return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND ? Kind::Missing : Kind::Unsafe;
    }
    if (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) return Kind::Unsafe;
    if (attr & FILE_ATTRIBUTE_DIRECTORY) return Kind::Directory;
    const auto handle = CreateFileW(native.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return Kind::Unsafe;
    BY_HANDLE_FILE_INFORMATION info{};
    const bool regular = GetFileInformationByHandle(handle, &info) && info.nNumberOfLinks == 1
        && !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
    CloseHandle(handle);
    return regular ? Kind::File : Kind::Unsafe;
#else
    struct stat s{};
    if (lstat(QFile::encodeName(path).constData(), &s))
        return errno == ENOENT ? Kind::Missing : Kind::Unsafe;
    if (S_ISDIR(s.st_mode)) return Kind::Directory;
    return S_ISREG(s.st_mode) && s.st_nlink == 1 ? Kind::File : Kind::Unsafe;
#endif
}

bool safeRoot(const QString &root)
{
    if (!QDir::isAbsolutePath(root) || QDir::cleanPath(root) != root || QDir(root).isRoot()) return false;
#ifdef Q_OS_WIN
    static const QRegularExpression localDrive(R"(\A[A-Za-z]:/)");
    if (!localDrive.match(root).hasMatch()) return false;
#endif
    QString path = root;
    while (!QDir(path).isRoot()) {
        if (kind(path) != Kind::Directory) return false;
        const auto parent = QFileInfo(path).path();
        if (parent == path) return false;
        path = parent;
    }
    return true;
}

bool validName(const QString &relative)
{
    static const QRegularExpression segment(R"(\A[\p{L}\p{M}\p{N}_.+() -]+\z)");
    static const QRegularExpression reserved(
        R"(\A(?:CON|PRN|AUX|NUL|COM[0-9¹²³]|LPT[0-9¹²³]) *(?:\.|\z))", QRegularExpression::CaseInsensitiveOption);
    for (const auto &part : relative.split('/')) {
        if (!segment.match(part).hasMatch() || reserved.match(part).hasMatch()
            || part.startsWith('.') || part.startsWith(' ') || part.endsWith('.') || part.endsWith(' '))
            return false;
    }
    return relative.compare(manifest, Qt::CaseInsensitive) != 0;
}

// Check every directory before entering it. A missing subtree is safe for the
// preflight, and created one directory at a time during the write phase.
bool parents(const QString &root, const QString &relative, QStringList *created = nullptr)
{
    if (kind(root) != Kind::Directory) return false;
    auto dir = root;
    for (auto pos = relative.indexOf('/'); pos >= 0; pos = relative.indexOf('/', pos + 1)) {
        dir = root + '/' + relative.left(pos);
        const auto type = kind(dir);
        if (type == Kind::Directory) continue;
        if (type != Kind::Missing) return false;
        if (!created) return true;
        if (!QDir().mkdir(dir)) return false;
        created->append(dir);
    }
    return true;
}

bool matches(const QString &root, const QString &relative, const QByteArray &digest)
{
    QFile file(root + '/' + relative);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return parents(root, relative) && kind(file.fileName()) == Kind::File
        && file.open(QIODevice::ReadOnly) && hash.addData(&file) && hash.result().toHex() == digest;
}

QString readManifest(const QString &root, Files &files)
{
    QFile file(root + '/' + manifest);
    if (kind(file.fileName()) != Kind::File || !file.open(QIODevice::ReadOnly) || file.size() > Updates::Limits::maxManifestBytes)
        return QCoreApplication::translate("UpdateFiles", "Не удалось открыть список файлов обновления %1").arg(file.fileName());
    const auto bytes = file.readAll();
    auto text = QString::fromUtf8(bytes);
    if (file.error() != QFileDevice::NoError || text.toUtf8() != bytes)
        return QCoreApplication::translate("UpdateFiles", "Неверная кодировка списка файлов %1").arg(file.fileName());
    text.replace("\r\n", "\n");
    if (text.endsWith('\n')) text.chop(1);
    static const QRegularExpression record(R"(\A([a-f0-9]{64})  (.+)\z)");
    QSet<QString> seen;
    for (const auto &line : text.split('\n')) {
        const auto match = record.match(line);
        const auto name = match.captured(2);
        const auto key = name.normalized(QString::NormalizationForm_C).toCaseFolded();
        if (!match.hasMatch() || !validName(name) || seen.contains(key))
            return QCoreApplication::translate("UpdateFiles", "Некорректный путь или повтор записи в %1").arg(file.fileName());
        seen.insert(key);
        files.insert(name, match.captured(1).toLatin1());
    }
    if (!files.contains(executable) || !files.contains("DroidPulse.version"))
        return QCoreApplication::translate("UpdateFiles", "В списке отсутствует DroidPulse.exe или DroidPulse.version.");
    files.insert(manifest, QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    for (auto it = files.cbegin(); it != files.cend(); ++it)
        if (!matches(root, it.key(), it.value()))
            return QCoreApplication::translate("UpdateFiles", "Не удалось подтвердить содержимое файла %1").arg(root + '/' + it.key());
    return {};
}

bool onlyListed(const QString &root, const Files &files)
{
    QStringList pending{QString()};
    while (!pending.isEmpty()) {
        const auto prefix = pending.takeLast();
        const auto names = QDir(root + '/' + prefix).entryList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const auto &name : names) {
            const auto relative = prefix + name;
            const auto type = kind(root + '/' + relative);
            if (type == Kind::Directory) pending.append(relative + '/');
            else if (type != Kind::File || !files.contains(relative)) return false;
        }
    }
    return true;
}
}

static QString preflight(const QString &dest, const QString &work, Files &old, Files &next)
{
    const auto source = work + "/DroidPulse", backup = work + "/backup";
    static const QRegularExpression stageName(R"(\A\.droidpulse-update-[A-Za-z0-9]{6}\z)");
    if (!safeRoot(dest) || QFileInfo(work).path() != dest
        || !stageName.match(QFileInfo(work).fileName()).hasMatch() || !safeRoot(work)
        || kind(source) != Kind::Directory || kind(backup) != Kind::Missing)
        return QCoreApplication::translate("UpdateFiles", "Проверьте папки программы и обновления. Нужна новая временная папка рядом с DroidPulse.exe.");

    if (const auto err = readManifest(dest, old); !err.isEmpty()) return err;
    if (const auto err = readManifest(source, next); !err.isEmpty()) return err;
    if (!onlyListed(source, next)) return QCoreApplication::translate("UpdateFiles", "В обновлении найдены файлы вне списка DroidPulse.files.");
    for (const auto &name : next.keys()) {
        if (old.contains(name)) continue;
        if (!parents(dest, name) || kind(dest + '/' + name) != Kind::Missing)
            return QCoreApplication::translate("UpdateFiles", "Обновление затронет посторонний файл или папку %1").arg(name);
    }
    return {};
}

QString Updates::checkFiles(const QString &target, const QString &stage)
{
    Files old, next;
    return preflight(QDir::fromNativeSeparators(target), QDir::fromNativeSeparators(stage), old, next);
}

QString Updates::replaceFiles(const QString &target, const QString &stage, const std::function<bool()> &restart)
{
    if (!restart) return QCoreApplication::translate("UpdateFiles", "Не задан перезапуск DroidPulse.");
    const auto dest = QDir::fromNativeSeparators(target);
    const auto work = QDir::fromNativeSeparators(stage);
    const auto source = work + "/DroidPulse", backup = work + "/backup";
    Files old, next;
    if (const auto err = preflight(dest, work, old, next); !err.isEmpty()) return err;
    if (!QDir().mkdir(backup)) return QCoreApplication::translate("UpdateFiles", "Не удалось создать папку для резервной копии.");

    // Both directories share a volume. Move only verified, previously managed
    // files. Remove the entry point first and install the new one last.
    QStringList moved, copied, created, backupDirs;
    auto rollback = [&](QString reason) {
        if (!safeRoot(dest) || !safeRoot(backup))
            return QCoreApplication::translate("UpdateFiles", "%1 Папки изменены, автоматический откат невозможен. Проверьте копию в %2").arg(reason, backup);
        bool ok = true;
        for (auto it = copied.crbegin(); it != copied.crend(); ++it)
            if (!matches(dest, *it, next.value(*it)) || !QFile::remove(dest + '/' + *it)) ok = false;
        for (auto it = created.crbegin(); it != created.crend(); ++it)
            if (safeRoot(*it)) QDir().rmdir(*it); // Never remove non-empty folders.
        for (auto it = moved.crbegin(); it != moved.crend(); ++it) {
            const auto file = dest + '/' + *it;
            if (!parents(dest, *it) || kind(file) != Kind::Missing
                || !matches(backup, *it, old.value(*it)) || !QFile::rename(backup + '/' + *it, file)) ok = false;
        }
        return ok ? QCoreApplication::translate("UpdateFiles", "%1 Предыдущая версия сохранена.").arg(reason)
                  : QCoreApplication::translate("UpdateFiles", "%1 Не удалось восстановить все файлы. Сохраните резервную копию в %2").arg(reason, backup);
    };
    auto originals = old.keys();
    originals.move(originals.indexOf(executable), 0);
    for (const auto &name : originals) {
        if (!matches(dest, name, old.value(name)) || !parents(backup, name, &backupDirs)
            || !QFile::rename(dest + '/' + name, backup + '/' + name))
            return rollback(QCoreApplication::translate("UpdateFiles", "Не удалось сохранить %1. Проверьте, закрыты ли все окна DroidPulse.").arg(name));
        moved.append(name);
    }
    auto incoming = next.keys();
    incoming.move(incoming.indexOf(executable), incoming.size() - 1);
    for (const auto &name : incoming) {
        const auto file = dest + '/' + name;
        if (!parents(dest, name, &created) || kind(file) != Kind::Missing
            || !matches(source, name, next.value(name)) || !QFile::copy(source + '/' + name, file))
            return rollback(QCoreApplication::translate("UpdateFiles", "Не удалось установить %1.").arg(name));
        copied.append(name);
        if (!matches(dest, name, next.value(name)))
            return rollback(QCoreApplication::translate("UpdateFiles", "Контрольная сумма файла %1 не совпала.").arg(name));
    }
    try {
        if (restart()) return {};
    } catch (...) {
        return rollback(QCoreApplication::translate("UpdateFiles", "Ошибка при перезапуске DroidPulse."));
    }
    return rollback(QCoreApplication::translate("UpdateFiles", "Не удалось запустить обновлённую версию DroidPulse."));
}
