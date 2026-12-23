#include "android/inc/apk_analyzer_test.hpp"
#include "android/inc/android.hpp"

#include <QDir>
#include <QSignalSpy>
#include <QTest>

void ApkAnalyzerTest::missingFile()
{
    AndroidController android;
    QSignalSpy results(&android, &AndroidController::analyzed);
    QSignalSpy messages(&android, &AndroidController::message);
    const auto first = android.analyze(":/missing.apk");
    const auto second = android.analyze(":/missing.apk");
    QVERIFY(first != second);
    QTRY_COMPARE(results.size(), 2);
    QVERIFY(results.first().at(1).toMap().isEmpty());
    QCOMPARE(results.first().at(2).toULongLong(), first);
    QCOMPARE(results.last().at(2).toULongLong(), second);
    QCOMPARE(messages.size(), 2);
    QVERIFY(messages.first().last().toBool());
}

void ApkAnalyzerTest::fixtureIfBuilt()
{
    auto fixture = qEnvironmentVariable("APKLAB_TEST_APK");
    if (fixture.isEmpty()) fixture = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../../private/fixture/demo.apk");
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

QTEST_GUILESS_MAIN(ApkAnalyzerTest)
