#include "android/inc/emulator_test.hpp"
#include "android/inc/android.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/environment.hpp"
#include "android/inc/fake_sdk.hpp"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {
using State = Emulator::State;

bool prepare(const QTemporaryDir &sdk, const QString &mode)
{
    if (!sdk.isValid() || !qputenv("APKLAB_DATA", sdk.path().toUtf8())) return false;
    for (const auto &rel : QStringList{"platform-tools/adb.exe", "emulator/emulator.exe"}) {
        if (!QDir().mkpath(QFileInfo(sdk.filePath(rel)).absolutePath())
            || !QFile::copy(QCoreApplication::applicationFilePath(), sdk.filePath(rel))) return false;
    }
    for (const auto &rel : QStringList{"Demo.ini", mode}) {
        QFile file(sdk.filePath(rel));
        if (!file.open(QIODevice::WriteOnly)) return false;
    }
    return true;
}

QList<State> transitions(const QSignalSpy &changes)
{
    QList<State> result;
    for (const auto &change : changes) result << change.first().value<State>();
    return result;
}
}

void EmulatorTest::simulatedBoot_data()
{
    QTest::addColumn<QString>("mode");
    QTest::addColumn<bool>("cold");
    QTest::addColumn<bool>("isolated");
    QTest::newRow("Quick Boot") << QString("normal") << false << false;
    QTest::newRow("Cold Boot") << QString("normal") << true << false;
    QTest::newRow("Profile requests cold boot") << QString("normal") << false << false;
    QTest::newRow("Isolated") << QString("normal") << false << true;
    QTest::newRow("Isolated overrides Cold Boot") << QString("normal") << true << true;
    QTest::newRow("Already running") << QString("existing") << false << false;
    QTest::newRow("Already running cold") << QString("existing") << true << false;
    QTest::newRow("Already running isolated") << QString("existing") << false << true;
    QTest::newRow("No acceleration") << QString("unavailable") << false << false;
}

void EmulatorTest::simulatedBoot()
{
    QFETCH(QString, mode);
    QFETCH(bool, cold);
    QFETCH(bool, isolated);
    QTemporaryDir sdk;
    QVERIFY(prepare(sdk, mode));
    AndroidController android;
    android.configure(sdk.path(), sdk.path(), "Demo");
    QCOMPARE(android.emulatorState(), State::Idle);
    QSignalSpy changes(&android, &AndroidController::emulatorStateChanged);
    QSignalSpy ready(&android, &AndroidController::emulatorReady);
    QSignalSpy failed(&android, &AndroidController::emulatorFailed);
    QSignalSpy messages(&android, &AndroidController::message);
    Lab::Config profile;
    profile.avd=sdk.path();
    profile.name="Demo";
    profile.coldBoot=QByteArray(QTest::currentDataTag())=="Profile requests cold boot";
    // У работающего AVD даже заведомо неверные параметры не применяются.
    if (mode=="existing") profile.ramMiB=1;
    android.startEmulator(cold, isolated, profile);
    android.startEmulator(!cold, !isolated);
    QTRY_COMPARE_WITH_TIMEOUT(ready.size() + failed.size(), 1, 15000);
    QList<State> expected{State::Searching};
    if (mode != "existing") expected << State::CheckingAcceleration;
    if (mode == "normal") expected << State::Launching << State::WaitingForDevice;
    if (mode == "existing" && isolated) {
        expected << State::Failed;
        QCOMPARE(failed.size(), 1);
        QCOMPARE(messages.last().at(0).toString(), Adb::launchMismatch());
    } else if (mode == "unavailable") {
        expected << State::Failed;
        QCOMPARE(failed.size(), 1);
        QVERIFY(messages.last().at(1).toBool());
        QVERIFY(messages.last().at(0).toString().contains("WHPX"));
    } else {
        expected << State::Booting << State::Ready;
        QCOMPARE(ready.size(), 1);
        QCOMPARE(ready.first().first().toString(), "emulator-1234");
    }
    QCOMPARE(transitions(changes), expected);
    QCOMPARE(android.emulatorState(), expected.last());
    QFile flags(sdk.filePath("flags"));
    if (mode == "normal") {
        QVERIFY(flags.open(QIODevice::ReadOnly));
        QByteArray arguments("-avd Demo");
        const auto actual = flags.readAll();
        if (isolated) {
            arguments += " -read-only -no-snapshot -report-console tcp:";
            const auto port = actual.mid(arguments.size());
            QVERIFY(port.toUShort() > 0);
            arguments += port;
        }
        else if (cold || profile.coldBoot) arguments += " -no-snapshot-load";
        QCOMPARE(actual, arguments);
    } else {
        QVERIFY(!flags.exists());
    }
}

void EmulatorTest::isolatedRouting()
{
    QTemporaryDir sdk;
    QVERIFY(prepare(sdk, "normal"));
    AndroidController android;
    const auto selectProfile = [&](bool isolated) { android.configure(sdk.path(), sdk.path(), "Demo", isolated); };
    const QString serial = "emulator-1234";
    QSignalSpy devices(&android, &AndroidController::devicesChanged);
    QSignalSpy ready(&android, &AndroidController::emulatorReady);
    QSignalSpy failed(&android, &AndroidController::emulatorFailed);
    selectProfile(true);
    android.startEmulator();
    QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 15000);
    QCOMPARE(devices.takeFirst().first().toStringList(), QStringList{serial});
    android.selectDevice("phone");
    QVERIFY(android.selectedDevice().isEmpty());
    android.selectDevice(serial);
    QVERIFY(android.selectedIsolated());
    android.refreshDevices();
    QTRY_COMPARE(devices.size(), 1);
    QCOMPARE(devices.takeFirst().first().toStringList(), QStringList{serial});
    QCOMPARE(android.selectedDevice(), serial);
    {
        AndroidController reopened;
        QSignalSpy scanned(&reopened, &AndroidController::devicesChanged);
        reopened.configure(sdk.path(), sdk.path(), "Demo", true);
        reopened.refreshDevices();
        QTRY_COMPARE(scanned.size(), 1);
        QCOMPARE(scanned.takeFirst().first().toStringList(), QStringList{serial});
        reopened.configure(sdk.path(), sdk.filePath("another"), "Demo", true);
        reopened.refreshDevices();
        QTRY_COMPARE(scanned.size(), 1);
        QVERIFY(scanned.takeFirst().first().toStringList().isEmpty());
        reopened.configure(sdk.path(), sdk.path(), "Demo", false);
        reopened.refreshDevices();
        QTRY_COMPARE(scanned.size(), 1);
        QVERIFY(!scanned.takeFirst().first().toStringList().contains(serial));
    }
    QSignalSpy result(android.environment(), &Environment::finished);
    android.environment()->packageAction("Demo", "stop", "dev.lab");
    QTRY_COMPARE(result.size(), 1);
    QVERIFY(result.takeFirst().at(1).toString().contains("APK"));
    android.environment()->apply("Demo", {{"apps", QVariantMap{{"dev.lab", false}}}});
    QTRY_COMPARE(result.size(), 1);
    QVERIFY(result.takeFirst().at(1).toString().contains("APK"));

    selectProfile(false);
    QVERIFY(android.selectedDevice().isEmpty());
    android.refreshDevices();
    QTRY_COMPARE(devices.size(), 1);
    QCOMPARE(devices.takeFirst().first().toStringList(), QStringList({"phone", "emulator-9876"}));
    android.selectDevice(serial);
    QVERIFY(android.selectedDevice().isEmpty());
    android.selectDevice("phone");
    QCOMPARE(android.selectedDevice(), "phone");
    android.selectDevice({});
    android.startEmulator();
    QTRY_COMPARE(failed.size(), 1);
    selectProfile(true);
    android.startEmulator();
    QTRY_COMPARE(ready.size(), 2);
    QCOMPARE(devices.takeFirst().first().toStringList(), QStringList{serial});
    android.selectDevice(serial);
    QVERIFY(android.selectedIsolated());

    // Тот же AVD занял тот же порт, но новый процесс не запускался с нашей меткой.
    QFile flags(sdk.filePath("flags"));
    QVERIFY(flags.open(QIODevice::WriteOnly | QIODevice::Truncate));
    flags.close();
    QSignalSpy shots(&android, &AndroidController::screenshotReady);
    android.screenshot(sdk.filePath("unexpected.png"));
    QTRY_COMPARE(shots.size(), 1);
    QVERIFY(!shots.first().at(1).toBool());
    QVERIFY(!QFileInfo::exists(sdk.filePath("unexpected.png")));
    QTRY_COMPARE(devices.size(), 2);
    QVERIFY(devices.takeFirst().first().toStringList().isEmpty());
    QVERIFY(devices.takeFirst().first().toStringList().isEmpty());
    QVERIFY(android.selectedDevice().isEmpty());
    android.selectDevice(serial);
    QVERIFY(android.selectedDevice().isEmpty());
    selectProfile(false);
    android.refreshDevices();
    QTRY_COMPARE(devices.size(), 1);
    QVERIFY(devices.takeFirst().first().toStringList().contains(serial));
    android.selectDevice(serial);
    QCOMPARE(android.selectedDevice(), serial);
    QVERIFY(!android.selectedIsolated());
    QVERIFY(QFile(sdk.filePath("unreadable")).open(QIODevice::WriteOnly));
    android.refreshDevices();
    QTRY_COMPARE(devices.size(), 1);
    QVERIFY(!devices.takeFirst().first().toStringList().contains(serial));
    QVERIFY(android.selectedDevice().isEmpty());
}

void EmulatorTest::cancelSearchAndRetry()
{
    QTemporaryDir sdk, nextHome;
    QVERIFY(prepare(sdk, "existing"));
    QVERIFY(nextHome.isValid());
    AndroidController android;
    android.configure(sdk.path(), sdk.path(), "Demo");
    QSignalSpy changes(&android, &AndroidController::emulatorStateChanged);
    QSignalSpy failed(&android, &AndroidController::emulatorFailed);
    QSignalSpy ready(&android, &AndroidController::emulatorReady);
    QSignalSpy devices(&android, &AndroidController::devicesChanged);

    connect(&android, &AndroidController::emulatorStateChanged, this, [&](State state) {
        QCOMPARE(state, State::Searching);
        android.configure(sdk.path(), nextHome.path(), "Demo");
    }, Qt::SingleShotConnection);
    android.startEmulator();
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(android.emulatorState(), State::Failed);
    android.startEmulator();
    QTRY_COMPARE(failed.size(), 2);
    QCOMPARE(transitions(changes), QList<State>({State::Searching, State::Failed}));

    QVERIFY(QFile::copy(sdk.filePath("Demo.ini"), nextHome.filePath("Demo.ini")));
    android.startEmulator();
    QTRY_COMPARE(ready.size(), 1);
    QCOMPARE(ready.size(), 1);
    QCOMPARE(devices.size(), 1);
    QCOMPARE(failed.size(), 2);
    QCOMPARE(transitions(changes), QList<State>({State::Searching, State::Failed, State::Searching,
                                                State::Booting, State::Ready}));

    changes.clear();
    android.startEmulator();
    QTRY_COMPARE(ready.size(), 2);
    QCOMPARE(transitions(changes), QList<State>({State::Searching, State::Booting, State::Ready}));
    android.configure(sdk.path(), nextHome.path(), "Other");
    QTRY_COMPARE(android.emulatorState(), State::Idle);
}

void EmulatorTest::changeDuringSignal_data()
{
    QTest::addColumn<State>("changeAt");
    QTest::newRow("Before acceleration check") << State::CheckingAcceleration;
    QTest::newRow("Before launching process") << State::Launching;
    QTest::newRow("Before checking boot status") << State::Booting;
    QTest::newRow("Before publishing devices") << State::Ready;
}

void EmulatorTest::changeDuringSignal()
{
    QFETCH(State, changeAt);
    QTemporaryDir sdk;
    const bool reuse = changeAt == State::Booting || changeAt == State::Ready;
    QVERIFY(prepare(sdk, reuse ? "existing" : "normal"));
    AndroidController android;
    android.configure(sdk.path(), sdk.path(), "Demo");
    QSignalSpy changes(&android, &AndroidController::emulatorStateChanged);
    QSignalSpy failed(&android, &AndroidController::emulatorFailed);
    QSignalSpy ready(&android, &AndroidController::emulatorReady);
    QSignalSpy devices(&android, &AndroidController::devicesChanged);
    connect(&android, &AndroidController::emulatorStateChanged, this, [&](State state) {
        QCOMPARE(android.emulatorState(), state);
        if (state == changeAt) android.configure(sdk.path(), sdk.path(), "Other");
    });
    android.startEmulator();
    QTRY_VERIFY(transitions(changes).contains(changeAt));
    QTRY_COMPARE(android.emulatorState(), changeAt == State::Ready ? State::Idle : State::Failed);
    QTRY_COMPARE(failed.size(), changeAt == State::Ready ? 0 : 1);
    QVERIFY(ready.isEmpty());
    QVERIFY(devices.isEmpty());
    QVERIFY(!QFile::exists(sdk.filePath("emulator.log")));
    QVERIFY(!QFile::exists(sdk.filePath("flags")));
}

int main(int argc, char **argv)
{
    EmulatorTest suite;
    return runWithFakeSdk(suite, argc, argv);
}
