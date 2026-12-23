#include "android/inc/android_test.hpp"
#include "android/inc/android.hpp"
#include "android/inc/environment.hpp"
#include "android/inc/fake_sdk.hpp"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

void AndroidTest::noCommandsWithoutTarget()
{
    AndroidController android;
    auto *thread = android.findChild<QThread *>("AndroidThread");
    QVERIFY(thread && thread->isRunning());
    QCOMPARE(android.environment()->thread(), QThread::currentThread());
    QSignalSpy messages(&android, &AndroidController::message);
    QSignalSpy shots(&android, &AndroidController::screenshotReady);
    android.launch("dev.apklab.fixture");
    android.stop("com.example; bad");
    android.screenshot("never.png");
    QTRY_COMPARE(shots.size(), 1);
    QCOMPARE(shots.first().at(1).toBool(), false);
    QCOMPARE(messages.size(), 3);
    for (const auto &event : messages) QVERIFY(event.at(1).toBool());
}

void AndroidTest::simulatedAdb()
{
    QTemporaryDir sdk;
    QVERIFY(sdk.isValid());
    QVERIFY(QDir(sdk.path()).mkdir("platform-tools"));
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), sdk.filePath("platform-tools/adb.exe")));
    const auto apk = sdk.filePath("sample app.apk");
    QFile file(apk);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    AndroidController android;
    android.configure(sdk.path(), {}, {});
    QSignalSpy devices(&android, &AndroidController::devicesChanged);
    QSignalSpy installed(&android, &AndroidController::installed);
    QSignalSpy messages(&android, &AndroidController::message);
    QSignalSpy metrics(&android, &AndroidController::metrics);
    QSignalSpy logs(&android, &AndroidController::logLine);
    QSignalSpy images(&android, &AndroidController::screenshotReady);
    android.refreshDevices();
    QTRY_COMPARE(devices.size(), 1);
    QCOMPARE(devices.first().first().toStringList(), QStringList{"emulator-1234"});
    android.selectDevice("emulator-1234");
    android.install(apk);
    QTRY_COMPARE(installed.size(), 1);
    QVERIFY(installed.first().at(1).toBool());
    messages.clear();
    android.restart("dev.lab");
    QTRY_COMPARE(messages.size(), 2);
    QVERIFY(messages.last().at(0).toString().contains("235"));
    android.beginMonitor("dev.lab");
    QTRY_VERIFY(!metrics.isEmpty());
    QCOMPARE(metrics.first().at(0).toMap().value("ram").toDouble(), 2.);
    QTRY_VERIFY(!logs.isEmpty());
    QCOMPARE(logs.first().first().toString(), "12-15 01:02:03.456  555  556 I Lab: hello");
    android.endMonitor();
    const auto path = sdk.filePath("shot.png");
    android.screenshot(path);
    QTRY_COMPARE(images.size(), 1);
    QVERIFY(images.first().at(1).toBool());
    QFile image(path);
    QVERIFY(image.open(QIODevice::ReadOnly));
    QCOMPARE(image.readAll(), fakeScreenshot());
}

void AndroidTest::staleInstall()
{
    QTemporaryDir sdk;
    QVERIFY(sdk.isValid());
    QVERIFY(QDir(sdk.path()).mkdir("platform-tools"));
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), sdk.filePath("platform-tools/adb.exe")));
    const auto apk = sdk.filePath("same.apk");
    QVERIFY(QFile(apk).open(QIODevice::WriteOnly));
    QVERIFY(QFile(sdk.filePath("hold-first")).open(QIODevice::WriteOnly));
    AndroidController android;
    android.configure(sdk.path(), {}, {});
    android.selectDevice("emulator-1234");
    QSignalSpy installed(&android, &AndroidController::installed);
    android.install(apk);
    QTRY_VERIFY(QFile::exists(sdk.filePath("installing")));
    android.endMonitor();
    android.install(apk);
    QTRY_COMPARE(installed.size(), 1);
    QVERIFY(installed.first().at(1).toBool());
    QVERIFY(QFile(sdk.filePath("release")).open(QIODevice::WriteOnly));
    QTRY_VERIFY(QFile::exists(sdk.filePath("replied")));
    // Команда после старого ответа даёт рабочему потоку и фасаду обработать очередь.
    QSignalSpy shots(&android, &AndroidController::screenshotReady);
    android.screenshot(sdk.filePath("shot.png"));
    QTRY_COMPARE(shots.size(), 1);
    QCOMPARE(installed.size(), 1);
}

void AndroidTest::immediateShutdown()
{
    for (int i = 0; i < 6; ++i) {
        AndroidController android;
        if (i % 2) {
            android.startEmulator();
            android.analyze(":/missing.apk");
            android.endMonitor();
        }
    }
}

int main(int argc, char **argv)
{
    AndroidTest suite;
    return runWithFakeSdk(suite, argc, argv);
}
