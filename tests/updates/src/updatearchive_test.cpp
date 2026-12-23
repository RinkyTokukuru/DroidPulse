#include "updates/inc/updatearchive_test.hpp"

#include "updates/inc/updatearchive.hpp"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <zlib.h>

namespace {
struct Entry {
    QByteArray name;
    QByteArray data = "fixture";
    quint32 attributes = 0100644u << 16;
    QByteArray extra = {};
};

QList<Entry> contents()
{
    QList<Entry> result;
    for (const auto *name : {"DroidPulse.exe", "Qt6Core.dll", "Qt6Gui.dll", "Qt6Network.dll", "Qt6Sql.dll",
                             "Qt6Svg.dll", "Qt6Widgets.dll", "platforms/qwindows.dll",
                             "sqldrivers/qsqlite.dll", "tls/qschannelbackend.dll"})
        result.append(Entry{"DroidPulse/" + QByteArray(name)});
    result.append(Entry{"DroidPulse/DroidPulse.version", "1.2.3\r\n"});
    return result;
}

// Stored ZIP32 without directory records. Allows negative cases which cannot
// be represented as normal files on Windows.
QByteArray zip(const QList<Entry> &entries)
{
    QByteArray local, directory;
    QDataStream out(&local,QIODevice::WriteOnly), index(&directory,QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    index.setByteOrder(QDataStream::LittleEndian);
    for (const auto &e : entries) {
        const auto size = quint32(e.data.size());
        const auto crc = quint32(crc32(0, reinterpret_cast<const Bytef *>(e.data.constData()), size));
        index << quint32(0x02014b50) << quint16(0x0314);
        out << quint32(0x04034b50);
        for (auto *s : {&out, &index})
            *s << quint16(20) << quint16(0) << quint16(0) << quint32(0) << crc << size << size
               << quint16(e.name.size()) << quint16(e.extra.size());
        index << quint32(0) << quint16(0) << e.attributes << quint32(local.size() - 30);
        for (auto *s : {&out, &index}) {
            s->writeRawData(e.name.constData(), e.name.size());
            s->writeRawData(e.extra.constData(), e.extra.size());
        }
        out.writeRawData(e.data.constData(), e.data.size());
    }
    const auto offset = quint32(local.size());
    out.writeRawData(directory.constData(), directory.size());
    out << quint32(0x06054b50) << quint32(0) << quint16(entries.size()) << quint16(entries.size())
        << quint32(directory.size()) << offset << quint16(0);
    return local;
}

bool put(const QString &path, const QByteArray &data)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QFile file(path);
    return file.open(QIODevice::NewOnly | QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray get(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void reject(const QByteArray &data)
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto path = root.filePath("stage/update.zip");
    QVERIFY(put(path, data));
    const auto sentinel = root.filePath("existing.txt");
    QVERIFY(put(sentinel, "protected"));
    QVERIFY(!Updates::unpack(path, root.filePath("stage"), "1.2.3").isEmpty());
    QCOMPARE(get(path),data);
    QCOMPARE(get(sentinel),QByteArray("protected"));
    QCOMPARE(QDir(root.filePath("stage")).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
             QStringList{"update.zip"});
}
}

void ArchiveTest::stored()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto path = root.filePath("release.zip");
    auto files = contents();
    files.append(Entry{"DroidPulse/Qt-notices/ThirdPartySoftware_Listing.txt"});
    files.append(Entry{"DroidPulse/libstdc++-6.dll"});
    QVERIFY(put(path, zip(files)));
    QCOMPARE(Updates::unpack(path, root.path(), "1.2.3"), QString());
    for (const auto &e : files)
        QCOMPARE(get(root.filePath(QString::fromLatin1(e.name))), e.data);
    QVERIFY(!Updates::unpack(path, root.path(), "1.2.3").isEmpty());
    QCOMPARE(get(root.filePath("DroidPulse/DroidPulse.exe")),QByteArray("fixture"));
}

void ArchiveTest::windowsReleaseFormat()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto path = root.filePath("app.zip");
    const auto stage = root.filePath("empty stage");
    QVERIFY(QDir().mkpath(stage));
    auto files = contents();
    files.first().data = QByteArray(512 * 1024,'A');
    files.last().data = "1.2.3";
    for (const auto &e : files)
        QVERIFY(put(root.filePath(QString::fromLatin1(e.name)), e.data));
    const auto tar = QDir(qEnvironmentVariable("SystemRoot")).filePath("System32/tar.exe");
    QCOMPARE(QProcess::execute(tar, {"-a","-cf",path,"-C",root.path(),"DroidPulse"}),0);
    QCOMPARE(Updates::unpack(path, stage, "1.2.3"), QString());
    QCOMPARE(get(stage + "/DroidPulse/DroidPulse.exe"),files.first().data);
}

void ArchiveTest::invalidNames_data()
{
    QTest::addColumn<QByteArray>("entry");
    for (const QByteArray &name : QList<QByteArray>{
        "Other/file", "DroidPulse-extra/file", "DroidPulse/../../existing.txt", "DroidPulse/.//file", "DroidPulse//double",
        "DroidPulse/C:/outside", "DroidPulse/path\\..\\..\\existing.txt", "DroidPulse/AUX.log",
        "DroidPulse/COM1", "DroidPulse/PRN .dll", "DroidPulse/NUL.ext", "DroidPulse/ABC~1.DLL",
        "DroidPulse/name.", "DroidPulse/name ", "DroidPulse/x:alternate", "DroidPulse/DROIDPULSE.EXE",
        "DroidPulse/DroidPulse.exe", "DroidPulse/DroidPulse.exe/child", "DroidPulse/Platforms/file",
        "DroidPulse/platforms", "DroidPulse/app?.dll", "/DroidPulse/absolute"}) {
        QTest::newRow(name.constData()) << name;
    }
}

void ArchiveTest::invalidNames()
{
    QFETCH(QByteArray,entry);
    auto files = contents();
    files.append(Entry{entry});
    reject(zip(files));
}

void ArchiveTest::links()
{
    for (const auto &e : QList<Entry>{
            {"DroidPulse/symlink", "../outside", 0120777u << 16},
            {"DroidPulse/pipe", "", 0010666u << 16},
            {"DroidPulse/reparse", "", 0x0400u},
            {"DroidPulse/link", "", 0100644u << 16, QByteArray::fromHex("0d000000")}}) {
        auto files = contents();
        files.append(e);
        reject(zip(files));
    }
}

void ArchiveTest::integrityAndLimits()
{
    auto files = contents();
    auto damaged = zip(files);
    damaged[30] = 'Z'; // central and local names disagree
    reject(damaged);
    damaged = zip(files);
    damaged[30 + files.first().name.size()] = 'X'; // CRC
    reject(damaged);
    reject(damaged.chopped(1));
    reject("not a ZIP");
    auto oversized = zip(files);
    const auto index = qFromLittleEndian<quint32>(oversized.constData() + oversized.size() - 6);
    qToLittleEndian<quint16>(8, oversized.data() + index + 10);
    qToLittleEndian<quint32>(0x7fffffffu, oversized.data() + index + 24);
    reject(oversized);
    for (const auto &wrong : {"1.2.30", "1.2.3\n1.2.3", "v1.2.3", "", "1.2.3 "}) {
        files.last().data = wrong;
        reject(zip(files));
    }
    files = contents();
    files.removeLast();
    reject(zip(files));
    files = contents();
    files.removeFirst();
    reject(zip(files));
    files = contents();
    files.removeAt(8);
    reject(zip(files));
}

void ArchiveTest::archiveSizeLimit()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto path = root.filePath("oversize.zip");
    QFile file(path);
    QVERIFY(file.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    QVERIFY(file.resize(128 * 1024 * 1024 + 1));
    file.close();
    QCOMPARE(Updates::unpack(path, root.path(), "1.2.3"), QStringLiteral("Размер архива обновления превышает 128 МиБ."));
    QVERIFY(!QFileInfo::exists(root.filePath("DroidPulse")));
}

void ArchiveTest::stagedReleaseIfProvided()
{
    const auto path = qEnvironmentVariable("APKLAB_TEST_RELEASE_ZIP");
    if (path.isEmpty()) QSKIP("Set APKLAB_TEST_RELEASE_ZIP and APKLAB_TEST_RELEASE_VERSION to validate a build");
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QCOMPARE(Updates::unpack(path,root.path(),qEnvironmentVariable("APKLAB_TEST_RELEASE_VERSION")), QString());
}

QTEST_GUILESS_MAIN(ArchiveTest)
