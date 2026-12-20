#include "updatefiles.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QTemporaryDir>
#include <QTest>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <unistd.h>
#endif

namespace {
bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).path()) && file.open(QIODevice::WriteOnly)
        && file.write(data) == data.size() && file.flush();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray line(const QByteArray &data, const QString &name)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() + "  " + name.toUtf8() + "\n";
}

bool package(const QString &root, bool incoming)
{
    const QByteArray version = incoming ? "2.0" : "1.0";
    const QMap<QString, QByteArray> files = {
        {"DroidPulse.version", version}, {"DroidPulse.exe", "exe-" + version},
        {"plugins/libstdc++-6.dll", "library-" + version},
        {incoming ? "new/sub/документ.txt" : "plugins/old.dll", "unique-" + version}
    };
    QByteArray manifest;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        if (!writeFile(root + '/' + it.key(), it.value())) return false;
        manifest += line(it.value(), it.key());
    }
    if (incoming) manifest.replace("\n", "\r\n");
    return writeFile(root + "/DroidPulse.files", manifest);
}

struct Fixture {
    QTemporaryDir tmp;
    const QString target = tmp.filePath("Копия DroidPulse");
    const QString stage = target + "/.droidpulse-update-a0Z834";
    const QString source = stage + "/DroidPulse";
    const QString backup = stage + "/backup";
    bool setup() const
    {
        return tmp.isValid() && package(target, false) && package(source, true)
            && writeFile(target + "/plugins/notes.txt", "keep")
            && writeFile(target + "/.projecthub/foreign.txt", "test");
    }
    bool unchanged() const
    {
        return readFile(target + "/DroidPulse.exe") == "exe-1.0"
            && readFile(target + "/plugins/old.dll") == "unique-1.0"
            && readFile(target + "/plugins/notes.txt") == "keep"
            && readFile(target + "/.projecthub/foreign.txt") == "test";
    }
};
}

class UpdateFilesTest : public QObject {
    Q_OBJECT
private slots:
    void successfulReplacement()
    {
        Fixture f;
        QVERIFY(f.setup());
        const auto oldList = readFile(f.target + "/DroidPulse.files");
        const auto newList = readFile(f.source + "/DroidPulse.files");
        int calls = 0;
        const auto result = Updates::replaceFiles(f.target, f.stage, [&] {
            ++calls;
            return readFile(f.target + "/DroidPulse.exe") == "exe-2.0"
                && readFile(f.target + "/DroidPulse.files") == newList;
        });
        QVERIFY2(result.isEmpty(), qPrintable(result));
        QCOMPARE(calls, 1);
        QCOMPARE(readFile(f.target + "/DroidPulse.version"), "2.0");
        QCOMPARE(readFile(f.target + "/new/sub/документ.txt"), "unique-2.0");
        QCOMPARE(readFile(f.target + "/plugins/libstdc++-6.dll"), "library-2.0");
        QVERIFY(!QFileInfo::exists(f.target + "/plugins/old.dll"));
        QCOMPARE(readFile(f.target + "/plugins/notes.txt"), "keep");
        QCOMPARE(readFile(f.target + "/.projecthub/foreign.txt"), "test");
        QCOMPARE(readFile(f.source + "/DroidPulse.exe"), "exe-2.0");
        QCOMPARE(readFile(f.backup + "/DroidPulse.exe"), "exe-1.0");
        QCOMPARE(readFile(f.backup + "/plugins/old.dll"), "unique-1.0");
        QCOMPARE(readFile(f.backup + "/DroidPulse.files"), oldList);
        QVERIFY(!QFileInfo::exists(f.backup + "/plugins/notes.txt"));
    }

    void restartFailure()
    {
        for (bool throws : {false,true}) {
            Fixture f;
            QVERIFY(f.setup());
            const auto oldList = readFile(f.target + "/DroidPulse.files");
            bool called = false;
            const auto error = Updates::replaceFiles(f.target, f.stage, [&] {
                called = true;
                if (throws) throw 1;
                return false;
            });
            QVERIFY(!error.isEmpty());
            QVERIFY(called);
            QVERIFY(f.unchanged());
            QCOMPARE(readFile(f.target + "/DroidPulse.files"), oldList);
            QCOMPARE(readFile(f.target + "/DroidPulse.version"), "1.0");
            QCOMPARE(readFile(f.target + "/plugins/libstdc++-6.dll"), "library-1.0");
            QVERIFY(!QFileInfo::exists(f.target + "/new"));
        }
    }

    void refusesUnsafeInputs_data()
    {
        QTest::addColumn<QString>("mode");
        for (auto name : {"modified-old","modified-new","user-file","unlisted","backup","invalid-stage",
                          "traversal","absolute","case-alias","duplicate","stream","reserved","dot","bad-hash"})
            QTest::newRow(name) << QString::fromLatin1(name);
    }

    void refusesUnsafeInputs()
    {
        QFETCH(QString,mode);
        Fixture f;
        QVERIFY(f.setup());
        auto stage = f.stage;
        const auto manifest = f.source + "/DroidPulse.files";
        const auto list = readFile(manifest);
        if (mode == "modified-old") {
            QVERIFY(writeFile(f.target + "/DroidPulse.version", "edited"));
        } else if (mode == "modified-new") {
            QVERIFY(writeFile(f.source + "/DroidPulse.exe", "edited"));
        } else if (mode == "user-file") {
            QVERIFY(writeFile(f.target + "/new/sub/документ.txt", "private"));
        } else if (mode == "unlisted") {
            QVERIFY(writeFile(f.source + "/unknown.dll", "extra"));
        } else if (mode == "backup") {
            QVERIFY(writeFile(f.backup + "/test.txt", "keep"));
        } else if (mode == "invalid-stage") {
            stage = f.tmp.filePath(".droidpulse-update-123456");
            QVERIFY(package(stage + "/DroidPulse", true));
        } else if (mode == "bad-hash") {
            QVERIFY(writeFile(manifest, list.mid(1)));
        } else {
            const QMap<QString,QString> paths{
                {"traversal","../DroidPulse.exe"}, {"absolute","C:/temp/file.exe"},
                {"case-alias","DROIDPULSE.EXE"}, {"duplicate","DroidPulse.exe"},
                {"stream","DroidPulse.exe:extra"}, {"reserved","con.txt"}, {"dot","DroidPulse.exe."}
            };
            QVERIFY(writeFile(manifest, list + line("exe-2.0", paths.value(mode))));
        }
        bool called = false;
        const auto error = Updates::replaceFiles(f.target, stage, [&] { called = true; return true; });
        QVERIFY(!error.isEmpty());
        QVERIFY(!called);
        QVERIFY(f.unchanged());
        if (mode == "user-file") QCOMPARE(readFile(f.target + "/new/sub/документ.txt"), "private");
        if (mode == "modified-old") QCOMPARE(readFile(f.target + "/DroidPulse.version"), "edited");
        if (mode == "backup") QCOMPARE(readFile(f.backup + "/test.txt"), "keep");
        else QVERIFY(!QFileInfo::exists(f.backup));
    }

    void rejectsHardLinkedFiles()
    {
        Fixture f;
        QVERIFY(f.setup());
        const auto alias = f.target + "/alias";
        const auto original = f.target + "/DroidPulse.exe";
#ifdef Q_OS_WIN
        if (!CreateHardLinkW(QDir::toNativeSeparators(alias).toStdWString().c_str(),
                             QDir::toNativeSeparators(original).toStdWString().c_str(), nullptr))
#else
        if (::link(QFile::encodeName(original).constData(), QFile::encodeName(alias).constData()) != 0)
#endif
            QSKIP("Hard links unavailable on this volume");
        QVERIFY(!Updates::replaceFiles(f.target, f.stage, [] { return true; }).isEmpty());
        QVERIFY(f.unchanged());
        QCOMPARE(readFile(alias), "exe-1.0");
    }
};

QTEST_GUILESS_MAIN(UpdateFilesTest)
#include "updatefiles_test.moc"
