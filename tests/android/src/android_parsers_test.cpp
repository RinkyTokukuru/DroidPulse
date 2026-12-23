#include "android/inc/android_parsers_test.hpp"
#include "android/inc/android_parsers.hpp"

#include <QTest>

void AndroidParsersTest::validPackageNames()
{
    QVERIFY(AndroidParsers::validPackage("org.lab_2.DroidPulse"));
    QVERIFY(AndroidParsers::validPackage("android"));
    for (auto invalid : {"", ".name", "a..b", "package; exit", "x\n", "a$HOME", "-d", "com.foo:remote"})
        QVERIFY(!AndroidParsers::validPackage(invalid));
}

void AndroidParsersTest::deviceDiscovery()
{
    const auto devices = AndroidParsers::onlineDevices(
        "List of devices attached\r\n"
        "emulator-5554\tdevice\r\n"
        "offline-01\toffline\r\n"
        "android-01\tunauthorized\r\n"
        "192.168.1.5:5555 device product:demo\n");
    QCOMPARE(devices, QStringList({"emulator-5554", "192.168.1.5:5555"}));
}

void AndroidParsersTest::manifestFields()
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
    const QString base = "package: name='com.sample'\napplication-label:'Sample'\napplication-label-ru:'Пример'\n";
    QCOMPARE(AndroidParsers::manifest(base, nullptr, "en").value("label").toString(), "Sample");
    const auto both = base + "application-label-en:'Example'\n";
    QCOMPARE(AndroidParsers::manifest(both, nullptr, "en").value("label").toString(), "Example");
    QCOMPARE(AndroidParsers::manifest(both, nullptr, "ru").value("label").toString(), QString("Пример"));
    QCOMPARE(AndroidParsers::manifest("package: name='com.sample'\napplication-label:'Only'\n",nullptr,"ru")
                 .value("label").toString(), "Only");
}

void AndroidParsersTest::installedVersion()
{
    const QString output =
        "Packages:\r\n  Package [dev.lab.extra] (a123):\r\n    versionName=unrelated\r\n"
        "  Package [dev.lab] (b123):\r\n    versionCode=42 minSdk=28\r\n    versionName=2.3 beta 4\r\n"
        "Hidden system packages:\r\n  Package [dev.lab] (c123):\r\n    versionName=factory\r\n";
    QCOMPARE(AndroidParsers::installedVersion(output, "dev.lab"), "2.3 beta 4");
    QVERIFY(AndroidParsers::installedVersion(output, "dev.other").isEmpty());
    QVERIFY(AndroidParsers::installedVersion("Package [dev.lab]\n versionName=null\n", "dev.lab").isEmpty());
    QVERIFY(AndroidParsers::installedVersion("Package [dev.lab]\n versionName= \n versionCode=99", "dev.lab").isEmpty());
    QVERIFY(AndroidParsers::installedVersion("Package [dev.lab]\nPackage [other]\n versionName=9", "dev.lab").isEmpty());
    QVERIFY(AndroidParsers::installedVersion("Hidden system packages:\nPackage [dev.lab]\n versionName=9", "dev.lab").isEmpty());
}

void AndroidParsersTest::nestedComponents()
{
    const auto result = AndroidParsers::components(
        "  E: activity (line=6)\n    A: http://schemas.android.com/apk/res/android:name(0x01010003)=\".Main\" (Raw: \".Main\")\n"
        "    E: intent-filter (line=7)\n      E: action (line=8)\n        A: android:name=\"SKIP\"\n"
        "  E: service (line=10)\n    A: android:name=\"com.sample.Service\"\n"
        "  E: activity-alias (line=12)\n    A: android:name=\".Alias\"\n");
    QCOMPARE(result, QStringList({"activity   .Main", "service   com.sample.Service", "activity-alias   .Alias"}));
}

void AndroidParsersTest::multiProcess()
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

void AndroidParsersTest::singleProcess()
{
    const auto data = AndroidParsers::measurements("123 com.sample\n TOTAL PSS: 51200 TOTAL RSS: 81920\n", "com.sample");
    QCOMPARE(data.value("ram").toDouble(), 50.);
    QVERIFY(!data.contains("cpu"));
    const auto absent = AndroidParsers::measurements("1 init\nNo process found\n", "com.sample");
    QVERIFY(absent.value("pids").toStringList().isEmpty());
    QVERIFY(!absent.contains("ram"));
}

void AndroidParsersTest::commandReplies()
{
    using namespace AndroidParsers;
    QCOMPARE(avdName("Demo\r\nOK\r\n"), "Demo");
    QCOMPARE(avdName("Demo"), "Demo");
    QVERIFY(avdName("KO: unknown command").isEmpty());
    QVERIFY(avdName("KO").isEmpty());
    QVERIFY(accelerationAvailable("accel:\n0\nWHPX is installed and usable."));
    QVERIFY(accelerationAvailable("WHPX is operational"));
    QVERIFY(!accelerationAvailable("accel:\n0\nWHPX is not installed"));
    QVERIFY(!accelerationAvailable("accel:\n1\nWHPX is operational"));
    QCOMPARE(launchTime("Status: ok\nTotalTime: 235\n"), "235");
    QVERIFY(launchTime("ThisTime: 12").isEmpty());
    QVERIFY(landscapeLocked("lock 3"));
    QVERIFY(!landscapeLocked("free"));
    QVERIFY(!landscapeLocked("lock 0"));
}

void AndroidParsersTest::logcatProcesses()
{
    using AndroidParsers::announcedPid;
    QCOMPARE(announcedPid("ActivityManager: Start proc 42:dev.demo:sync/u0a123", "dev.demo"), "42");
    QCOMPARE(announcedPid("AndroidRuntime: Process: dev.demo, PID: 205", "dev.demo"), "205");
    QVERIFY(announcedPid("AndroidRuntime: Process: dev.demo2, PID: 206", "dev.demo").isEmpty());
}

QTEST_GUILESS_MAIN(AndroidParsersTest)
