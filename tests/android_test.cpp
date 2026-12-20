#include "android.h"
#include "android_parsers.h"
#include "platform.h"

#include <QDir>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <cstdio>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

namespace {
const auto shot = QByteArray::fromBase64(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=");

QString mockFile(const QString &name)
{
    return QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../" + name);
}

int fakeEmulator(const QStringList &args)
{
    if (args == QStringList{"-accel-check"}) {
        if (QFileInfo::exists(mockFile("unavailable")))
            std::fputs("accel:\n1\nWHPX is disabled\naccel\n", stderr);
        else
            std::fputs("accel:\n0\nWHPX is installed and usable.\naccel\n", stdout);
        return 0;
    }
    if (args.value(0) != "-avd" || args.value(1) != "Demo"
        || QDir(qEnvironmentVariable("ANDROID_AVD_HOME")) != QDir(mockFile("."))) return 2;
    QFile flags(mockFile("flags"));
    if (!flags.open(QIODevice::WriteOnly)) return 3;
    flags.write(args.join(' ').toUtf8());
    return 0;
}

// Only invoked when the test executable is copied into a throwaway SDK as adb.exe.
int fakeAdb(QStringList args)
{
#ifdef Q_OS_WIN
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    QFile stream;
    if (!stream.open(stdout, QIODevice::WriteOnly)) return 3;
    if (args == QStringList{"devices"}) {
        stream.write("List of devices attached\n");
        if (QFileInfo::exists(mockFile("Demo.ini"))) {
            stream.write("phone\tdevice\nemulator-9876\tdevice\n");
            if (!QFileInfo::exists(mockFile("existing")) && !QFileInfo::exists(mockFile("flags"))) return 0;
        }
        stream.write("emulator-1234\tdevice\nphone2\toffline\n");
        return 0;
    }
    if (args == QStringList{"-s", "emulator-9876", "emu", "avd", "name"}) {
        stream.write("Other\nOK\n");
        return 0;
    }
    if (args.size() < 3 || args.takeFirst() != "-s" || args.takeFirst() != "emulator-1234") return 2;
    if (args == QStringList{"emu", "avd", "name"}) {
        stream.write("Demo\nOK\n");
    } else if (args == QStringList{"shell", "getprop", "sys.boot_completed"}) {
        stream.write("1\n");
    } else if (args == QStringList{"exec-out", "screencap", "-p"}) {
        stream.write(shot);
    } else if (args.value(0) == "install" && args.value(1) == "-r" && args.size() == 3) {
        stream.write("Performing Streamed Install\nSuccess\n");
    } else if (args.value(0) == "logcat" && args.contains("crash")) {
        stream.write("--------- beginning of main\n12-15 01:02:03.456  555  556 I Lab: hello\n");
    } else if (args.value(0) == "shell" && args.value(1).contains("meminfo -s --package dev.lab")) {
        stream.write("APK_API=34\nAPK_ABI=x86_64\n555 dev.lab\nTOTAL PSS: 2048\n");
    } else if (args == QStringList{"shell", "am", "force-stop", "dev.lab"}) {
        return 0;
    } else if (args.value(3) == "resolve-activity" && args.last() == "dev.lab") {
        stream.write("priority=0 isDefault=false\ndev.lab/.MainActivity\n");
    } else if (args.value(2) == "start" && args.last() == "dev.lab/.MainActivity") {
        stream.write("Status: ok\nTotalTime: 235\n");
    } else {
        return 2;
    }
    return 0;
}
}

class AndroidTest : public QObject
{
    Q_OBJECT
private slots:
    void validPackageNames()
    {
        QVERIFY(AndroidParsers::validPackage("org.lab_2.DroidPulse"));
        QVERIFY(AndroidParsers::validPackage("android"));
        for (auto invalid : {"", ".name", "a..b", "package; exit", "x\n", "a$HOME", "-d", "com.foo:remote"})
            QVERIFY(!AndroidParsers::validPackage(invalid));
    }

    void noCommandsWithoutTarget()
    {
        AndroidController android;
        QSignalSpy messages(&android, &AndroidController::message);
        QSignalSpy shots(&android, &AndroidController::screenshotReady);
        android.launch("dev.apklab.fixture");
        android.stop("com.example; bad");
        android.screenshot("never.png");
        QCOMPARE(shots.size(), 1);
        QCOMPARE(shots.first().at(1).toBool(), false);
        QCOMPARE(messages.size(), 3);
        for (const auto &event : messages) QVERIFY(event.at(1).toBool());
    }

    void deviceDiscovery()
    {
        const auto devices = AndroidParsers::onlineDevices(
            "List of devices attached\r\n"
            "emulator-5554\tdevice\r\n"
            "offline-01\toffline\r\n"
            "android-01\tunauthorized\r\n"
            "192.168.1.5:5555 device product:demo\n");
        QCOMPARE(devices, QStringList({"emulator-5554", "192.168.1.5:5555"}));
    }

    void manifestFields()
    {
        QString icon;
        auto info = AndroidParsers::manifest(
            "package: name='com.sample' versionCode='405' versionName='4.05'\r\n"
            "minSdkVersion:'24'\r\ntargetSdkVersion:'34'\r\n"
            "application-label:'Sample'\r\napplication-label-ru:'Пример'\r\n"
            "application-icon-320:'res/mipmap-xhdpi/icon.png'\r\n"
            "application-icon-640:'res/mipmap-xxxhdpi/icon.xml'\r\n"
            "uses-permission: name='android.permission.INTERNET'\r\n"
            "uses-permission-sdk-23: name='android.permission.CAMERA'\r\n"
            "launchable-activity: name='com.sample.Main'\r\n"
            "native-code: 'arm64-v8a' 'x86_64'\r\n", &icon);
        QCOMPARE(info.value("package").toString(), "com.sample");
        QCOMPARE(info.value("label").toString(), QString("Пример"));
        QCOMPARE(info.value("minSdk").toString(), "24");
        QCOMPARE(info.value("targetSdk").toString(), "34");
        QCOMPARE(info.value("permissions").toStringList().size(), 2);
        QCOMPARE(info.value("abi").toString(), "arm64-v8a, x86_64");
        QCOMPARE(info.value("launcher").toString(), "com.sample.Main");
        QCOMPARE(icon, "res/mipmap-xhdpi/icon.png");
        QVERIFY(AndroidParsers::manifest("unknown", nullptr).isEmpty());
    }

    void nestedComponents()
    {
        const auto result = AndroidParsers::components(
            "  E: activity (line=6)\n    A: http://schemas.android.com/apk/res/android:name(0x01010003)=\".Main\" (Raw: \".Main\")\n"
            "    E: intent-filter (line=7)\n      E: action (line=8)\n        A: android:name=\"SKIP\"\n"
            "  E: service (line=10)\n    A: android:name=\"com.sample.Service\"\n"
            "  E: activity-alias (line=12)\n    A: android:name=\".Alias\"\n");
        QCOMPARE(result, QStringList({"activity   .Main", "service   com.sample.Service", "activity-alias   .Alias"}));
    }

    void multiProcess()
    {
        const auto data = AndroidParsers::measurements(
            "APK_ABI=x86_64,x86,arm64-v8a\r\nAPK_API=34\n"
            "PID NAME\n123 com.sample\n124 com.sample:worker\n125 com.sample.other\n"
            "  topResumedActivity=ActivityRecord{cc3a u0 com.sample/.Main t52}\n"
            "  15% 123/com.sample: 12% user + 3% kernel\n"
            "  0.3% 124/com.sample:worker: 0.3% user + 0% kernel\n"
            "  11% 125/com.sample.other: 11% user + 0% kernel\n"
            "Total PSS by process:\n"
            "  10,240K: com.sample (pid 123 / activities)\n"
            "  2,048K: com.sample:worker (pid 124)\n"
            "  10,240K: com.sample (pid 123 / activities)\n", "com.sample");
        QCOMPARE(data.value("pids").toStringList(), QStringList({"123", "124"}));
        QCOMPARE(data.value("cpu").toDouble(), 15.3);
        QCOMPARE(data.value("ram").toDouble(), 12.);
        QCOMPARE(data.value("activity").toString(), "com.sample/.Main");
        QCOMPARE(data.value("abi").toString(), "x86_64,x86,arm64-v8a");
        QCOMPARE(data.value("api").toInt(), 34);
    }

    void singleProcess()
    {
        const auto data = AndroidParsers::measurements("123 com.sample\n TOTAL PSS: 51200 TOTAL RSS: 81920\n", "com.sample");
        QCOMPARE(data.value("ram").toDouble(), 50.);
        QVERIFY(!data.contains("cpu"));
        const auto absent = AndroidParsers::measurements("1 init\nNo process found\n", "com.sample");
        QVERIFY(absent.value("pids").toStringList().isEmpty());
        QVERIFY(!absent.contains("ram"));
    }

    void simulatedAdb()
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
        QCOMPARE(image.readAll(), shot);
    }

    void newProfileOnly()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        Lab::Config cfg{root.filePath("sdk"), root.filePath("avd"), "Demo"};
        QVERIFY(cfg.mode == Lab::AndroidMode::Compatible);
        QCOMPARE(cfg.imageDir(), cfg.sdk + "/system-images/android-34/google_apis/x86_64");
        for (const auto &path : QStringList{cfg.sdk + "/emulator/emulator.exe",
                                           cfg.sdk + "/platform-tools/adb.exe", cfg.imageDir() + "/system.img"}) {
            QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        QCOMPARE(cfg.createProfile(), QString());
        QFile config(cfg.avd + "/Demo.avd/config.ini");
        QVERIFY(config.open(QIODevice::ReadOnly));
        const auto text = config.readAll();
        QVERIFY(text.contains("image.sysdir.1=system-images/android-34/google_apis/x86_64/\n"));
        QVERIFY(text.contains("tag.id=google_apis\ntag.display=Google APIs\n"));
        QVERIFY(text.contains("hw.lcd.width=720\nhw.lcd.height=1280\nhw.lcd.density=320\n"));
        QVERIFY(text.contains(QThread::idealThreadCount() >= 8 ? "hw.cpu.ncore=4\n" : "hw.cpu.ncore=2\n"));
        QVERIFY(text.contains("hw.ramSize=3072\n") || text.contains("hw.ramSize=4096\n"));
        config.close();
        QVERIFY(config.open(QIODevice::WriteOnly));
        auto customized = text;
        customized.replace("hw.lcd.width=720", "hw.lcd.width=1080");
        customized.replace("tag.id=", "tag.id = ");
        config.write(customized);
        config.close();
        QCOMPARE(cfg.createProfile(), QString());
        QVERIFY(config.open(QIODevice::ReadOnly));
        QCOMPARE(config.readAll(), customized);
        config.close();

        cfg.setMode(Lab::AndroidMode::Light);
        QCOMPARE(cfg.name, "APK_Lab_34_AOSP");
        QCOMPARE(cfg.imageDir(), cfg.sdk + "/system-images/android-34/default/x86_64");
        QVERIFY(cfg.profileError().contains("AOSP"));
        QVERIFY(QDir().mkpath(cfg.imageDir()));
        QFile image(cfg.imageDir()+"/system.img");
        QVERIFY(image.open(QIODevice::WriteOnly));
        image.close();
        QCOMPARE(cfg.createProfile(), QString());
        QFile aosp(cfg.avd + "/APK_Lab_34_AOSP.avd/config.ini");
        QVERIFY(aosp.open(QIODevice::ReadOnly));
        const auto light = aosp.readAll();
        QVERIFY(light.contains("image.sysdir.1=system-images/android-34/default/x86_64/\n"));
        QVERIFY(light.contains("tag.id=default\ntag.display=Default\n"));
        QVERIFY(!light.contains("google_apis"));
        aosp.close();
        QCOMPARE(cfg.createProfile(), QString());

        // A mistaken selection may never reuse or overwrite the other mode's data.
        cfg.name = "Demo";
        const auto index = Lab::fingerprint(cfg.avd + "/Demo.ini");
        QVERIFY(cfg.createProfile().contains("другой образ"));
        QCOMPARE(Lab::fingerprint(cfg.avd + "/Demo.ini"), index);
        QVERIFY(config.open(QIODevice::ReadOnly));
        QCOMPARE(config.readAll(), customized);
        cfg.setMode(Lab::AndroidMode::Compatible);
        cfg.name = "APK_Lab_34_AOSP";
        QVERIFY(cfg.createProfile().contains("другой образ"));
        QVERIFY(aosp.open(QIODevice::ReadOnly));
        QCOMPARE(aosp.readAll(), light);
    }

    void migrateProfileNames()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto previous = qgetenv("APKLAB_DATA");
        const auto restore = qScopeGuard([previous] {
            if (previous.isNull()) qunsetenv("APKLAB_DATA");
            else qputenv("APKLAB_DATA", previous);
        });
        QVERIFY(qputenv("APKLAB_DATA",root.path().toUtf8()));
        auto cfg = Lab::Config::read();
        QVERIFY(cfg.mode == Lab::AndroidMode::Light);
        QCOMPARE(cfg.name, "APK_Lab_34_AOSP");
        cfg.setMode(Lab::AndroidMode::Compatible);
        QCOMPARE(cfg.name, "APK_Lab_34");
        // A 1.1 user could have kept the standard AVD without saving settings.
        QVERIFY(QDir().mkpath(cfg.avd));
        QFile index(cfg.avd + "/APK_Lab_34.ini");
        QVERIFY(index.open(QIODevice::NewOnly | QIODevice::WriteOnly));
        index.write("target=android-34\n");
        index.close();
        cfg = Lab::Config::read();
        QVERIFY(cfg.mode == Lab::AndroidMode::Compatible);
        QCOMPARE(cfg.name, "APK_Lab_34");
        const auto settings = root.filePath("settings.ini");
        QVERIFY(!QFileInfo::exists(settings));
        {
            QSettings old(settings, QSettings::IniFormat);
            old.setValue("name","GoogleCustom");
            old.setValue("avd",root.filePath("my avds"));
            old.setValue("sdk",root.filePath("my sdk"));
        }
        cfg = Lab::Config::read();
        QVERIFY(cfg.mode == Lab::AndroidMode::Compatible);
        QCOMPARE(cfg.name, "GoogleCustom");
        QCOMPARE(cfg.avd, root.filePath("my avds"));
        QCOMPARE(cfg.sdk, root.filePath("my sdk"));
        cfg.setMode(Lab::AndroidMode::Light);
        QCOMPARE(cfg.name, "APK_Lab_34_AOSP");
        cfg.name = "AospCustom";
        cfg.setMode(Lab::AndroidMode::Light);
        QCOMPARE(cfg.name, "AospCustom");
        cfg.save();
        cfg = Lab::Config::read();
        QVERIFY(cfg.mode == Lab::AndroidMode::Light);
        QCOMPARE(cfg.name, "AospCustom");
        cfg.setMode(Lab::AndroidMode::Compatible);
        QCOMPARE(cfg.name, "GoogleCustom");
        cfg.name = "GoogleNew";
        cfg.save();
        cfg = Lab::Config::read();
        QVERIFY(cfg.mode == Lab::AndroidMode::Compatible);
        QCOMPARE(cfg.name, "GoogleNew");
        cfg.setMode(Lab::AndroidMode::Light);
        QCOMPARE(cfg.name, "AospCustom");
    }

    void simulatedBoot_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("cold");
        QTest::newRow("Quick Boot") << QString("normal") << false;
        QTest::newRow("Cold Boot") << QString("normal") << true;
        QTest::newRow("Already running") << QString("existing") << false;
        QTest::newRow("No acceleration") << QString("unavailable") << false;
    }

    void simulatedBoot()
    {
        QFETCH(QString, mode);
        QFETCH(bool, cold);
        QTemporaryDir sdk;
        QVERIFY(sdk.isValid());
        for (const auto &rel : QStringList{"platform-tools/adb.exe", "emulator/emulator.exe"}) {
            QVERIFY(QDir().mkpath(QFileInfo(sdk.filePath(rel)).absolutePath()));
            QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(),sdk.filePath(rel)));
        }
        for (const auto &rel : QStringList{"Demo.ini", mode}) {
            QFile file(sdk.filePath(rel));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        AndroidController android;
        android.configure(sdk.path(), sdk.path(), "Demo");
        QSignalSpy ready(&android,&AndroidController::emulatorReady);
        QSignalSpy failed(&android,&AndroidController::emulatorFailed);
        QSignalSpy messages(&android,&AndroidController::message);
        android.startEmulator(cold);
        QTRY_COMPARE_WITH_TIMEOUT(ready.size() + failed.size(), 1, 15000);
        if (mode == "unavailable") {
            QCOMPARE(failed.size(), 1);
            QVERIFY(messages.last().at(1).toBool());
            QVERIFY(messages.last().at(0).toString().contains("WHPX"));
        } else {
            QCOMPARE(ready.size(), 1);
            QCOMPARE(ready.first().first().toString(), "emulator-1234");
        }
        QFile flags(sdk.filePath("flags"));
        if (mode == "normal") {
            QVERIFY(flags.open(QIODevice::ReadOnly));
            QCOMPARE(flags.readAll(), QByteArray(cold ? "-avd Demo -no-snapshot-load" : "-avd Demo"));
        } else {
            QVERIFY(!flags.exists());
        }
    }

    void fixtureIfBuilt()
    {
        auto fixture = qEnvironmentVariable("APKLAB_TEST_APK");
        if (fixture.isEmpty()) fixture = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../fixture/demo.apk");
        if (!QFileInfo::exists(fixture)) QSKIP("Build the sample fixture to test local AAPT2 integration");
        QString sdk;
        for (const auto &root : {qEnvironmentVariable("ANDROID_HOME"), qEnvironmentVariable("ANDROID_SDK_ROOT")}) {
            if (root.isEmpty()) continue;
            const QDir tools(QDir(root).filePath("build-tools"));
            for (const auto &version : tools.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (QFileInfo(tools.filePath(version + "/aapt2.exe")).isFile()) {
                    sdk = root;
                    break;
                }
            }
            if (!sdk.isEmpty()) break;
        }
        if (sdk.isEmpty()) QSKIP("Set ANDROID_HOME or ANDROID_SDK_ROOT to an SDK with AAPT2");
        AndroidController android;
        android.configure(sdk, {}, {});
        QSignalSpy spy(&android, &AndroidController::analyzed);
        android.analyze(fixture);
        QTRY_COMPARE_WITH_TIMEOUT(spy.size(), 1, 20000);
        const auto info = spy.first().at(1).toMap();
        QCOMPARE(info.value("label").toString(), "DroidPulse Demo");
        QCOMPARE(info.value("package").toString(), "dev.apklab.fixture");
        QCOMPARE(info.value("version").toString(), "1.0");
        QCOMPARE(info.value("versionCode").toString(), "1");
        QCOMPARE(info.value("minSdk").toString(), "24");
        QVERIFY(info.value("components").toStringList().contains("activity   .MainActivity"));
        QVERIFY(info.value("permissions").toStringList().contains("android.permission.VIBRATE"));
    }
};
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (QFileInfo(app.applicationFilePath()).fileName() == "adb.exe")
        return fakeAdb(app.arguments().mid(1));
    if (QFileInfo(app.applicationFilePath()).fileName() == "emulator.exe")
        return fakeEmulator(app.arguments().mid(1));
    AndroidTest suite;
    return QTest::qExec(&suite, argc, argv);
}
#include "android_test.moc"
