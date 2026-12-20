#include "android.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <cstdio>

namespace {
bool writeFile(const QString &path, const QByteArray &data = {})
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

bool prepare(const QTemporaryDir &sdk)
{
    return sdk.isValid() && QDir(sdk.path()).mkdir("platform-tools")
        && QFile::copy(QCoreApplication::applicationFilePath(), sdk.filePath("platform-tools/adb.exe"));
}

// Only the copy inside a test's temporary SDK runs this branch.
int mockAdb(const QStringList &args)
{
    QDir sdk(QCoreApplication::applicationDirPath());
    if (!sdk.cdUp()) return 2;
    if (args == QStringList{"devices"}) {
        if (sdk.exists("failed")) return 1;
        std::puts("List of devices attached");
        std::puts("phone\tdevice");
        if (sdk.exists("phone-only")) return 0;
        std::puts("emulator-5560\tdevice\nemulator-5562\toffline\nemulator-5554\tdevice");
        return 0;
    }
    if (args == QStringList{"-s","emulator-5554","shell","getprop","sys.boot_completed"}) {
        std::puts("1");
        return 0;
    }
    if (args.value(0) != "-s" || args.mid(2) != QStringList{"emu","avd","name"}) return 2;
    if (args[1] == "emulator-5560") {
        if (sdk.exists("broken")) return 1;
        std::puts("Lab_Services\nOK");
        return 0;
    }
    if (args[1] != "emulator-5554") return 2;
    if (sdk.exists("broken")) {
        std::puts("KO: unknown command");
    } else if (sdk.exists("delay")) {
        if (!writeFile(sdk.filePath("started"))) return 2;
        for (int i = 0; i < 350 && !sdk.exists("release"); ++i) QThread::msleep(10);
        std::puts("Stale_Profile\nOK");
    } else {
        std::puts("Lab_Light\nOK");
    }
    return 0;
}
}

class RoutingTest final : public QObject {
    Q_OBJECT
private slots:
    void snapshotBeforeSignal()
    {
        QTemporaryDir sdk;
        QVERIFY(prepare(sdk));
        AndroidController android;
        android.configure(sdk.path(), sdk.path(), "Lab_Light");
        QStringList observed;
        connect(&android, &AndroidController::devicesChanged, this, [&](const QStringList &serials) {
            observed.clear();
            for (const auto &serial : serials) observed << android.deviceAvd(serial);
        });
        QSignalSpy devices(&android, &AndroidController::devicesChanged);
        android.refreshDevices();
        QTRY_COMPARE(devices.size(), 1);
        const QStringList expected{"phone","emulator-5560","emulator-5554"};
        QCOMPARE(devices.first().first().toStringList(), expected);
        QCOMPARE(observed, QStringList({"","Lab_Services","Lab_Light"}));
        QVERIFY(android.deviceAvd("emulator-5562").isEmpty());

        QVERIFY(writeFile(sdk.filePath("broken")));
        android.refreshDevices();
        QTRY_COMPARE(devices.size(), 2);
        QCOMPARE(devices.last().first().toStringList(), expected);
        QCOMPARE(observed, QStringList({"","",""}));
        QVERIFY(writeFile(sdk.filePath("phone-only")));
        android.refreshDevices();
        QTRY_COMPARE(devices.size(), 3);
        QCOMPARE(devices.last().first().toStringList(), QStringList{"phone"});
    }

    void changeWhileResolving()
    {
        QTemporaryDir oldSdk, newSdk;
        QVERIFY(prepare(oldSdk));
        QVERIFY(prepare(newSdk));
        QVERIFY(writeFile(oldSdk.filePath("delay")));
        AndroidController android;
        QSignalSpy devices(&android, &AndroidController::devicesChanged);
        android.configure(oldSdk.path(), oldSdk.path(), "Stale_Profile");
        android.refreshDevices();
        QTRY_VERIFY(QFile::exists(oldSdk.filePath("started")));
        android.configure(newSdk.path(), newSdk.path(), "Lab_Light");
        android.refreshDevices();
        QTRY_COMPARE(devices.size(), 1);
        QCOMPARE(android.deviceAvd("emulator-5554"), "Lab_Light");
        QVERIFY(writeFile(oldSdk.filePath("release")));
        QTRY_VERIFY(android.findChildren<QProcess *>().isEmpty());
        QCOMPARE(devices.size(), 1);
        QCOMPARE(android.deviceAvd("emulator-5554"), "Lab_Light");

        android.configure(newSdk.path(), newSdk.path(), "Lab_Services");
        QVERIFY(android.deviceAvd("emulator-5554").isEmpty());
        android.refreshDevices();
        QTRY_COMPARE(devices.size(), 2);
        QCOMPARE(android.deviceAvd("emulator-5560"), "Lab_Services");
        QSignalSpy errors(&android, &AndroidController::message);
        QVERIFY(writeFile(newSdk.filePath("failed")));
        android.refreshDevices();
        QTRY_COMPARE(errors.size(), 1);
        QVERIFY(errors.first().at(1).toBool());
        QVERIFY(android.deviceAvd("emulator-5560").isEmpty());
    }

    void runningProfile()
    {
        QTemporaryDir sdk;
        QVERIFY(prepare(sdk));
        QVERIFY(QDir(sdk.path()).mkdir("emulator"));
        QVERIFY(writeFile(sdk.filePath("emulator/emulator.exe")));
        QVERIFY(writeFile(sdk.filePath("Lab_Light.ini")));
        AndroidController android;
        android.configure(sdk.path(), sdk.path(), "Lab_Light");
        QString atReady;
        connect(&android, &AndroidController::emulatorReady, this, [&](const QString &serial) {
            atReady = android.deviceAvd(serial);
        });
        QSignalSpy ready(&android, &AndroidController::emulatorReady);
        android.startEmulator();
        QTRY_COMPARE(ready.size(), 1);
        QCOMPARE(ready.first().first().toString(), "emulator-5554");
        QCOMPARE(atReady, "Lab_Light");
        QCOMPARE(android.deviceAvd("emulator-5560"), "Lab_Services");
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (QFileInfo(app.applicationFilePath()).fileName() == "adb.exe")
        return mockAdb(app.arguments().mid(1));
    RoutingTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "routing_test.moc"
