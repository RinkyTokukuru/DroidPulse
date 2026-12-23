#include "updates/inc/updatearchive.hpp"
#include "updates/inc/update_limits.hpp"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <zlib.h>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace Updates {
namespace {
const QString packageRoot = QStringLiteral("DroidPulse");
const QString packagePrefix = packageRoot + '/';

void checkTime(const QDeadlineTimer &limit)
{
    if (limit.hasExpired()) throw QCoreApplication::translate("UpdateArchive", "Распаковка обновления заняла больше двух минут.");
}

void require(bool valid)
{
    if (!valid) throw QCoreApplication::translate("UpdateArchive", "Повреждён ZIP обновления или формат архива не поддерживается.");
}

QByteArrayView slice(QByteArrayView bytes, qsizetype at, qsizetype size)
{
    require(at >= 0 && at <= bytes.size() && size >= 0 && size <= bytes.size() - at);
    return bytes.sliced(at, size);
}

quint16 u16(QByteArrayView bytes, qsizetype at)
{
    return qFromLittleEndian<quint16>(slice(bytes, at, 2).data());
}

quint32 u32(QByteArrayView bytes, qsizetype at)
{
    return qFromLittleEndian<quint32>(slice(bytes, at, 4).data());
}

// Accept only the metadata that can occur in the Windows release ZIP.
// In particular, Unix link targets, alternate names and ZIP64 are not accepted.
void checkExtras(QByteArrayView extra)
{
    while (!extra.isEmpty()) {
        const auto id = u16(extra, 0);
        const auto size = u16(extra, 2);
        require(id == 0x5455 || id == 0x7875 || id == 0x000a); // timestamps, UID/GID, NTFS times
        require(extra.size() >= 4 + size);
        extra = extra.sliced(4 + size);
    }
}

struct Member {
    QString name;
    quint16 flags, method;
    quint32 crc, packed, size;
    qsizetype offset;
    QByteArrayView data;
};

class Names {
public:
    void add(const QString &name)
    {
        if (!name.startsWith(packagePrefix) || name.size() > Limits::maxNameLength || name.count('/') > Limits::maxSeparators)
            throw QCoreApplication::translate("UpdateArchive", "В обновлении обнаружен путь вне папки DroidPulse или слишком длинное имя.");
        static const QRegularExpression allowed(R"(\A[A-Za-z0-9_-][A-Za-z0-9_+ .-]*\z)");
        static const QRegularExpression device(R"(\A(?:CON|AUX|PRN|NUL|COM[0-9]|LPT[0-9]) *(?:\.|\z))",
                                                QRegularExpression::CaseInsensitiveOption);
        // Every directory, even an implicit one, must keep the same spelling.
        // Ban alternate streams, backslashes, short-name aliases (~), devices,
        // ambiguous trailing spaces/dots and non-ASCII Windows case aliases.
        qsizetype begin = 0;
        while (begin < name.size()) {
            const auto slash = name.indexOf('/', begin);
            const bool folder = slash >= 0;
            const auto end = folder ? slash : name.size();
            const auto part = name.mid(begin, end - begin);
            if (!allowed.match(part).hasMatch() || device.match(part).hasMatch()
                || part.endsWith('.') || part.endsWith(' '))
                throw QCoreApplication::translate("UpdateArchive", "Обновление содержит недопустимое имя файла Windows.");
            const auto spelling = name.left(end + int(folder));
            const auto key = name.left(end).toLower();
            if (seen.contains(key) && seen.value(key) != spelling)
                throw QCoreApplication::translate("UpdateArchive", "В обновлении конфликтуют имена файлов или папок.");
            seen.insert(key, spelling);
            begin = end + 1;
        }
        if (entries.contains(name)) throw QCoreApplication::translate("UpdateArchive", "В обновлении повторяется имя файла или папки.");
        entries.insert(name);
    }
private:
    QHash<QString, QString> seen;
    QSet<QString> entries;
};

void checkLocal(Member &item, QByteArrayView record)
{
    require(u32(record, 0) == 0x04034b50 && u16(record, 6) == item.flags && u16(record, 8) == item.method);
    const auto nameLength = u16(record, 26);
    const auto extraLength = u16(record, 28);
    require(slice(record, 30, nameLength) == item.name.toLatin1());
    checkExtras(slice(record, 30 + nameLength, extraLength));
    const auto start = 30 + nameLength + extraLength;
    item.data = slice(record, start, item.packed);
    auto tail = record.sliced(start + item.packed);

    // bsdtar streams the data before writing the final CRC and lengths.
    const bool streamed = item.flags & 8;
    const auto field = [streamed](quint32 local, quint32 actual) {
        return local == actual || (streamed && local == 0);
    };
    require(field(u32(record, 14), item.crc) && field(u32(record, 18), item.packed)
            && field(u32(record, 22), item.size));
    if (streamed) {
        if (tail.size() == 16 && u32(tail, 0) == 0x08074b50) tail = tail.sliced(4);
        require(tail.size() == 12 && u32(tail, 0) == item.crc
                && u32(tail, 4) == item.packed && u32(tail, 8) == item.size);
    } else {
        require(tail.isEmpty());
    }
}

QList<Member> inspect(QByteArrayView zip, const QDeadlineTimer &limit)
{
    // One disk, no archive comment or prepended data, ordinary ZIP32.
    const auto end = slice(zip, zip.size() - 22, 22);
    const auto count = u16(end, 10);
    const qsizetype central = u32(end, 16);
    require(u32(end, 0) == 0x06054b50 && u32(end, 4) == 0 && u16(end, 8) == count
            && count && count <= Limits::maxEntries && !u16(end, 20)
            && central + u32(end, 12) == zip.size() - 22);
    auto dir = slice(zip, central, u32(end, 12));
    QList<Member> items;
    Names names;
    QSet<QString> files;
    qsizetype total = 0;
    for (int i = 0; i < count; ++i) {
        checkTime(limit);
        require(u32(dir, 0) == 0x02014b50 && u16(dir, 34) == 0);
        const auto length = u16(dir, 28);
        const auto extraLength = u16(dir, 30);
        const auto commentLength = u16(dir, 32);
        Member item{QString::fromLatin1(slice(dir, 46, length)), u16(dir, 8), u16(dir, 10),
                    u32(dir, 16), u32(dir, 20), u32(dir, 24), u32(dir, 42), {}};
        names.add(item.name);
        require((item.flags & ~0x080e) == 0 && (item.method == 0 || item.method == 8));
        if (item.method == 0) require(item.size == item.packed);
        const auto attrs = u32(dir, 38);
        const auto type = (attrs >> 16) & 0170000;
        const bool folder = item.name.endsWith('/');
        // Only plain files/directories. No pipes, symlinks, devices or reparse points.
        if ((type && type != (folder ? 0040000 : 0100000)) || (attrs & 0x0448)
            || ((attrs & 0x10) && !folder))
            throw QCoreApplication::translate("UpdateArchive", "Ссылки и специальные файлы в обновлении запрещены.");
        if (folder) require(!item.size && !item.packed && !item.crc && !item.method);
        else if (item.size) files.insert(item.name);
        total += item.size;
        if (item.size > Limits::maxFileBytes || total > Limits::maxTotalBytes)
            throw QCoreApplication::translate("UpdateArchive", "Обновление превышает допустимый размер после распаковки.");
        if (item.name == packagePrefix + "DroidPulse.version") require(item.size <= Limits::maxVersionBytes);
        checkExtras(slice(dir, 46 + length, extraLength));
        const auto next = 46 + length + extraLength + commentLength;
        require(next <= dir.size());
        dir = dir.sliced(next);
        items.append(item);
    }
    require(dir.isEmpty());
    for (const auto *file : {"DroidPulse.exe", "DroidPulse.version", "Qt6Core.dll", "Qt6Gui.dll", "Qt6Network.dll",
                             "Qt6Sql.dll", "Qt6Svg.dll", "Qt6Widgets.dll", "platforms/qwindows.dll",
                             "sqldrivers/qsqlite.dll", "tls/qschannelbackend.dll"}) {
        if (!files.contains(packagePrefix + QString::fromLatin1(file)))
            throw QCoreApplication::translate("UpdateArchive", "В обновлении отсутствует или пуст файл %1.").arg(QString::fromLatin1(file));
    }
    std::sort(items.begin(), items.end(), [](const Member &a, const Member &b) { return a.offset < b.offset; });
    require(items.first().offset == 0);
    for (qsizetype i = 0; i < items.size(); ++i) {
        const auto next = i + 1 < items.size() ? items.at(i + 1).offset : central;
        checkLocal(items[i], slice(zip, items.at(i).offset, next - items.at(i).offset));
    }
    return items;
}

void extract(const Member &item, QFile &file, const QDeadlineTimer &limit)
{
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        throw QCoreApplication::translate("UpdateArchive", "Не удалось создать файл %1.").arg(item.name);
    quint32 written = 0;
    uLong checksum = crc32(0, Z_NULL, 0);
    auto write = [&](const char *bytes, quint32 length) {
        checkTime(limit);
        require(length <= item.size - written);
        if (file.write(bytes, length) != length)
            throw QCoreApplication::translate("UpdateArchive", "Ошибка записи обновления. Проверьте свободное место.");
        checksum = crc32(checksum, reinterpret_cast<const Bytef *>(bytes), length);
        written += length;
    };
    if (item.method == 0) {
        while (written < item.size)
            write(item.data.data() + written, qMin<quint32>(item.size - written, Limits::extractBlockBytes));
    } else {
        z_stream z{};
        require(inflateInit2(&z, -MAX_WBITS) == Z_OK);
        const auto cleanup = qScopeGuard([&] { inflateEnd(&z); });
        z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(item.data.data()));
        z.avail_in = item.packed;
        std::array<char, Limits::extractBlockBytes> output;
        for (;;) {
            z.next_out = reinterpret_cast<Bytef *>(output.data());
            z.avail_out = output.size();
            const auto status = inflate(&z, Z_NO_FLUSH);
            require(status == Z_OK || status == Z_STREAM_END);
            write(output.data(), output.size() - z.avail_out);
            if (status == Z_STREAM_END) break;
        }
        require(z.avail_in == 0);
    }
    require(written == item.size && checksum == item.crc);
    if (!file.flush()) throw QCoreApplication::translate("UpdateArchive", "Ошибка сохранения обновления на диске.");
}

bool plainDirectory(const QString &path)
{
#ifdef Q_OS_WIN
    const auto attrs = GetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()));
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)
        && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    const QFileInfo info(path);
    return info.isDir() && !info.isSymLink();
#endif
}

void unpackChecked(const QString &archivePath, const QString &stageDir, const QString &version)
{
    const QDeadlineTimer limit(Limits::unpackDeadlineMs);
    static const QRegularExpression format(R"(\A[0-9]+\.[0-9]+\.[0-9]+\z)");
    if (!format.match(version).hasMatch()) throw QCoreApplication::translate("UpdateArchive", "Недопустимый номер версии обновления.");
    const QDir stage(stageDir);
    const QFileInfo archive(archivePath);
    if (!stage.isAbsolute() || stage.isRoot() || !plainDirectory(stage.absolutePath())
        || !archive.isAbsolute() || !archive.isFile() || archive.isSymLink())
        throw QCoreApplication::translate("UpdateArchive", "Недопустимый путь к архиву или временной папке обновления.");
    const auto entries = stage.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    if (!entries.isEmpty() && (entries.size() != 1 || entries.first() != archive))
        throw QCoreApplication::translate("UpdateArchive", "Для обновления нужна отдельная временная папка.");
    QFile input(archivePath);
    if (!input.open(QIODevice::ReadOnly)) throw QCoreApplication::translate("UpdateArchive", "Не удалось прочитать ZIP обновления.");
    const auto bytes = input.size();
    if (bytes > Limits::maxArchiveBytes)
        throw QCoreApplication::translate("UpdateArchive", "Размер архива обновления превышает %1 МиБ.")
            .arg(Limits::maxArchiveBytes / Limits::MiB);
    require(bytes >= 22);
    const auto zip = input.read(bytes);
    require(zip.size() == bytes && input.atEnd());
    const auto items = inspect(zip, limit);

    // Never ask an archiver to apply paths, links, metadata or permissions.
    // Publish the directory only after every regular file and its CRC pass.
    QTemporaryDir work(stage.filePath(".unpack-XXXXXX"));
    if (!work.isValid()) throw QCoreApplication::translate("UpdateArchive", "Не удалось создать временную папку обновления.");
    QSet<QString> created;
    for (const auto &item : items) {
        checkTime(limit);
        const auto relative = item.name.mid(packagePrefix.size());
        QString dir = work.path();
        if (!plainDirectory(dir)) throw QCoreApplication::translate("UpdateArchive", "Временная папка обновления недоступна.");
        const auto parent = relative.left(relative.lastIndexOf('/') + 1);
        for (const auto &part : parent.split('/', Qt::SkipEmptyParts)) {
            dir += '/' + part;
            if (!created.contains(dir)) {
                if (!QDir().mkdir(dir)) throw QCoreApplication::translate("UpdateArchive", "Не удалось создать папку для %1.").arg(item.name);
                created.insert(dir);
            }
            if (!plainDirectory(dir)) throw QCoreApplication::translate("UpdateArchive", "Обнаружена недопустимая ссылка в папке обновления.");
        }
        if (item.name.endsWith('/')) continue;
        QFile file(work.filePath(relative));
        extract(item, file, limit);
    }
    QFile marker(work.filePath("DroidPulse.version"));
    if (!marker.open(QIODevice::ReadOnly)) throw QCoreApplication::translate("UpdateArchive", "Не удалось проверить версию обновления.");
    const auto actual = marker.read(Limits::maxVersionBytes + 1);
    marker.close();
    const auto expected = version.toLatin1();
    if (actual != expected && actual != expected + '\n' && actual != expected + "\r\n")
        throw QCoreApplication::translate("UpdateArchive", "Версия в DroidPulse.version не совпадает с версией выпуска %1.").arg(version);
    checkTime(limit);
    if (!QDir().rename(work.path(), stage.filePath(packageRoot)))
        throw QCoreApplication::translate("UpdateArchive", "Не удалось разместить проверенные файлы обновления.");
    work.setAutoRemove(false);
}
} // namespace

QString unpack(const QString &archivePath, const QString &stageDir, const QString &version)
{
    try {
        unpackChecked(archivePath, stageDir, version);
        return {};
    } catch (const QString &error) {
        return error;
    } catch (...) {
        return QCoreApplication::translate("UpdateArchive", "Не удалось распаковать обновление.");
    }
}
} // namespace Updates
