#include "android/inc/platform_test.hpp"
#include "android/inc/platform.hpp"

#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

using Lab::ImageCatalog;

namespace {
bool writeTestFile(const QString &path, const QByteArray &bytes = {})
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly)
        && file.write(bytes) == bytes.size() && file.flush();
}

QByteArray readTestFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeImage(const QString &dir, bool generated = false)
{
    for (const auto &name : ImageCatalog::requiredFiles())
        if (!writeTestFile(dir + "/" + name, "fixture")) return false;
    return writeTestFile(dir + (generated ? "/data/empty_data_disk" : "/userdata.img"), "data");
}
}

void PlatformTest::newProfileOnly()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    Lab::Config cfg{root.filePath("sdk"), root.filePath("avd"), "Demo"};
    QCOMPARE(cfg.imageId, ImageCatalog::google34Id());
    QCOMPARE(cfg.imageDir(), cfg.sdk + "/system-images/android-34/google_apis/x86_64");
    QVERIFY(writeTestFile(cfg.sdk + "/emulator/emulator.exe"));
    QVERIFY(writeTestFile(cfg.sdk + "/platform-tools/adb.exe"));
    QVERIFY(writeImage(cfg.imageDir()));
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

    cfg.imageId = ImageCatalog::aosp34Id();
    cfg.name = cfg.lightName;
    QCOMPARE(cfg.name, "APK_Lab_34_AOSP");
    QCOMPARE(cfg.imageDir(), cfg.sdk + "/system-images/android-34/default/x86_64");
    QVERIFY(cfg.profileError().contains("AOSP"));
    QVERIFY(writeImage(cfg.imageDir()));
    QCOMPARE(cfg.createProfile(), QString());
    QFile aosp(cfg.avd + "/APK_Lab_34_AOSP.avd/config.ini");
    QVERIFY(aosp.open(QIODevice::ReadOnly));
    const auto light = aosp.readAll();
    QVERIFY(light.contains("image.sysdir.1=system-images/android-34/default/x86_64/\n"));
    QVERIFY(light.contains("tag.id=default\ntag.display=Default\n"));
    QVERIFY(!light.contains("google_apis"));
    aosp.close();
    QCOMPARE(cfg.createProfile(), QString());

    // Уровень API совпадает, но данные другого образа нельзя менять.
    cfg.name = "Demo";
    const auto index = Lab::fingerprint(cfg.avd + "/Demo.ini");
    QVERIFY(cfg.createProfile().contains("другой образ"));
    QCOMPARE(Lab::fingerprint(cfg.avd + "/Demo.ini"), index);
    QVERIFY(config.open(QIODevice::ReadOnly));
    QCOMPARE(config.readAll(), customized);
    cfg.imageId = ImageCatalog::google34Id();
    cfg.name = "APK_Lab_34_AOSP";
    QVERIFY(cfg.createProfile().contains("другой образ"));
    QVERIFY(aosp.open(QIODevice::ReadOnly));
    QCOMPARE(aosp.readAll(), light);
}

void PlatformTest::migrateProfileNames()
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
    QCOMPARE(cfg.imageId, ImageCatalog::aosp34Id());
    QCOMPARE(cfg.name, "APK_Lab_34_AOSP");
    QCOMPARE(cfg.compatibleName, "APK_Lab_34");
    // A 1.1 user could have kept the standard AVD without saving settings.
    QVERIFY(QDir().mkpath(cfg.avd));
    QFile index(cfg.avd + "/APK_Lab_34.ini");
    QVERIFY(index.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    index.write("target=android-34\n");
    index.close();
    cfg = Lab::Config::read();
    QCOMPARE(cfg.imageId, ImageCatalog::google34Id());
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
    QCOMPARE(cfg.imageId, ImageCatalog::google34Id());
    QCOMPARE(cfg.name, "GoogleCustom");
    QCOMPARE(cfg.avd, root.filePath("my avds"));
    QCOMPARE(cfg.sdk, root.filePath("my sdk"));
    QCOMPARE(cfg.lightName, "APK_Lab_34_AOSP");
    {
        QSettings old(settings, QSettings::IniFormat);
        old.setValue("lightName", "AospCustom");
        old.setValue("mode", "light");
    }
    const auto original = readTestFile(settings);
    cfg = Lab::Config::read();
    QCOMPARE(readTestFile(settings), original);
    QCOMPARE(cfg.imageId, ImageCatalog::aosp34Id());
    QCOMPARE(cfg.name, "AospCustom");
    QCOMPARE(cfg.compatibleName, "GoogleCustom");
    cfg.imageId = ImageCatalog::google34Id();
    cfg.name = "GoogleNew";
    cfg.sdk = root.filePath("new sdk");
    cfg.avd = root.filePath("new avds");
    QVERIFY(cfg.savePaths());
    cfg = Lab::Config::read();
    QCOMPARE(cfg.sdk, root.filePath("new sdk"));
    QCOMPARE(cfg.avd, root.filePath("new avds"));
    QCOMPARE(cfg.imageId, ImageCatalog::aosp34Id());
    QCOMPARE(cfg.name, "AospCustom");
    QCOMPARE(cfg.compatibleName, "GoogleCustom");
    QSettings saved(settings, QSettings::IniFormat);
    saved.setValue("imageId", ImageCatalog::google34Id());
    saved.sync();
    cfg = Lab::Config::read();
    QCOMPARE(cfg.name, "GoogleCustom");
    QCOMPARE(cfg.imageId, ImageCatalog::google34Id());
    saved.setValue("imageId", "../unknown");
    saved.sync();
    cfg = Lab::Config::read();
    QCOMPARE(cfg.imageId, "../unknown");
    QVERIFY(!cfg.image().valid());
    QVERIFY(cfg.imageDir().isEmpty());
    QVERIFY(!cfg.avdError().isEmpty());
}

void PlatformTest::savePaths()
{
    const auto previous = qgetenv("APKLAB_DATA");
    const auto restore = qScopeGuard([previous] {
        if (previous.isNull()) qunsetenv("APKLAB_DATA");
        else qputenv("APKLAB_DATA", previous);
    });
    for (const bool oldGoogle : {false, true}) {
        for (const bool newGoogle : {false, true}) {
            QTemporaryDir root;
            QVERIFY(root.isValid());
            QVERIFY(qputenv("APKLAB_DATA", root.path().toUtf8()));
            const auto oldHome = root.filePath("avd");
            const auto newHome = root.filePath("new home");
            const auto file = root.filePath("settings.ini");
            if (oldGoogle) QVERIFY(writeTestFile(oldHome + "/APK_Lab_34.ini", "target=android-34"));
            if (newGoogle) QVERIFY(writeTestFile(newHome + "/APK_Lab_34.ini", "target=android-34"));
            const auto before = Lab::Config::read();
            QCOMPARE(before.imageId == ImageCatalog::google34Id(), oldGoogle);
            QVERIFY(!QFileInfo::exists(file));
            auto next = before;
            next.sdk = root.filePath("other sdk");
            QVERIFY(next.savePaths());
            QCOMPARE(QSettings(file, QSettings::IniFormat).allKeys(), QStringList({"avd", "sdk"}));
            next.avd = newHome;
            // Сохраняться должны только пути, независимо от параметров активного профиля.
            next.imageId = "system-images;android-36;default;x86_64";
            next.name = "UserPhone";
            QVERIFY(next.savePaths());
            const auto after = Lab::Config::read();
            QCOMPARE(after.imageId, before.imageId);
            QCOMPARE(after.name, before.name);
            QCOMPARE(after.avd, newHome);
            QCOMPARE(after.sdk, next.sdk);
            const QSettings saved(file, QSettings::IniFormat);
            QCOMPARE(saved.contains("imageId"), oldGoogle != newGoogle);
            QVERIFY(!saved.contains("mode"));
            QVERIFY(!saved.contains("name"));
            QVERIFY(!saved.contains("lightName"));
            QVERIFY(!saved.contains("environment/avd"));
            QVERIFY(!QFileInfo::exists(root.filePath("profiles.json")));
        }
    }
    QTemporaryDir bad;
    QVERIFY(bad.isValid());
    QVERIFY(qputenv("APKLAB_DATA", bad.path().toUtf8()));
    QVERIFY(QDir().mkpath(bad.filePath("settings.ini")));
    QString error;
    QVERIFY(!Lab::Config::read(&error).savePaths());
    QVERIFY(!error.isEmpty());
}

void PlatformTest::avdNames()
{
    for (const auto &name : QStringList{"", ".", "..", ".hidden", "../bad", "NUL", "con.txt", "a/b",
            "LPT2", "Com1", "Aux.abc", "PrN", "ends.", "bad\n", "a:b", "a b", QString(64, 'x')})
        QVERIFY2(!Lab::Config::validAvdName(name),qPrintable(name));
    for (const auto &name : QStringList{"Pixel_4", "qa-34.1", "a.b", "NULmore", QString(63, 'x')})
        QVERIFY2(Lab::Config::validAvdName(name),qPrintable(name));
}

void PlatformTest::imageProfiles()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    Lab::Config cfg{root.filePath("sdk"), root.filePath("avd"), "Demo"};
    QVERIFY(writeTestFile(cfg.sdk+"/emulator/emulator.exe"));
    QVERIFY(writeTestFile(cfg.sdk+"/platform-tools/adb.exe"));
    QCOMPARE(cfg.image().apiLevel, 34);
    for (const auto &image : ImageCatalog::all()) {
        cfg.imageId = image.id;
        cfg.name = QString("Test_%1_%2_%3").arg(image.apiLevel).arg(image.tag, image.abi);
        QCOMPARE(cfg.imageDir(), cfg.sdk + "/" + image.target());
        QVERIFY(!cfg.imageInstalled());
        QVERIFY(!cfg.createProfile().isEmpty());
        QVERIFY(!QFileInfo::exists(cfg.avd + "/" + cfg.name + ".ini"));
        QVERIFY(writeImage(cfg.imageDir()));
        QVERIFY(cfg.imageInstalled());
        QCOMPARE(cfg.createProfile(), QString());
        const auto path = cfg.avd + "/" + cfg.name;
        const auto index = readTestFile(path + ".ini");
        const auto config = readTestFile(path + ".avd/config.ini");
        QVERIFY(index.contains("target=android-" + QByteArray::number(image.apiLevel) + "\n"));
        QVERIFY(config.contains("image.sysdir.1=" + image.target().toUtf8() + "/\n"));
        QVERIFY(config.contains("tag.id=" + image.tag.toUtf8() + "\n"));
        QVERIFY(config.contains("abi.type=" + image.abi.toUtf8() + "\n"));
        QVERIFY(config.contains("hw.cpu.arch=" + image.abi.toUtf8() + "\n"));
        QCOMPARE(cfg.avdError(), QString());
        QCOMPARE(cfg.profileError(), QString());
        QCOMPARE(cfg.createProfile(), QString());
        auto wrong = cfg;
        wrong.imageId = image.id == ImageCatalog::google34Id() ? ImageCatalog::aosp34Id() : ImageCatalog::google34Id();
        wrong.width = 1080;
        QVERIFY(!wrong.profileError(true).isEmpty());
        QVERIFY(!wrong.createProfile().isEmpty());
        QVERIFY(!wrong.prepareLaunch().isEmpty());
        QVERIFY(!wrong.imageInstalled());
        QCOMPARE(readTestFile(path + ".ini"), index);
        QCOMPARE(readTestFile(path + ".avd/config.ini"), config);
    }
    cfg.name = "Unknown";
    for (const auto id : {"", "../other", "system-images;android-34;other;x86_64", "system-images;android-32;default;x86_64"}) {
        cfg.imageId = id;
        QVERIFY(cfg.imageDir().isEmpty());
        QVERIFY(!cfg.imageInstalled());
        QVERIFY(!cfg.avdError().isEmpty());
        QVERIFY(!cfg.createProfile().isEmpty());
        QVERIFY(!QFileInfo::exists(cfg.avd + "/Unknown.avd"));
    }
    cfg.imageId = "system-images;android-35;default;x86_64";
    cfg.name = Lab::Config::isolatedAvd;
    QVERIFY(!cfg.avdError().isEmpty());
    cfg.imageId = "system-images;android-35;google_apis;x86_64";
    cfg.name = Lab::Config::integrationAvd;
    QVERIFY(!cfg.avdError().isEmpty());
}

void PlatformTest::imageContents()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    Lab::Config cfg{root.filePath("sdk"), root.filePath("avd"), "Demo"};
    QVERIFY(writeTestFile(cfg.sdk + "/emulator/emulator.exe"));
    QVERIFY(writeTestFile(cfg.sdk + "/platform-tools/adb.exe"));
    const auto dir = cfg.imageDir();
    QVERIFY(writeTestFile(dir + "/system.img", "fixture"));
    QVERIFY(!cfg.imageInstalled());
    QVERIFY(!cfg.createProfile().isEmpty());
    QVERIFY(!QFileInfo::exists(cfg.avd + "/Demo.ini"));
    QVERIFY(writeImage(dir));
    QCOMPARE(cfg.createProfile(), QString());
    for (const auto &name : {"system.img", "vendor.img", "kernel-ranchu", "ramdisk.img", "userdata.img"}) {
        const auto path = dir + "/" + name;
        QVERIFY(writeTestFile(path));
        QVERIFY(!cfg.imageInstalled());
        QVERIFY(!cfg.profileError().isEmpty());
        QCOMPARE(cfg.profileError(true), QString());
        QVERIFY(writeTestFile(path, "fixture"));
        QVERIFY(cfg.imageInstalled());
    }

    // У каждого пакета здесь должен отсутствовать старый userdata.img.
    cfg.sdk = root.filePath("generated-sdk");
    QVERIFY(writeTestFile(cfg.sdk + "/emulator/emulator.exe"));
    QVERIFY(writeTestFile(cfg.sdk + "/platform-tools/adb.exe"));
    for (const auto &image : ImageCatalog::all()) {
        cfg.imageId = image.id;
        cfg.name = QString("Generated_%1_%2").arg(image.apiLevel).arg(image.tag);
        QVERIFY(writeImage(cfg.imageDir(), true));
        QVERIFY(!cfg.imageInstalled());
        const auto source = cfg.imageDir() + "/source.properties";
        const auto meta = QByteArray("AndroidVersion.ApiLevel=") + QByteArray::number(image.apiLevel)
            + "\nSystemImage.TagId=" + image.tag.toUtf8() + "\nSystemImage.Abi=" + image.abi.toUtf8() + "\nPkg.Revision=";
        QVERIFY(writeTestFile(source, meta + "3\n"));
        QCOMPARE(cfg.imageInstalled(), image.apiLevel >= 35);
        QVERIFY(writeTestFile(source, meta + "4.0.0\n"));
        const bool generated = image.apiLevel >= 35 || image.id == ImageCatalog::aosp34Id();
        QCOMPARE(cfg.imageInstalled(), generated);
        QCOMPARE(cfg.profileError().isEmpty(), generated);
        QVERIFY(writeTestFile(source, QByteArray(meta).replace("x86_64", "arm64-v8a") + "4\n"));
        QVERIFY(!cfg.imageInstalled());
        QVERIFY(writeTestFile(source, QByteArray(meta).replace(image.tag.toUtf8(), "other") + "4\n"));
        QVERIFY(!cfg.imageInstalled());
    }
}

void PlatformTest::imagePaths()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    Lab::Config cfg{root.filePath("local sdk"), root.filePath("avd"), "External"};
    cfg.imageId = "system-images;android-35;google_apis;x86_64";
    const auto index = cfg.avd + "/External.ini";
    const auto dir = root.filePath("other/External.avd");
    const auto config = dir + "/config.ini";
    const auto image = root.filePath("external sdk/system-images/android-35/google_apis/x86_64");
    const auto indexBytes = "target = android-35\npath = " + QDir::toNativeSeparators(dir).toUtf8() + "\n";
    const auto configBytes = "tag.id = google_apis\nabi.type = x86_64\nhw.lcd.width = 1080\n"
                             "hw.lcd.height = 1920\nimage.sysdir.1 = " + QDir::toNativeSeparators(image).toUtf8() + "/\n";
    QVERIFY(writeTestFile(cfg.sdk+"/platform-tools/adb.exe"));
    QVERIFY(writeTestFile(index,indexBytes));
    QVERIFY(writeTestFile(config,configBytes));
    QCOMPARE(cfg.screenSize(), QSize(1080, 1920));
    QCOMPARE(cfg.profileError(true), QString());
    QVERIFY(writeTestFile(cfg.sdk+"/emulator/emulator.exe"));
    QVERIFY(writeImage(cfg.imageDir()));
    QVERIFY(!cfg.imageInstalled());
    QVERIFY(cfg.profileError().contains("external sdk"));
    QVERIFY(!cfg.createProfile().isEmpty());
    QVERIFY(writeImage(image));
    QVERIFY(cfg.imageInstalled());
    QCOMPARE(cfg.profileError(), QString());
    QCOMPARE(cfg.createProfile(), QString());
    cfg.width = 1000;
    QVERIFY(!cfg.prepareLaunch().isEmpty());
    QCOMPARE(readTestFile(config), configBytes);
    QCOMPARE(readTestFile(index), indexBytes);
    auto incompatible = cfg;
    incompatible.imageId = "system-images;android-36;google_apis;x86_64";
    QVERIFY(!incompatible.profileError(true).isEmpty());
    QCOMPARE(incompatible.screenSize(), QSize(720, 1280));
    QVERIFY(writeTestFile(index,QByteArray(indexBytes).replace("android-35","android-36")));
    QVERIFY(!cfg.avdError().isEmpty());
    QVERIFY(!incompatible.avdError().isEmpty());

    cfg.name = "Moved";
    cfg.width = 0;
    QVERIFY(writeTestFile(cfg.avd + "/Moved.ini", "target=android-35\npath.rel=avd/Moved.avd\n"));
    QVERIFY(writeTestFile(cfg.avd + "/Moved.avd/config.ini",
        "image.sysdir.1=system-images/android-35/google_apis/x86_64/\n"));
    QVERIFY(cfg.imageInstalled());
    cfg.sdk = root.filePath("changed sdk");
    QVERIFY(writeTestFile(cfg.sdk+"/platform-tools/adb.exe"));
    QVERIFY(writeTestFile(cfg.sdk+"/emulator/emulator.exe"));
    QVERIFY(!cfg.imageInstalled());
    QVERIFY(cfg.profileError().contains("Android 15"));
    QCOMPARE(cfg.profileError(true), QString());
    cfg.name = "NoDevice";
    QVERIFY(!cfg.profileError(true).isEmpty());
    QVERIFY(writeTestFile(cfg.avd + "/NoDevice.avd/config.ini", "tag.id=google_apis\n"));
    QVERIFY(!cfg.avdError().isEmpty());
}

void PlatformTest::hardwareLimits()
{
    using Lab::Config;
    constexpr struct { int Config::*field; int low, high, below, above; } ranges[] = {
        {&Config::ramMiB, 1536, 8192, 1535, 8193},
        {&Config::cores, 1, 8, -1, 9},
        {&Config::width, 320, 3840, 318, 3842},
        {&Config::height, 320, 3840, 318, 3842},
        {&Config::dpi, 120, 640, 119, 641}
    };
    for (const auto &[field, low, high, below, above] : ranges) {
        Config cfg;
        for (const int value : {0, low, high}) {
            cfg.*field = value;
            QCOMPARE(cfg.hardwareError(), QString());
        }
        for (const int value : {below, above}) {
            cfg.*field = value;
            QVERIFY(cfg.hardwareError().contains(QString("%1 до %2").arg(low).arg(high)));
        }
    }
    QVERIFY(!Config::validDimension(0));
    for (const auto field : {&Config::width, &Config::height}) {
        Config cfg;
        cfg.*field = 721;
        QCOMPARE(cfg.hardwareError(), "Укажите чётные размеры экрана от 320 до 3840 пикселей.");
    }
}

void PlatformTest::hardware()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    Lab::Config cfg{root.filePath("sdk"), root.filePath("avd"), "Demo"};
    QVERIFY(writeTestFile(cfg.sdk+"/emulator/emulator.exe"));
    QVERIFY(writeTestFile(cfg.sdk+"/platform-tools/adb.exe"));
    QVERIFY(writeImage(cfg.imageDir()));
    cfg.ramMiB = 2048;
    cfg.cores = 3;
    cfg.width = 1080;
    cfg.height = 1920;
    cfg.dpi = 420;
    QCOMPARE(cfg.createProfile(),QString());
    const auto path = cfg.avd+"/Demo.avd/config.ini";
    QCOMPARE(cfg.screenSize(), QSize(1080, 1920));
    const auto created = readTestFile(path);
    QVERIFY(created.contains("hw.cpu.ncore=3\nhw.ramSize=2048\n"));
    QVERIFY(created.contains("hw.lcd.width=1080\nhw.lcd.height=1920\nhw.lcd.density=420\n"));
    bool changed = true;
    QCOMPARE(cfg.prepareLaunch(&changed),QString());
    QVERIFY(!changed);
    QByteArray existing = created;
    existing.replace("hw.lcd.width=1080","  hw.lcd.width = 1080  # keep");
    existing.replace("hw.lcd.density=420\n","");
    existing.append("custom.path=C:\\Android\\key\n# Comment\n");
    existing.replace("\n","\r\n");
    QVERIFY(writeTestFile(path,existing));
    QCOMPARE(cfg.screenSize(), QSize(1080, 1920));
    QCOMPARE(readTestFile(path), existing);
    QVERIFY(writeTestFile(path, QByteArray(existing).replace("1080", "319")));
    QCOMPARE(cfg.screenSize(), QSize(720, 1920));
    QVERIFY(writeTestFile(path,existing));
    const auto data = cfg.avd+"/Demo.avd/userdata-qemu.img";
    QVERIFY(writeTestFile(data,"Keep my apps"));
    const auto index = readTestFile(cfg.avd+"/Demo.ini");
    cfg.ramMiB = 3072;
    cfg.width = 1280;
    cfg.cores = cfg.height = 0;
    QCOMPARE(cfg.createProfile(),QString());
    QCOMPARE(readTestFile(path),existing);
    QCOMPARE(cfg.prepareLaunch(&changed),QString());
    QVERIFY(changed);
    auto expected = existing;
    expected.replace("hw.lcd.width = 1080","hw.lcd.width = 1280");
    expected.replace("hw.ramSize=2048","hw.ramSize=3072");
    expected.append("hw.lcd.density=420\r\n");
    QCOMPARE(readTestFile(path),expected);
    QCOMPARE(cfg.prepareLaunch(&changed),QString());
    QVERIFY(!changed);
    cfg.width = cfg.dpi = cfg.ramMiB = 0;
    QCOMPARE(cfg.prepareLaunch(&changed),QString());
    QVERIFY(!changed);
    QCOMPARE(readTestFile(path),expected);
    QCOMPARE(readTestFile(data),"Keep my apps");
    QCOMPARE(readTestFile(cfg.avd+"/Demo.ini"),index);
}

void PlatformTest::protectedHardware()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    Lab::Config cfg{root.filePath("sdk"), root.filePath("avd"), "Protected"};
    cfg.width = 1080;
    const auto dir = cfg.avd + "/Protected.avd";
    const auto path = dir + "/config.ini";
    const auto index = cfg.avd+"/Protected.ini";
    const QByteArray config = "tag.id=google_apis\nabi.type=x86_64\nhw.lcd.width=720\n";
    QVERIFY(writeTestFile(path, config));
    QVERIFY(writeTestFile(index, "target=android-34\n"));
    bool changed = true;
    const auto lock = dir + "/hardware-qemu.ini.lock";
    QVERIFY(QDir().mkdir(lock));
    QVERIFY(!cfg.prepareLaunch(&changed).isEmpty());
    QVERIFY(!changed);
    QCOMPARE(readTestFile(path),config);
    QVERIFY(QDir().rmdir(lock));
    const auto pending = dir + "/snapshot.lock.123";
    QVERIFY(writeTestFile(pending));
    QVERIFY(!cfg.prepareLaunch(&changed).isEmpty());
    QCOMPARE(readTestFile(path),config);
    QVERIFY(QFile::remove(pending));
    const auto instance = dir + "/multiinstance.lock";
    QVERIFY(QDir().mkdir(instance));
    QVERIFY(!cfg.prepareLaunch(&changed).isEmpty());
    QCOMPARE(readTestFile(path),config);
    QVERIFY(QDir().rmdir(instance));
#ifdef Q_OS_WIN
    QFile multi(instance);
    QVERIFY(multi.open(QIODevice::ReadWrite));
    QVERIFY(!cfg.prepareLaunch(&changed).isEmpty());
    QCOMPARE(readTestFile(path),config);
    multi.close();
    {
        Lab::AvdGuard guard;
        QVERIFY(guard.tryLock(dir));
        QVERIFY(guard.tryLock(dir + "/."));
        QVERIFY(!multi.open(QIODevice::ReadOnly));
        QVERIFY(!cfg.prepareLaunch(&changed).isEmpty());
        QCOMPARE(readTestFile(path),config);
    }
    QCOMPARE(cfg.prepareLaunch(&changed),QString());
    QVERIFY(changed);
#endif
    const auto duplicates = config + "hw.lcd.width = 2000\n";
    QVERIFY(writeTestFile(path,duplicates));
    QVERIFY(!cfg.prepareLaunch(&changed).isEmpty());
    QVERIFY(!changed);
    QCOMPARE(readTestFile(path),duplicates);
    for (const auto &bad : QList<QByteArray>{"tag.id=default\n","tag.id=google_apis\nabi.type=arm64-v8a\n",
            "image.sysdir.1=system-images/android-35/google_apis/x86_64/\n"}) {
        QVERIFY(writeTestFile(path,bad));
        QVERIFY(!cfg.prepareLaunch(&changed).isEmpty());
        QCOMPARE(readTestFile(path),bad);
    }
    const auto external = root.filePath("Other.avd");
    QVERIFY(writeTestFile(external+"/config.ini",config));
    QVERIFY(writeTestFile(index,"target=android-34\npath="+external.toUtf8()+"\n"));
    QVERIFY(!cfg.prepareLaunch(&changed).isEmpty());
    QCOMPARE(readTestFile(external+"/config.ini"),config);
    cfg.width = 0;
    QCOMPARE(cfg.prepareLaunch(&changed),QString());
    QVERIFY(!changed);
}

QTEST_GUILESS_MAIN(PlatformTest)
