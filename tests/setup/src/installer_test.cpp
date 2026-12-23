#include "setup/inc/installer_test.hpp"

#include "setup/inc/installer.hpp"
#include "images/inc/image_catalog.hpp"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using Lab::ImageCatalog;

namespace {
int imagePackageIndex(const QString &id)
{
    // В списке установщика за тремя инструментами SDK следуют образы из каталога.
    const auto index = ImageCatalog::all().indexOf(ImageCatalog::get(id));
    return index < 0 ? -1 : 3 + int(index);
}
}

void InstallerTest::touch(const QString &path)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    QCOMPARE(file.write("fixture"), 7);
}

void InstallerTest::selection()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto imageId = ImageCatalog::google34Id();
    const auto aosp = ImageCatalog::aosp34Id();
    QCOMPARE(SdkInstaller::missing(root.path(), imageId).size(), 4);
    QCOMPARE(SdkInstaller::missing(root.path(), aosp).size(), 4);
    QCOMPARE(SdkInstaller::downloadSize(root.path(), imageId), 2087222957LL);
    QCOMPARE(SdkInstaller::downloadSize(root.path(), aosp), 1244248943LL);
    touch(root.filePath("build-tools/34.0.0/aapt2.exe"));
    QCOMPARE(SdkInstaller::missing(root.path(), imageId).size(), 3);
    QCOMPARE(SdkInstaller::downloadSize(root.path(), imageId), 2087222957LL - 58699878);
    touch(root.filePath("platform-tools/adb.exe"));
    QCOMPARE(SdkInstaller::missing(root.path(), imageId).size(), 3);
    for (auto file : {"platform-tools/AdbWinApi.dll", "platform-tools/AdbWinUsbApi.dll",
                      "emulator/emulator.exe", "emulator/qemu/windows-x86_64/qemu-system-x86_64.exe"})
        touch(root.filePath(file));
    QCOMPARE(SdkInstaller::downloadSize(root.path(), imageId), 1563721130LL);
    for (auto file : {"system.img", "vendor.img", "userdata.img", "kernel-ranchu", "ramdisk.img"})
        touch(root.filePath(QStringLiteral("system-images/android-34/google_apis/x86_64/") + file));
    QCOMPARE(SdkInstaller::downloadSize(root.path(), imageId), 0);
    QVERIFY(SdkInstaller::missing(root.path(), imageId).isEmpty());
    QCOMPARE(SdkInstaller::missing(root.path(), aosp), QStringList{"AOSP · Android 14 · API 34 · x86_64"});
    QCOMPARE(SdkInstaller::downloadSize(root.path(), aosp), 720747116LL);
    SdkInstaller installer;
    QSignalSpy end(&installer, &SdkInstaller::finished);
    QSignalSpy progress(&installer, &SdkInstaller::progress);
    installer.start(root.path(), imageId);
    QTRY_COMPARE(end.size(), 1);
    QVERIFY(end.takeFirst().first().toBool());
    for (auto file : {"system.img", "vendor.img", "userdata.img", "kernel-ranchu", "ramdisk.img"})
        touch(root.filePath(QStringLiteral("system-images/android-34/default/x86_64/") + file));
    QCOMPARE(SdkInstaller::downloadSize(root.path(), aosp), 0);
    QVERIFY(SdkInstaller::missing(root.path(), aosp).isEmpty());
    QVERIFY(SdkInstaller::missing(root.path(), imageId).isEmpty());
    installer.start(root.path(), aosp);
    QTRY_COMPARE(end.size(), 1);
    QVERIFY(end.takeFirst().first().toBool());
    QVERIFY(progress.isEmpty());
}

void InstallerTest::aospDoesNotProvideGoogleApis()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    for (auto file : {"system.img", "vendor.img", "userdata.img", "kernel-ranchu", "ramdisk.img"})
        touch(root.filePath(QStringLiteral("system-images/android-34/default/x86_64/") + file));
    QCOMPARE(SdkInstaller::missing(root.path(), ImageCatalog::aosp34Id()).size(), 3);
    QCOMPARE(SdkInstaller::downloadSize(root.path(), ImageCatalog::aosp34Id()), 523501827LL);
    const auto missing = SdkInstaller::missing(root.path(), ImageCatalog::google34Id());
    QCOMPARE(missing.size(), 4);
    QVERIFY(missing.contains("Google APIs · Android 14 · API 34 · x86_64"));
    QVERIFY(!missing.contains("AOSP · Android 14 · API 34 · x86_64"));
}

void InstallerTest::catalog()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto &catalog = ImageCatalog::all();
    QVERIFY(catalog.size() >= 10);
    QSet<QString> ids, urls, targets;
    for (const auto &image : catalog) {
        QVERIFY(image.valid());
        ids.insert(image.id);
        urls.insert(image.url());
        targets.insert(image.target());
        QCOMPARE(image.sha1.size(), 40);
        QVERIFY(image.expandedBytes > image.bytes);
        QCOMPARE(SdkInstaller::missing(root.path(), image.id).size(), 4);
        QCOMPARE(SdkInstaller::missing(root.path(), image.id).last(), image.label());
        QCOMPARE(SdkInstaller::downloadSize(root.path(), image.id), 523501827LL + image.bytes);
        for (const auto &name : ImageCatalog::requiredFiles())
            touch(root.filePath(image.target() + "/" + name));
        touch(root.filePath(image.target() + "/userdata.img"));
        QCOMPARE(SdkInstaller::downloadSize(root.path(), image.id), 523501827LL);
        QCOMPARE(SdkInstaller::downloadSize(root.path(), image.id, true), 523501827LL + image.bytes);
    }
    QCOMPARE(ids.size(), catalog.size());
    QCOMPARE(urls.size(), catalog.size());
    QCOMPARE(targets.size(), catalog.size());
    SdkInstaller installer;
    QSignalSpy end(&installer, &SdkInstaller::finished);
    QSignalSpy progress(&installer, &SdkInstaller::progress);
    const QStringList invalid{"", "system-images;android-32;default;x86_64", "../sdk",
                              catalog.first().target(), root.filePath(catalog.first().target()), catalog.first().label()};
    for (const auto &id : invalid) {
        QVERIFY(!ImageCatalog::get(id).valid());
        QVERIFY(!SdkInstaller::missing(root.path(), id).isEmpty());
        QCOMPARE(SdkInstaller::downloadSize(root.path(), id), 0);
        installer.start(root.path(), id);
        QTRY_COMPARE(end.size(), 1);
        QVERIFY(!end.takeFirst().first().toBool());
        QVERIFY(progress.isEmpty());
    }
}

void InstallerTest::generatedDataDisk()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    Lab::Config cfg;
    cfg.imageId = "system-images;android-36;default;x86_64";
    cfg.sdk = root.filePath("sdk");
    for (const auto *name : {"build-tools/36.0.0/aapt2.exe", "platform-tools/adb.exe", "platform-tools/AdbWinApi.dll",
                             "platform-tools/AdbWinUsbApi.dll", "emulator/emulator.exe",
                             "emulator/qemu/windows-x86_64/qemu-system-x86_64.exe"})
        touch(cfg.sdk + "/" + name);
    const auto &pkg = cfg.image();
    QVERIFY(pkg.valid());
    const auto input = root.filePath("x86_64");
    for (const auto &name : ImageCatalog::requiredFiles()) touch(input + "/" + name);
    QVERIFY(!pkg.complete(input));
    touch(input + "/data/empty_data_disk");
    QVERIFY(!pkg.complete(input));
    QFile source(input + "/source.properties");
    QVERIFY(source.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    source.write("Pkg.Revision=2\nAndroidVersion.ApiLevel=36\nSystemImage.TagId=default\nSystemImage.Abi=x86_64\n");
    source.close();
    QVERIFY(pkg.complete(input));
    QVERIFY(!ImageCatalog::get(ImageCatalog::aosp34Id()).complete(input));
    const auto tar = QDir(qEnvironmentVariable("SystemRoot")).filePath("System32/tar.exe");
    QCOMPARE(QProcess::execute(tar, {"-a","-cf",root.filePath("package.zip"),"-C",root.path(),"x86_64"}), 0);
    SdkInstaller installer;
    const int index = imagePackageIndex(pkg.id);
    QVERIFY(index >= 0);
    try { installer.deployPackage(cfg, root.path(), index, false); }
    catch (const QString &error) { QFAIL(qPrintable(error)); }
    QVERIFY(SdkInstaller::missing(cfg.sdk, cfg.imageId).isEmpty());
    QVERIFY(QFileInfo::exists(cfg.imageDir() + "/.droidpulse-image.json"));
    QVERIFY(!QFileInfo::exists(cfg.imageDir() + "/userdata.img"));

    // Новая схема диска требует явного маркера и метаданных нужного пакета.
    const auto api34 = ImageCatalog::get(ImageCatalog::aosp34Id());
    for (int rev : {2, 4}) {
        const auto dir = root.filePath(QStringLiteral("revision-%1").arg(rev));
        for (const auto &name : ImageCatalog::requiredFiles()) touch(dir + "/" + name);
        QFile meta(dir + "/source.properties");
        QVERIFY(meta.open(QIODevice::NewOnly | QIODevice::WriteOnly));
        meta.write("Pkg.Revision=" + QByteArray::number(rev) +
                   "\nAndroidVersion.ApiLevel=34\nSystemImage.TagId=default\nSystemImage.Abi=x86_64\n");
        meta.close();
        QVERIFY(!api34.complete(dir));
        touch(dir + "/data/empty_data_disk");
        QCOMPARE(api34.complete(dir), rev == 4);
    }
}

void InstallerTest::metadataVerification()
{
    const QByteArray adb = "7fea85bc18d0480bc81d3603952d666f49496e5a";
    QVERIFY(SdkInstaller::verified(0, 8188601, adb));
    QVERIFY(!SdkInstaller::verified(0, 8188600, adb));
    QVERIFY(!SdkInstaller::verified(0, 8188601, QByteArray(40, '0')));
    QVERIFY(SdkInstaller::verified(1, 58699878, "f16ccffd34de8790dede813a6c7d8e2c11a27b50"));
    QVERIFY(SdkInstaller::verified(2, 456613348, "7599293267e61ce67423f87848ff8219da09258b"));
    const int google = imagePackageIndex(ImageCatalog::google34Id());
    const int aosp = imagePackageIndex(ImageCatalog::aosp34Id());
    QVERIFY(google >= 0 && aosp >= 0);
    QVERIFY(SdkInstaller::verified(google, 1563721130, "e0f6c9a0691aa27bd597d0deb1bcfdc943ac8ca7"));
    QVERIFY(SdkInstaller::verified(aosp, 720747116, "5f6a249f9bc3b1b4c459b13ce2eb646c9680bed1"));
    QVERIFY(!SdkInstaller::verified(aosp, 720747116, "e0f6c9a0691aa27bd597d0deb1bcfdc943ac8ca7"));
}

void InstallerTest::cancellationAndErrors()
{
    SdkInstaller installer;
    QSignalSpy end(&installer, &SdkInstaller::finished);
    QSignalSpy progress(&installer, &SdkInstaller::progress);
    QTemporaryDir root;
    QVERIFY(root.isValid());
    installer.start(root.path(), ImageCatalog::aosp34Id());
    installer.cancel();
    QTRY_COMPARE(end.size(), 1);
    QVERIFY(!end.first().first().toBool());
    QVERIFY(end.takeFirst().last().toString().contains("отменена"));
    installer.start("relative/path", ImageCatalog::google34Id());
    QTRY_COMPARE(end.size(), 1);
    QVERIFY(!end.takeFirst().first().toBool());
    const auto conflict = root.filePath("emulator/keep.txt");
    touch(conflict);
    installer.start(root.path(), ImageCatalog::aosp34Id());
    QTRY_COMPARE(end.size(), 1);
    QVERIFY(!end.first().first().toBool());
    QVERIFY(end.first().last().toString().contains("emulator"));
    QFile previous(conflict);
    QVERIFY(previous.open(QIODevice::ReadOnly));
    QCOMPARE(previous.readAll(), "fixture");
    QVERIFY(progress.isEmpty());
}

void InstallerTest::googleDownload()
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
    installer.start(root.path(), ImageCatalog::google34Id());
    QTRY_COMPARE_WITH_TIMEOUT(end.size(),1,150000);
    QVERIFY2(end.first().first().toBool(),qPrintable(end.first().last().toString()));
    QVERIFY(SdkInstaller::missing(root.path(), ImageCatalog::google34Id()).isEmpty());
    QCOMPARE(QProcess::execute(root.filePath("platform-tools/adb.exe"),{"version"}),0);
    QCOMPARE(QProcess::execute(root.filePath("build-tools/36.0.0/aapt2.exe"),{"version"}),0);
}

void InstallerTest::aospDownload()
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
    const auto imageId = ImageCatalog::aosp34Id();
    const auto todo = SdkInstaller::missing(sdkRoot, imageId);
    if (todo.isEmpty())
        QSKIP("AOSP image already installed. No files replaced.");
    QCOMPARE(todo, QStringList{"AOSP · Android 14 · API 34 · x86_64"});
    QCOMPARE(SdkInstaller::downloadSize(sdkRoot, imageId), 720747116LL);
    const auto target = sdk.filePath("system-images/android-34/default/x86_64");
    QVERIFY2(!QFileInfo::exists(target), "The AOSP target already exists, leaving it untouched");
    const auto compatibleBefore = SdkInstaller::missing(sdkRoot, ImageCatalog::google34Id());
    SdkInstaller installer;
    QSignalSpy end(&installer, &SdkInstaller::finished);
    installer.start(sdkRoot, imageId);
    QVERIFY2(end.wait(25 * 60 * 1000), "AOSP download timeout");
    QVERIFY2(end.first().first().toBool(), qPrintable(end.first().last().toString()));
    QVERIFY(SdkInstaller::missing(sdkRoot, imageId).isEmpty());
    QCOMPARE(SdkInstaller::missing(sdkRoot, ImageCatalog::google34Id()), compatibleBefore);
    QVERIFY(QFileInfo(target + "/system.img").size() > 0);
}

QTEST_GUILESS_MAIN(InstallerTest)
