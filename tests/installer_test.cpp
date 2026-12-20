#include "installer.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using Lab::AndroidMode;

class InstallerTest final : public QObject
{
    Q_OBJECT

    static void touch(const QString &path)
    {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::NewOnly | QIODevice::WriteOnly));
        QCOMPARE(file.write("fixture"), 7);
    }

private slots:
    void selection()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto mode = AndroidMode::Compatible;
        const auto light = AndroidMode::Light;
        QCOMPARE(SdkInstaller::missing(root.path(), mode).size(), 4);
        QCOMPARE(SdkInstaller::missing(root.path(), light).size(), 4);
        QCOMPARE(SdkInstaller::downloadSize(root.path(), mode), 2087222957LL);
        QCOMPARE(SdkInstaller::downloadSize(root.path(), light), 1244248943LL);
        touch(root.filePath("build-tools/34.0.0/aapt2.exe"));
        QCOMPARE(SdkInstaller::missing(root.path(), mode).size(), 3);
        QCOMPARE(SdkInstaller::downloadSize(root.path(), mode), 2087222957LL - 58699878);
        touch(root.filePath("platform-tools/adb.exe"));
        QCOMPARE(SdkInstaller::missing(root.path(), mode).size(), 3);
        for (auto file : {"platform-tools/AdbWinApi.dll", "platform-tools/AdbWinUsbApi.dll",
                          "emulator/emulator.exe", "emulator/qemu/windows-x86_64/qemu-system-x86_64.exe"})
            touch(root.filePath(file));
        QCOMPARE(SdkInstaller::downloadSize(root.path(), mode), 1563721130LL);
        for (auto file : {"system.img", "vendor.img", "userdata.img", "kernel-ranchu", "ramdisk.img"})
            touch(root.filePath(QStringLiteral("system-images/android-34/google_apis/x86_64/") + file));
        QCOMPARE(SdkInstaller::downloadSize(root.path(), mode), 0);
        QVERIFY(SdkInstaller::missing(root.path(), mode).isEmpty());
        QCOMPARE(SdkInstaller::missing(root.path(), light), QStringList{"Android 14 · AOSP x86_64"});
        QCOMPARE(SdkInstaller::downloadSize(root.path(), light), 720747116LL);
        SdkInstaller installer;
        QSignalSpy end(&installer, &SdkInstaller::finished);
        QSignalSpy progress(&installer, &SdkInstaller::progress);
        installer.start(root.path(), mode);
        QTRY_COMPARE(end.size(), 1);
        QVERIFY(end.takeFirst().first().toBool());
        for (auto file : {"system.img", "vendor.img", "userdata.img", "kernel-ranchu", "ramdisk.img"})
            touch(root.filePath(QStringLiteral("system-images/android-34/default/x86_64/") + file));
        QCOMPARE(SdkInstaller::downloadSize(root.path(), light), 0);
        QVERIFY(SdkInstaller::missing(root.path(), light).isEmpty());
        QVERIFY(SdkInstaller::missing(root.path(), mode).isEmpty());
        installer.start(root.path(), light);
        QTRY_COMPARE(end.size(), 1);
        QVERIFY(end.takeFirst().first().toBool());
        QVERIFY(progress.isEmpty());
    }

    void lightDoesNotProvideGoogleApis()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        for (auto file : {"system.img", "vendor.img", "userdata.img", "kernel-ranchu", "ramdisk.img"})
            touch(root.filePath(QStringLiteral("system-images/android-34/default/x86_64/") + file));
        QCOMPARE(SdkInstaller::missing(root.path(), AndroidMode::Light).size(), 3);
        QCOMPARE(SdkInstaller::downloadSize(root.path(), AndroidMode::Light), 523501827LL);
        const auto missing = SdkInstaller::missing(root.path(), AndroidMode::Compatible);
        QCOMPARE(missing.size(), 4);
        QVERIFY(missing.contains("Android 14 · Google APIs x86_64"));
        QVERIFY(!missing.contains("Android 14 · AOSP x86_64"));
    }

    void metadataVerification()
    {
        const QByteArray adb = "7fea85bc18d0480bc81d3603952d666f49496e5a";
        QVERIFY(SdkInstaller::verified(0, 8188601, adb));
        QVERIFY(!SdkInstaller::verified(0, 8188600, adb));
        QVERIFY(!SdkInstaller::verified(0, 8188601, QByteArray(40, '0')));
        QVERIFY(SdkInstaller::verified(1, 58699878, "f16ccffd34de8790dede813a6c7d8e2c11a27b50"));
        QVERIFY(SdkInstaller::verified(2, 456613348, "7599293267e61ce67423f87848ff8219da09258b"));
        QVERIFY(SdkInstaller::verified(3, 1563721130, "e0f6c9a0691aa27bd597d0deb1bcfdc943ac8ca7"));
        QVERIFY(SdkInstaller::verified(4, 720747116, "5f6a249f9bc3b1b4c459b13ce2eb646c9680bed1"));
        QVERIFY(!SdkInstaller::verified(4, 720747116, "e0f6c9a0691aa27bd597d0deb1bcfdc943ac8ca7"));
    }

    void cancellationAndErrors()
    {
        SdkInstaller installer;
        QSignalSpy end(&installer, &SdkInstaller::finished);
        QSignalSpy progress(&installer, &SdkInstaller::progress);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        installer.start(root.path(), AndroidMode::Light);
        installer.cancel();
        QTRY_COMPARE(end.size(), 1);
        QVERIFY(!end.first().first().toBool());
        QVERIFY(end.takeFirst().last().toString().contains("отменена"));
        installer.start("relative/path", AndroidMode::Compatible);
        QTRY_COMPARE(end.size(), 1);
        QVERIFY(!end.takeFirst().first().toBool());
        const auto conflict = root.filePath("emulator/keep.txt");
        touch(conflict);
        installer.start(root.path(), AndroidMode::Light);
        QTRY_COMPARE(end.size(), 1);
        QVERIFY(!end.first().first().toBool());
        QVERIFY(end.first().last().toString().contains("emulator"));
        QFile previous(conflict);
        QVERIFY(previous.open(QIODevice::ReadOnly));
        QCOMPARE(previous.readAll(), "fixture");
        QVERIFY(progress.isEmpty());
    }

    void googleDownload()
    {
        if (qEnvironmentVariable("APKLAB_TEST_GOOGLE") != "1")
            QSKIP("Set APKLAB_TEST_GOOGLE=1 for the optional direct Google download test");
        QVERIFY(QFileInfo::exists(qEnvironmentVariable("ANDROID_HOME")+"/licenses/android-sdk-license"));
        QTemporaryDir root(QCoreApplication::applicationDirPath()+"/../sdk-test-XXXXXX");
        QVERIFY(root.isValid());
        // Avoid downloading another 2 GB of virtualization components in CI.
        for (auto file : {"emulator/emulator.exe", "emulator/qemu/windows-x86_64/qemu-system-x86_64.exe"})
            touch(root.filePath(file));
        for (auto file : {"system.img", "vendor.img", "userdata.img", "kernel-ranchu", "ramdisk.img"})
            touch(root.filePath(QStringLiteral("system-images/android-34/google_apis/x86_64/") + file));
        SdkInstaller installer;
        QSignalSpy end(&installer,&SdkInstaller::finished);
        installer.start(root.path(), AndroidMode::Compatible);
        QTRY_COMPARE_WITH_TIMEOUT(end.size(),1,150000);
        QVERIFY2(end.first().first().toBool(),qPrintable(end.first().last().toString()));
        QVERIFY(SdkInstaller::missing(root.path(), AndroidMode::Compatible).isEmpty());
        QCOMPARE(QProcess::execute(root.filePath("platform-tools/adb.exe"),{"version"}),0);
        QCOMPARE(QProcess::execute(root.filePath("build-tools/36.0.0/aapt2.exe"),{"version"}),0);
    }

    void aospDownload()
    {
        if (qEnvironmentVariable("APKLAB_TEST_AOSP") != "1")
            QSKIP("Optional AOSP download into an existing licensed ANDROID_HOME");
        const auto sdkRoot = QDir::fromNativeSeparators(qEnvironmentVariable("ANDROID_HOME"));
        QVERIFY2(QDir::isAbsolutePath(sdkRoot) && QDir(sdkRoot).exists() && !QDir(sdkRoot).isRoot(),
                 "Set ANDROID_HOME to an existing SDK directory");
        const QDir sdk(sdkRoot);
        QFile license(sdk.filePath("licenses/android-sdk-license"));
        QVERIFY(license.open(QIODevice::ReadOnly));
        QVERIFY2(license.readAll().contains("24333f8a63b6825ea9c5514f83c2829b004d1fee"),
                 "Android SDK license has not been accepted for this SDK");
        const auto mode = AndroidMode::Light;
        const auto todo = SdkInstaller::missing(sdkRoot, mode);
        if (todo.isEmpty())
            QSKIP("AOSP image already installed. No files replaced.");
        QCOMPARE(todo, QStringList{"Android 14 · AOSP x86_64"});
        QCOMPARE(SdkInstaller::downloadSize(sdkRoot, mode), 720747116LL);
        const auto target = sdk.filePath("system-images/android-34/default/x86_64");
        QVERIFY2(!QFileInfo::exists(target), "The AOSP target already exists, leaving it untouched");
        const auto compatibleBefore = SdkInstaller::missing(sdkRoot, AndroidMode::Compatible);
        SdkInstaller installer;
        QSignalSpy end(&installer, &SdkInstaller::finished);
        installer.start(sdkRoot, mode);
        QVERIFY2(end.wait(25 * 60 * 1000), "AOSP download timeout");
        QVERIFY2(end.first().first().toBool(), qPrintable(end.first().last().toString()));
        QVERIFY(SdkInstaller::missing(sdkRoot, mode).isEmpty());
        QCOMPARE(SdkInstaller::missing(sdkRoot, AndroidMode::Compatible), compatibleBefore);
        QVERIFY(QFileInfo(target + "/system.img").size() > 0);
    }
};

QTEST_GUILESS_MAIN(InstallerTest)
#include "installer_test.moc"
