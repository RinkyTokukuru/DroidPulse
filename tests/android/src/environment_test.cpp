#include "android/inc/environment_test.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/android.hpp"
#include "android/inc/environment.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>

namespace {
const QString avd = "Lab_14";
const QString gms = "com.google.android.gms";

bool mark(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly);
}

struct Device {
    QTemporaryDir sdk;
    Adb adb;
    Environment env{adb};
    QSignalSpy done{&env, &Environment::finished};
    QSignalSpy busy{&env, &Environment::busyChanged};
    QVariantMap snapshot;
    QString error;

    bool prepare()
    {
        const auto exe = sdk.filePath("adb.exe");
        if (!sdk.isValid() || !QFile::copy(QCoreApplication::applicationFilePath(), exe)) return false;
        adb.configure(exe);
        adb.selectDevice("emulator-5554");
        return true;
    }

    QByteArray commands() const
    {
        QFile log(sdk.filePath("log"));
        return log.open(QIODevice::ReadOnly) ? log.readAll() : QByteArray{};
    }

    bool result(bool success = true)
    {
        if (done.isEmpty() && !done.wait(20000)) return false;
        if (env.busy() || done.size() != 1 || busy.size() != 2
            || !busy.first().first().toBool() || busy.last().first().toBool()) return false;
        busy.clear();
        const auto args = done.takeFirst();
        snapshot = args.first().toMap();
        error = args.last().toString();
        return error.isEmpty() == success && snapshot.isEmpty() != success;
    }
};

// Этот код выполняется только копией теста в собственном временном каталоге.
int mockAdb(const QStringList &args)
{
    const QDir sdk(QCoreApplication::applicationDirPath());
    QFile log(sdk.filePath("log"));
    if (!log.open(QIODevice::Append)) return 2;
    log.write(args.join(' ').toUtf8() + '\n');
    log.close();
    if (args.mid(0, 2) != QStringList{"-s", "emulator-5554"}) return 2;
    const auto command = args.mid(2).join(' ');
    if (command == "emu avd name") {
        std::puts(sdk.exists("other") ? "Other\nOK" : "Lab_14\nOK");
    } else if (command == "shell getprop ro.build.version.sdk; getprop ro.product.cpu.abilist") {
        std::puts("36\nx86_64");
    } else if (command == "shell pm list packages -3 --user 0") {
        if (!sdk.exists("removed")) std::puts("package:dev.lab");
        std::puts("package:dev.hidden");
        if (sdk.exists("installed")) std::puts("package:dev.newapp");
        if (sdk.exists("swapped") && !mark(sdk.filePath("other"))) return 2;
    } else if (command == "shell pm list packages -d --user 0") {
        std::puts("package:dev.hidden\npackage:com.android.settings");
        if (sdk.exists("off") && !sdk.exists("on")) std::puts("package:dev.lab");
        if (sdk.exists("googleOff")) std::puts("package:com.google.android.gms");
    } else if (command == "shell pm list packages -s --user 0") {
        std::puts("package:android\npackage:com.android.settings\npackage:com.android.calendar");
        if (!sdk.exists("minimal")) std::puts("package:com.google.android.gms\npackage:com.google.android.gsf");
    } else if (command == "shell cat /proc/meminfo") {
        std::puts("MemTotal:        2097152 kB\nMemFree:          100000 kB");
    } else if (command == "shell settings get global wifi_on") {
        if (sdk.exists("unavailable")) return 1;
        std::puts(sdk.exists("wifiOff") ? "0" : "1");
    } else if (command.startsWith("shell dumpsys telephony.registry | grep ")) {
        std::puts(sdk.exists("minimal") ? "mActiveDataSubId=-1" : "mActiveDataSubId=1");
        std::puts(sdk.exists("data") ? "mUserMobileDataState= true" : "mUserMobileDataState= false");
    } else if (command == "shell cmd location is-location-enabled --user 0") {
        if (sdk.exists("unavailable")) { std::puts("Unknown command"); return 0; }
        std::puts(sdk.exists("location") ? "true" : "false");
    } else if (command == "shell cmd wifi set-wifi-enabled disabled") {
        if (!mark(sdk.filePath("wifiOff"))) return 2;
    } else if (command == "shell cmd phone data enable") {
        if (!mark(sdk.filePath("data"))) return 2;
    } else if (command == "shell cmd location set-location-enabled true --user 0") {
        if (!mark(sdk.filePath("location"))) return 2;
    } else if (command == "shell pm disable-user --user 0 com.google.android.gms") {
        if (!mark(sdk.filePath("googleOff"))) return 2;
        std::puts("Package com.google.android.gms new state: disabled-user");
    } else if (command == "shell pm disable-user --user 0 dev.lab") {
        if (sdk.exists("reject")) {
            std::puts("SecurityException: denied");
            return 0;
        }
        if (!mark(sdk.filePath("off"))) return 2;
        std::puts("Package dev.lab new state: disabled-user");
    } else if (command == "shell pm enable --user 0 dev.lab") {
        if (!mark(sdk.filePath("on"))) return 2;
        std::puts("Package dev.lab new state: enabled");
    } else if (args.mid(2, 2) == QStringList{"install", "-r"} && args.size() == 5
               && args.last() == sdk.filePath("test app.apk")) {
        if (!mark(sdk.filePath("installed"))) return 2;
        std::puts("Performing Streamed Install\nSuccess");
    } else if (command == "shell pm clear --user 0 dev.lab") {
        std::puts(sdk.exists("reject") ? "Failure [denied]" : "Success");
    } else if (command == "shell pm uninstall --user 0 dev.lab") {
        if (!sdk.exists("reject") && !mark(sdk.filePath("removed"))) return 2;
        std::puts("Success");
    } else if (command.startsWith("shell cmd package resolve-activity --brief ") && command.endsWith("-p dev.lab")) {
        std::puts(sdk.exists("reject") ? "dev.other/.MainActivity" : "priority=0\ndev.lab/.MainActivity");
    } else if (command.startsWith("shell am start -W --user 0 ") && command.endsWith("-n dev.lab/.MainActivity")) {
        std::puts("Status: ok\nTotalTime: 235");
    } else if (command == "shell pm grant --user 0 dev.lab android.permission.CAMERA"
               || command == "shell pm revoke --user 0 dev.lab android.permission.POST_NOTIFICATIONS"
               || command == "shell am force-stop --user 0 dev.lab") {
        return sdk.exists("reject") ? 1 : 0;
    } else {
        return 2;
    }
    return 0;
}
}

void EnvironmentTest::inspectAndApply()
{
    Device d;
    QVERIFY(d.prepare());
    d.env.inspect(avd);
    QVERIFY(d.env.busy());
    d.env.packageAction(avd, "clear", "dev.lab");
    QVERIFY2(d.result(), qPrintable(d.error));
    QVERIFY(!d.commands().contains("pm clear"));
    QCOMPARE(d.snapshot.value("packages").toStringList(), QStringList({"dev.hidden", "dev.lab"}));
    QCOMPARE(d.snapshot.value("disabled").toStringList(), QStringList{"dev.hidden"});
    QCOMPARE(d.snapshot.value("google").toString(), "enabled");
    const auto services = d.snapshot.value("services").toMap();
    QCOMPARE(services.keys(), QStringList({"com.android.calendar", gms, "com.google.android.gsf"}));
    QVERIFY(services.value(gms).toBool());
    QCOMPARE(d.snapshot.value("ramMiB").toInt(), 2048);
    QCOMPARE(d.snapshot.value("wifi"), QVariant(true));
    QCOMPARE(d.snapshot.value("mobile"), QVariant(false));
    QCOMPARE(d.snapshot.value("location"), QVariant(false));

    d.env.apply(avd, {{"services", QVariantMap{{gms, false}}}, {"apps", QVariantMap{{"dev.lab", false}}},
                      {"wifi", false}, {"mobile", true}, {"location", true}});
    QVERIFY2(d.result(), qPrintable(d.error));
    QCOMPARE(d.snapshot.value("google").toString(), "disabled");
    QCOMPARE(d.snapshot.value("services").toMap().value(gms), QVariant(false));
    QCOMPARE(d.snapshot.value("disabled").toStringList(), QStringList({"dev.hidden", "dev.lab"}));
    QCOMPARE(d.snapshot.value("wifi"), QVariant(false));
    QCOMPARE(d.snapshot.value("mobile"), QVariant(true));
    QCOMPARE(d.snapshot.value("location"), QVariant(true));
    const auto commands = d.commands().split('\n');
    for (qsizetype i = 0; i < commands.size(); ++i) {
        if (!commands[i].contains(" shell ")) continue;
        QVERIFY(i > 0 && commands[i - 1] == "-s emulator-5554 emu avd name");
    }
}

void EnvironmentTest::queuedProxy()
{
    QTemporaryDir sdk;
    QVERIFY(sdk.isValid());
    QVERIFY(QDir(sdk.path()).mkdir("platform-tools"));
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), sdk.filePath("platform-tools/adb.exe")));
    AndroidController controller;
    controller.configure(sdk.path(), {}, avd);
    controller.selectDevice("emulator-5554");
    auto *env = controller.environment();
    QSignalSpy busy(env, &Environment::busyChanged);
    QSignalSpy done(env, &Environment::finished);
    env->inspect(avd);
    QVERIFY(env->busy());
    env->packageAction(avd, "clear", "dev.lab");
    controller.selectDevice("phone");
    controller.selectDevice("emulator-5554");
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 20000);
    QVERIFY(!env->busy());
    QVERIFY(done.first().first().toMap().isEmpty());
    QVERIFY(!done.first().last().toString().isEmpty());
    env->inspect(avd);
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 20000);
    QVERIFY(!env->busy());
    QVERIFY(done.last().last().toString().isEmpty());
    QCOMPARE(done.last().first().toMap().value("google").toString(), "enabled");
    QCOMPARE(busy.size(), 4);
    for (int i = 0; i < 4; ++i) QCOMPARE(busy.at(i).first().toBool(), i % 2 == 0);
    QFile log(sdk.filePath("platform-tools/log"));
    QVERIFY(log.open(QIODevice::ReadOnly));
    QVERIFY(!log.readAll().contains("pm clear"));
}

void EnvironmentTest::missingSettings()
{
    Device d;
    QVERIFY(d.prepare());
    QVERIFY(mark(d.sdk.filePath("minimal")));
    d.env.inspect(avd);
    QVERIFY2(d.result(), qPrintable(d.error));
    QCOMPARE(d.snapshot.value("google").toString(), "missing");
    QVERIFY(!d.snapshot.value("services").toMap().contains(gms));
    QVERIFY(!d.snapshot.contains("mobile"));
    QVERIFY(mark(d.sdk.filePath("unavailable")));
    d.env.inspect(avd,36);
    QVERIFY2(d.result(), qPrintable(d.error));
    QCOMPARE(d.snapshot.value("api").toInt(),36);
    QCOMPARE(d.snapshot.value("abi").toString(),"x86_64");
    QVERIFY(!d.snapshot.contains("wifi") && !d.snapshot.contains("location"));
    d.env.apply(avd,{{"wifi",false}},34);
    QVERIFY(d.result(false));
    QVERIFY(d.error.contains("34"));
    QVERIFY(!d.commands().contains("set-wifi-enabled"));
    d.env.packageAction(avd,"clear","dev.lab",{},31);
    QVERIFY(d.result(false));
    QVERIFY(!d.commands().contains("pm clear"));
}

void EnvironmentTest::targetChanges()
{
    Device d;
    QVERIFY(d.prepare());
    for (const auto &serial : {"phone", "emulator-5554x", "emulator-5554\n"}) {
        d.adb.selectDevice(serial);
        d.env.packageAction(avd, "clear", "dev.lab");
        QVERIFY(d.result(false));
    }
    d.adb.selectDevice("emulator-5554");
    for (const auto &name : {"", "Lab 14", "Lab_14\nOK"}) {
        d.env.inspect(name);
        QVERIFY(d.result(false));
    }
    QVERIFY(d.commands().isEmpty());
    d.env.packageAction("Other", "clear", "dev.lab");
    QVERIFY(d.result(false));
    d.env.packageAction(avd, "clear", "dev.lab");
    d.adb.selectDevice("phone");
    d.adb.selectDevice("emulator-5554");
    QVERIFY(d.result(false));
    QVERIFY(!d.commands().contains("shell"));
    QVERIFY(mark(d.sdk.filePath("swapped")));
    d.env.packageAction(avd, "clear", "dev.lab");
    QVERIFY(d.result(false));
    QVERIFY(d.commands().contains("pm list packages -3"));
    QVERIFY(!d.commands().contains("pm clear"));
}

void EnvironmentTest::rejectInputs()
{
    Device d;
    QVERIFY(d.prepare());
    for (const auto &name : {"dev.lab;id", "dev.lab\n", "../dev.lab", "-a", ""}) {
        d.env.packageAction(avd, "stop", name);
        QVERIFY(d.result(false));
    }
    for (const auto &permission : {"android.permission.WRITE_SETTINGS", "ACCESS_FINE_LOCATION",
                                   "android.permission.android.permission.CAMERA", "camera", "CAMERA;id", ""}) {
        d.env.packageAction(avd, "grant", "dev.lab", permission);
        QVERIFY(d.result(false));
    }
    d.env.packageAction(avd, "shell", "dev.lab");
    QVERIFY(d.result(false));
    d.env.packageAction(avd, "install", "local.apk");
    QVERIFY(d.result(false));
    d.env.apply(avd, {{"wifi", "false"}});
    QVERIFY(d.result(false));
    d.env.apply(avd, {{"services", QVariantMap{{"com.android.settings", false}}}});
    QVERIFY(d.result(false));
    QVERIFY(d.commands().isEmpty());
    d.env.apply(avd, {{"apps", QVariantMap{{"dev.lab", false}}}, {"services", QVariantMap{{"com.google.android.tts", false}}}});
    QVERIFY(d.result(false));
    d.env.apply(avd, {{"apps", QVariantMap{{"com.android.settings", false}}}});
    QVERIFY(d.result(false));
    d.env.packageAction(avd, "uninstall", gms);
    QVERIFY(d.result(false));
    QVERIFY(!d.commands().contains("disable-user"));
    QVERIFY(!d.commands().contains("uninstall"));
}

void EnvironmentTest::packageActions()
{
    Device d;
    QVERIFY(d.prepare());
    const auto path = d.sdk.filePath("test app.apk");
    QVERIFY(mark(path));
    d.env.packageAction(avd, "install", path);
    QVERIFY2(d.result(), qPrintable(d.error));
    QVERIFY(d.snapshot.value("packages").toStringList().contains("dev.newapp"));
    for (const auto &action : {"launch", "stop", "disable", "enable", "clear"}) {
        d.env.packageAction(avd, action, "dev.lab");
        QVERIFY2(d.result(), qPrintable(d.error));
        QCOMPARE(d.snapshot.value("disabled").toStringList().contains("dev.lab"), QString(action) == "disable");
    }
    d.env.packageAction(avd, "grant", "dev.lab", "CAMERA");
    QVERIFY2(d.result(), qPrintable(d.error));
    d.env.packageAction(avd, "revoke", "dev.lab", "android.permission.POST_NOTIFICATIONS");
    QVERIFY2(d.result(), qPrintable(d.error));
    d.env.packageAction(avd, "uninstall", "dev.lab");
    QVERIFY2(d.result(), qPrintable(d.error));
    QVERIFY(!d.snapshot.value("packages").toStringList().contains("dev.lab"));
}

void EnvironmentTest::commandFailures()
{
    Device d;
    QVERIFY(d.prepare());
    QVERIFY(mark(d.sdk.filePath("reject")));
    d.env.apply(avd, {{"apps", QVariantMap{{"dev.lab", false}}}, {"wifi", false}});
    QVERIFY(d.result(false));
    QVERIFY(!d.commands().contains("set-wifi-enabled"));
    for (const auto &action : {"clear", "launch", "stop"}) {
        d.env.packageAction(avd, action, "dev.lab");
        QVERIFY(d.result(false));
    }
    QVERIFY(!d.commands().contains("am start"));
    QVERIFY(!d.commands().contains("pm list packages -d"));
    // Удаление вернуло Success, но пакет всё ещё установлен.
    d.env.packageAction(avd, "uninstall", "dev.lab");
    QVERIFY(d.result(false));
    QVERIFY(d.commands().contains("pm list packages -d"));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (QFileInfo(app.applicationFilePath()).fileName() == "adb.exe")
        return mockAdb(app.arguments().mid(1));
    EnvironmentTest suite;
    return QTest::qExec(&suite, argc, argv);
}
