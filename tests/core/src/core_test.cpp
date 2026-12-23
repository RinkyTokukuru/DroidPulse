#include "core/inc/core_test.hpp"
#include "core/inc/paths.hpp"
#include "core/inc/formatting.hpp"
#include "core/inc/redaction.hpp"
#include "core/inc/settings_keys.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

void CoreTest::projectDataLocation()
{
    QTemporaryDir checkout;
    QVERIFY(checkout.isValid());
    const auto previous = qgetenv("APKLAB_DATA");
    const auto restore = qScopeGuard([previous] {
        if (previous.isNull()) qunsetenv("APKLAB_DATA");
        else qputenv("APKLAB_DATA", previous);
    });
    qunsetenv("APKLAB_DATA");
    const auto build = checkout.filePath("build/win64");
    const auto dist = checkout.filePath("dist/DroidPulse");
    const auto data = checkout.filePath("data");
    for (const auto &path : {build, dist, data, checkout.filePath("app")})
        QVERIFY(QDir().mkpath(path));
    QVERIFY(Lab::dataRoot(dist) != data);
    for (const auto *name : {"CMakeLists.txt", "app/main.cpp"}) {
        QFile file(checkout.filePath(name));
        QVERIFY(file.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    }
    QCOMPARE(Lab::dataRoot(build), data);
    QCOMPARE(Lab::dataRoot(dist), data);
    const auto other = checkout.filePath("override");
    QVERIFY(qputenv("APKLAB_DATA", other.toUtf8()));
    QCOMPARE(Lab::dataRoot(dist), other);
    QCOMPARE(Lab::settingsPath(), other + "/settings.ini");
    QCOMPARE(Lab::profilesPath(), other + "/profiles.json");
    QCOMPARE(Lab::historyPath(), other + "/history.sqlite");
    QCOMPARE(Lab::defaultSdkPath(), other + "/sdk");
    QCOMPARE(Lab::defaultAvdPath(), other + "/avd");
    QVERIFY(!QDir(other).exists());
    QCOMPARE(Lab::settingsPath(data), data + "/settings.ini");
    QCOMPARE(Lab::profilesPath(data), data + "/profiles.json");
    QCOMPARE(Lab::historyPath(data), data + "/history.sqlite");
    QCOMPARE(Lab::historyPath("relative"), QDir("relative").absoluteFilePath("history.sqlite"));
    QCOMPARE(Lab::defaultSdkPath(data), data + "/sdk");
    QCOMPARE(Lab::defaultAvdPath(data), data + "/avd");
    qunsetenv("APKLAB_DATA");
    QVERIFY(QDir().rmdir(data));
    QVERIFY(Lab::dataRoot(build) != data);

    const auto oldBuild = checkout.filePath("apk-lab/build/win64");
    const auto legacy = checkout.filePath("apk-lab-data");
    QVERIFY(QDir().mkpath(oldBuild));
    QVERIFY(QDir().mkpath(legacy));
    QVERIFY(Lab::dataRoot(oldBuild) != legacy);
    QFile settings(legacy + "/settings.ini");
    QVERIFY(settings.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    settings.close();
    QCOMPARE(Lab::dataRoot(oldBuild), legacy);
}

void CoreTest::sdkTools()
{
    const QString sdk = "D:/External SDK";
    QCOMPARE(Lab::adbPath(sdk), sdk + "/platform-tools/adb.exe");
    QCOMPARE(Lab::emulatorPath(sdk), sdk + "/emulator/emulator.exe");
    QCOMPARE(Lab::adbPath({}), "/platform-tools/adb.exe");
    QCOMPARE(Lab::emulatorPath({}), "/emulator/emulator.exe");
}

void CoreTest::settingsKeys()
{
    namespace K = Lab::SettingsKeys;
    const QStringList keys{K::sdk, K::avd, K::name, K::lightName, K::imageId, K::mode,
        K::environmentAvd, K::environmentProfiles, K::language, K::theme,
        K::setupOffered, K::licenseSha256, K::acceptedUtc, K::updates, K::repo, K::lastCheck, K::available};
    const QStringList previous{"sdk", "avd", "name", "lightName", "imageId", "mode",
        "environment/avd", "environment/profiles", "ui/language", "ui/theme",
        "android/setupOffered", "android/licenseSha256", "android/acceptedUtc",
        "updates", "repo", "lastCheck", "available"};
    QCOMPARE(keys, previous);
}

void CoreTest::formatting()
{
    const QDateTime local(QDate(2025, 6, 3), QTime(11, 5, 21));
    QCOMPARE(Lab::clockText(local.toMSecsSinceEpoch()), "03.06.2025  11:05:21");
    QCOMPARE(Lab::prettySize(1536), QLocale(QLocale::Russian).formattedDataSize(1536, 1));
}

void CoreTest::redaction()
{
    QCOMPARE(maskSecrets("token=hidden&keep=ok"), "token=***&keep=ok");
    QCOMPARE(maskSecrets("Authorization: Bearer abc\nnext"), "Authorization: ***\nnext");
    QCOMPARE(maskSecrets("https://lab:abc@example.test/path"), "https://lab:***@example.test/path");
}

QTEST_GUILESS_MAIN(CoreTest)
