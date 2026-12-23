#include "android/inc/adb_test.hpp"
#include "android/inc/android.hpp"
#include "android/inc/fake_sdk.hpp"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include "android/inc/adb.hpp"

void AdbTest::discardReplyAfterDeviceChange()
{
    QTemporaryDir sdk;
    QVERIFY(sdk.isValid());
    const auto exe = sdk.filePath("adb.exe");
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), exe));
    Adb adb;
    adb.configure(exe);
    adb.selectDevice("emulator-1234");
    QSignalSpy shots(&adb, &Adb::screenshotReady);
    const auto file = sdk.filePath("stale.png");
    adb.screenshot(file);
    adb.selectDevice("emulator-9876");
    QTRY_COMPARE(shots.size(), 1);
    QVERIFY(!shots.first().last().toBool());
    QVERIFY(!QFileInfo::exists(file));
}

void AdbTest::endSessionDuringLaunch()
{
    QTemporaryDir sdk;
    QVERIFY(sdk.isValid());
    QVERIFY(QDir(sdk.path()).mkdir("platform-tools"));
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), sdk.filePath("platform-tools/adb.exe")));
    AndroidController android;
    android.configure(sdk.path(), {}, {});
    android.selectDevice("emulator-1234");
    QSignalSpy messages(&android, &AndroidController::message);
    android.launch("dev.lab");
    android.endMonitor();
    QTRY_VERIFY(QFile::exists(sdk.filePath("resolved")));
    // Завершение следующей команды наблюдаемо через фасад, процессы принадлежат AndroidThread.
    QSignalSpy shots(&android, &AndroidController::screenshotReady);
    android.screenshot(sdk.filePath("shot.png"));
    QTRY_COMPARE(shots.size(), 1);
    QVERIFY(shots.first().at(1).toBool());
    QVERIFY(!QFile::exists(sdk.filePath("launched")));
    QVERIFY(messages.isEmpty());
}

int main(int argc, char **argv)
{
    AdbTest suite;
    return runWithFakeSdk(suite, argc, argv);
}
