#include "profiles/inc/profiles_test.hpp"
#include "profiles/inc/profile_manager.hpp"
#include "android/inc/packages.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSettings>
#include <QUuid>
#include <QtTest>

using namespace Lab;

namespace {
QByteArray readAll(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}

Profile copyOf(Profile profile, const QString &name)
{
    profile.id = "custom";
    profile.uuid.clear();
    profile.title = name;
    return profile;
}
}

void ProfilesTest::init()
{
    previous = qgetenv("APKLAB_DATA");
    QVERIFY(root.isValid());
    path = root.filePath(QTest::currentTestFunction());
    QVERIFY(QDir().mkpath(path));
    QVERIFY(qputenv("APKLAB_DATA",path.toLocal8Bit()));
}

void ProfilesTest::cleanup()
{
    if (previous.isNull()) qunsetenv("APKLAB_DATA");
    else qputenv("APKLAB_DATA",previous);
}

void ProfilesTest::templatesAndConfig()
{
    auto cfg = Config::read();
    cfg.name = "MyPhone";
    ProfileManager manager(cfg);
    QCOMPARE(manager.profiles().size(),5);
    QCOMPARE(Android::Packages::services(), QStringList({"com.google.android.gms", "com.google.android.gsf",
             "com.google.android.tts", "com.android.calendar", "com.google.android.calendar"}));
    QCOMPARE(manager.defaultId(),"minimal");
    QVERIFY(!manager.hasDefault());
    for (auto profile : manager.profiles()) {
        QCOMPARE(profile.uuid,profile.id);
        QCOMPARE(profile.logLevels, LogLevels::all);
        if (profile.id == "current") {
            QVERIFY(profile.options.isEmpty());
            QCOMPARE(profile.width, 0);
            QCOMPARE(profile.height, 0);
        } else {
            for (const auto *key : {"wifi", "mobile", "location"}) QVERIFY(profile.options.value(key).toBool());
            for (const auto &name : Android::Packages::services())
                QVERIFY(profile.options.value("services").toMap().value(name).toBool());
            QCOMPARE(profile.width, 720);
            QCOMPARE(profile.height, 1280);
        }
        QVERIFY(!profile.editable());
        QVERIFY(!manager.save(profile).isEmpty());
        QVERIFY(!manager.remove(profile.uuid).isEmpty());
        profile.id = "custom";
        profile.title = "Spoof";
        QVERIFY(!manager.save(profile).isEmpty());
    }
    QVERIFY(manager.find("unknown").uuid.isEmpty());
    QVERIFY(!manager.setDefault("unknown").isEmpty());
    QVERIFY(!QFileInfo::exists(path+"/profiles.json"));
    const auto isolated = manager.find("isolated").target(cfg);
    QCOMPARE(isolated.name,Config::isolatedAvd);
    QVERIFY(isolated.isIsolated());
    QVERIFY(manager.find("isolated").isolated);
    QCOMPARE(isolated.imageId,ImageCatalog::aosp34Id());
    QCOMPARE(isolated.lightName,"MyPhone");
    manager.setConfig(isolated);
    QCOMPARE(manager.defaultId(),"isolated");
    auto other = manager.find("standard").target(isolated);
    QCOMPARE(other.imageId,ImageCatalog::google34Id());
    QCOMPARE(other.name,cfg.compatibleName);
    manager.setConfig(other);
    QCOMPARE(manager.defaultId(),"standard");
    other = manager.find("minimal").target(other);
    QCOMPARE(other.name,"MyPhone");
    QCOMPARE(other.profileUuid,"minimal");
}

void ProfilesTest::legacyPaths()
{
    const auto settings = path + "/settings.ini";
    const auto profiles = path + "/profiles.json";
    {
        QSettings old(settings, QSettings::IniFormat);
        old.setValue("lightName", "OldLight");
        old.setValue("name", "OldGoogle");
        old.setValue("mode", "light");
        old.setValue("environment/avd", Config::isolatedAvd);
    }
    const auto original = readAll(settings);
    ProfileManager manager(Config::read());
    QCOMPARE(manager.defaultId(), "isolated");
    QCOMPARE(manager.find("minimal").avd, "OldLight");
    QCOMPARE(manager.find("standard").avd, "OldGoogle");
    QCOMPARE(readAll(settings), original);
    QVERIFY(!QFileInfo::exists(profiles));
    auto own = copyOf(manager.find("standard"), "QA");
    own.avd = "Custom_API_35";
    own.imageId = "system-images;android-35;google_apis;x86_64";
    QCOMPARE(manager.save(own), QString());
    QCOMPARE(manager.setDefault(own.uuid), QString());
    const auto catalog = readAll(profiles);
    auto target = own.target(manager.config());
    target.sdk = path + "/sdk two";
    target.avd = path + "/avd two";
    QVERIFY(target.savePaths());
    const auto base = Config::read();
    QCOMPARE(base.sdk, target.sdk);
    QCOMPARE(base.avd, target.avd);
    QCOMPARE(base.name, Config::isolatedAvd);
    QCOMPARE(base.imageId, ImageCatalog::aosp34Id());
    QCOMPARE(base.lightName, "OldLight");
    QCOMPARE(base.compatibleName, "OldGoogle");
    manager.setConfig(base);
    QCOMPARE(manager.defaultId(), own.uuid);
    ProfileManager reopened(base);
    QCOMPARE(reopened.defaultId(), own.uuid);
    const auto effective = reopened.find(reopened.defaultId()).target(base);
    QCOMPARE(effective.image().apiLevel, 35);
    QCOMPARE(effective.name, own.avd);
    QCOMPARE(effective.imageId, own.imageId);
    QCOMPARE(readAll(profiles), catalog);
}

void ProfilesTest::prepareDefaultAvd()
{
    const auto settings = path + "/settings.ini";
    {
        QSettings old(settings, QSettings::IniFormat);
        old.setValue("sdk", path + "/sdk");
        old.setValue("avd", path + "/avd");
        old.setValue("name", "OldGoogle");
    }
    QString error;
    const auto base = Config::read(&error);
    QCOMPARE(error, QString());
    const auto makeFile = [](const QString &fileName) {
        QFile file(fileName);
        return QDir().mkpath(QFileInfo(file).absolutePath()) && file.open(QIODevice::WriteOnly)
            && file.write("fixture") == 7;
    };
    const auto makeImage = [&](const Config &config) {
        for (const auto &name : ImageCatalog::requiredFiles())
            if (!makeFile(config.imageDir() + "/" + name)) return false;
        return makeFile(config.imageDir() + "/userdata.img");
    };
    QVERIFY(makeFile(base.sdk + "/emulator/emulator.exe"));
    QVERIFY(makeFile(base.sdk + "/platform-tools/adb.exe"));
    QVERIFY(makeImage(base));
    ProfileManager manager(base);
    QCOMPARE(manager.defaultId(), "standard");
    auto own = copyOf(manager.find("minimal"), "Test Android");
    own.avd = "AOSP_Test";
    own.imageId = "system-images;android-36;default;x86_64";
    own.cores = 3;
    QCOMPARE(manager.save(own), QString());
    QCOMPARE(manager.setDefault(own.uuid), QString());
    // Установлен только старый Google APIs. Не подменять им выбранный AOSP.
    QVERIFY(!ProfileManager(base).prepareDefaultAvd().isEmpty());
    QVERIFY(!QFileInfo::exists(base.avd));
    QVERIFY(makeImage(own.target(base)));
    const auto json = path + "/profiles.json";
    const auto before = readAll(json);
    QCOMPARE(ProfileManager(base).prepareDefaultAvd(), QString());
    QCOMPARE(readAll(json), before);
    QVERIFY(readAll(base.avd + "/AOSP_Test.ini").contains("target=android-36"));
    const auto config = readAll(base.avd + "/AOSP_Test.avd/config.ini");
    QVERIFY(config.contains("system-images/android-36/default/x86_64"));
    QVERIFY(config.contains("hw.cpu.ncore=3"));
    QVERIFY(!QFileInfo::exists(base.avd + "/OldGoogle.ini"));
    QVERIFY(makeFile(json));
    const ProfileManager broken(base);
    QVERIFY(!broken.error().isEmpty());
    QCOMPARE(broken.prepareDefaultAvd(), broken.error());
    QVERIFY(!QFileInfo::exists(base.avd + "/OldGoogle.ini"));
    QCOMPARE(readAll(json), QByteArray("fixture"));
    const auto legacy = path + "/legacy";
    QVERIFY(QDir().mkpath(legacy));
    QVERIFY(qputenv("APKLAB_DATA", legacy.toLocal8Bit()));
    QCOMPARE(ProfileManager(base).prepareDefaultAvd(), QString());
    QVERIFY(readAll(base.avd + "/OldGoogle.ini").contains("target=android-34"));
}

void ProfilesTest::lifecycle()
{
    const auto cfg = Config::read();
    ProfileManager manager(cfg);
    QSignalSpy changed(&manager,&ProfileManager::profilesChanged);
    auto item = copyOf(manager.find("standard"),"  Browser QA  ");
    item.avd = "Custom_34";
    item.ramMiB = 4096;
    item.cores = 4;
    item.width = 1080;
    item.height = 1920;
    item.dpi = 420;
    item.coldBoot = true;
    item.logLevels = 2 | 16;
    item.options["wifi"] = false;
    item.options["apps"] = QVariantMap{{"app.demo",true}};
    QCOMPARE(manager.save(item),QString());
    QVERIFY(!QUuid(item.uuid).isNull());
    QCOMPARE(item.title,"Browser QA");
    const auto uuid = item.uuid;
    QCOMPARE(manager.setDefault(uuid),QString());
    item.title = "Browser";
    QCOMPARE(manager.save(item),QString());
    QCOMPARE(item.uuid,uuid);
    QCOMPARE(changed.size(),3);
    ProfileManager reopened(cfg);
    QCOMPARE(reopened.error(),QString());
    QCOMPARE(reopened.defaultId(),uuid);
    const auto saved = reopened.find(uuid);
    QCOMPARE(saved.title,item.title);
    QCOMPARE(saved.options,item.options);
    auto target = saved.target(cfg);
    QCOMPARE(target.profileUuid,uuid);
    QCOMPARE(target.ramMiB,4096);
    QCOMPARE(target.cores,4);
    QCOMPARE(target.width,1080);
    QCOMPARE(target.height,1920);
    QCOMPARE(target.dpi,420);
    QCOMPARE(target.logLevels, 2 | 16);
    QVERIFY(target.coldBoot);
    QVERIFY(!QFileInfo::exists(cfg.avd));
    QVERIFY(target.savePaths());
    QCOMPARE(Config::read().compatibleName,cfg.compatibleName);
    target = manager.find("minimal").target(target);
    QCOMPARE(target.name,cfg.lightName);
    QCOMPARE(target.ramMiB,0);
    QCOMPARE(target.logLevels,LogLevels::all);
    QVERIFY(!target.coldBoot);
    auto clone = copyOf(saved,"Browser 2");
    QCOMPARE(reopened.save(clone),QString());
    QVERIFY(clone.uuid != saved.uuid);
    QCOMPARE(reopened.remove(uuid),QString());
    QVERIFY(!reopened.remove(uuid).isEmpty());
    ProfileManager latest(cfg);
    QCOMPARE(latest.defaultId(),"minimal");
    QVERIFY(!latest.hasDefault());
    QCOMPARE(latest.find(clone.uuid).title,clone.title);
    QVERIFY(!latest.save(item).isEmpty());
    QVERIFY(latest.find(uuid).uuid.isEmpty());
}

void ProfilesTest::validation()
{
    ProfileManager manager(Config::read());
    const auto valid = copyOf(manager.find("minimal"),"QA");
    QCOMPARE(manager.validate(valid),QString());
    for (const QString &title : QStringList{"  ",QString(65,'A'),"minimal","СТАНДАРТНЫЙ","Standard","Custom","x\ny"}) {
        auto bad = valid;
        bad.title = title;
        QVERIFY2(!manager.save(bad).isEmpty(),qPrintable(title));
    }
    auto item = valid;
    QCOMPARE(manager.save(item),QString());
    auto duplicate = copyOf(item," QA ");
    QVERIFY(!manager.save(duplicate).isEmpty());
    item.title = "Isolated";
    QVERIFY(!manager.save(item).isEmpty());
    auto other = copyOf(valid,"Second");
    other.avd = "another.avd_34";
    QCOMPARE(manager.save(other),QString());
    auto conflict = copyOf(other,"Other image");
    conflict.imageId = ImageCatalog::google34Id();
    QCOMPARE(other.image().apiLevel, conflict.image().apiLevel);
    conflict.avd = other.avd.toUpper();
    QVERIFY(!manager.save(conflict).isEmpty());
    QVERIFY(!manager.save(duplicate).isEmpty());
    auto bad = copyOf(valid,"Invalid");
    for (const auto &[field,value] : QList<QPair<int Profile::*,int>>{
            {&Profile::ramMiB,1535},{&Profile::ramMiB,8193},{&Profile::cores,-1},{&Profile::cores,9},
            {&Profile::width,321},{&Profile::height,318},{&Profile::width,3842},{&Profile::dpi,641},
            {&Profile::dpi,119},{&Profile::logLevels,-1},{&Profile::logLevels,64},
            {&Profile::width,0},{&Profile::height,0},{&Profile::logLevels,0}}) {
        bad.*field = value;
        QVERIFY(!manager.save(bad).isEmpty());
        bad.*field = valid.*field;
    }
    for (const auto &options : QList<QVariantMap>{{{"unknown",true}},{{"wifi",1}},{{"services",true}},
            {{"services",QVariantMap{{"com.android.settings",false}}}},
            {{"apps",QVariantMap{{"a ; b",true}}}},{{"apps",QVariantMap{{"app.demo","yes"}}}}}) {
        bad.options = options;
        QVERIFY(!manager.save(bad).isEmpty());
    }
    QCOMPARE(manager.profiles().size(),7);
}

void ProfilesTest::migration()
{
    const auto cfg = Config::read();
    const QVariantMap options{{"wifi",true},{"mobile",false},{"apps",QVariantMap{{"org.alpha",true}}}};
    const QVariantMap old{{"avd","Another_34"},{"google",true},{"options",options}};
    const auto bytes = QJsonDocument::fromVariant(QVariantMap{{"Standard",old},{"Мой / QA",old}}).toJson();
    QSettings legacy(path+"/settings.ini",QSettings::IniFormat);
    legacy.setValue("environment/profiles",bytes);
    legacy.sync();
    ProfileManager first(cfg);
    QCOMPARE(first.error(),QString());
    const auto profiles = first.profiles();
    QCOMPARE(profiles.size(),7);
    QCOMPARE(profiles.at(5).title,"Standard");
    auto migrated = profiles.at(5);
    QVERIFY(migrated.editable());
    QCOMPARE(migrated.avd,"Another_34");
    QCOMPARE(migrated.imageId,ImageCatalog::google34Id());
    QCOMPARE(migrated.image().apiLevel,34);
    for (auto it = options.cbegin(); it != options.cend(); ++it)
        QCOMPARE(migrated.options.value(it.key()), it.value());
    QCOMPARE(migrated.options.value("location").toBool(), true);
    QCOMPARE(migrated.logLevels, LogLevels::all);
    QCOMPARE(migrated.width, 720);
    QCOMPARE(migrated.height, 1280);
    QCOMPARE(first.save(migrated),QString());
    ProfileManager second(cfg);
    QCOMPARE(second.find(migrated.uuid).title,migrated.title);
    QCOMPARE(second.remove(migrated.uuid),QString());
    QCOMPARE(second.remove(profiles.last().uuid),QString());
    QCOMPARE(ProfileManager(cfg).profiles().size(),5);
    QCOMPARE(legacy.value("environment/profiles").toByteArray(),bytes);
}

void ProfilesTest::legacyThresholds()
{
    const auto cfg = Config::read();
    const auto index = cfg.avd + "/Legacy.ini";
    const auto device = cfg.avd + "/Legacy.avd/config.ini";
    const auto store = path + "/profiles.json";
    const QByteArray hardware = "tag.id = google_apis\r\nhw.lcd.width = 1080\r\nhw.lcd.height = 1920\r\n";
    QCOMPARE(LogLevels::fromThreshold(-1), 0);
    QCOMPARE(LogLevels::fromThreshold(6), 0);
    QVERIFY(QDir().mkpath(QFileInfo(device).absolutePath()));
    auto write = [](const QString &filePath, const QByteArray &bytes) {
        QFile file(filePath);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
    };
    QVERIFY(write(index, "target=android-34\n"));
    QVERIFY(write(device, hardware));
    const auto uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QJsonObject services{{"com.google.android.gms", false}};
    const QJsonObject options{{"wifi", false}, {"services", services}};
    QJsonObject row{{"uuid", uuid}, {"title", "Old"}, {"avd", "Legacy"}, {"mode", "compatible"},
                    {"ramMiB", 0}, {"cores", 0}, {"width", 0}, {"height", 0}, {"dpi", 0},
                    {"coldBoot", true}, {"options", options}};
    const QList<int> expected{63, 62, 60, 56, 48, 32};
    for (int level = 0; level < expected.size(); ++level) {
        row["logLevel"] = level;
        const auto initial = QJsonDocument(QJsonObject{{"version", 1}, {"defaultId", uuid},
                                            {"profiles", QJsonArray{row}}}).toJson();
        QVERIFY(write(store, initial));
        ProfileManager manager(cfg);
        QCOMPARE(manager.error(), QString());
        auto profile = manager.find(uuid);
        QCOMPARE(profile.logLevels, expected.at(level));
        QCOMPARE(profile.imageId,ImageCatalog::google34Id());
        QCOMPARE(manager.defaultId(), uuid);
        QCOMPARE(profile.width, 1080);
        QCOMPARE(profile.height, 1920);
        QCOMPARE(profile.options.value("wifi"), QVariant(false));
        QCOMPARE(profile.options.value("mobile"), QVariant(true));
        QCOMPARE(profile.options.value("location"), QVariant(true));
        const auto flags = profile.options.value("services").toMap();
        QCOMPARE(flags.value("com.google.android.gms"), QVariant(false));
        QCOMPARE(flags.value("com.google.android.gsf"), QVariant(true));
        QCOMPARE(profile.target(cfg).width, 0);
        QCOMPARE(profile.target(cfg).height, 0);
        QCOMPARE(readAll(store), initial);
        QCOMPARE(readAll(device), hardware);

        auto clone = copyOf(profile, "Copy");
        QCOMPARE(manager.save(clone), QString());
        QCOMPARE(clone.target(cfg).width, 1080);
        QCOMPARE(clone.target(cfg).height, 1920);
        const auto document = QJsonDocument::fromJson(readAll(store)).object();
        QCOMPARE(document.value("version").toInt(), 4);
        const auto previous = document.value("profiles").toArray().first().toObject();
        QVERIFY(!previous.contains("logLevel"));
        QCOMPARE(previous.value("logLevels").toInt(), expected.at(level));
        ProfileManager reopened(cfg);
        QCOMPARE(reopened.find(uuid).target(cfg).width, 0);
        QCOMPARE(reopened.find(clone.uuid).target(cfg).width, 1080);
        profile.logLevels = 1 | 32;
        QCOMPARE(reopened.save(profile), QString());
        QCOMPARE(profile.target(cfg).width, 1080);
        QCOMPARE(ProfileManager(cfg).find(uuid).logLevels, 1 | 32);
        QCOMPARE(readAll(device), hardware);
    }
}

void ProfilesTest::images()
{
    const auto base = Config::read();
    ProfileManager manager(base);
    QList<Profile> saved;
    for (const auto &image : ImageCatalog::all()) {
        const auto key = QString("Case_%1").arg(saved.size());
        auto item = copyOf(manager.find("minimal"), key);
        item.imageId = image.id;
        item.avd = key;
        item.logLevels = 2 | 16;
        QCOMPARE(manager.save(item), QString());
        const auto cfg = item.target(base);
        QCOMPARE(cfg.imageId, image.id);
        QCOMPARE(cfg.image().apiLevel, image.apiLevel);
        QCOMPARE(cfg.name, key);
        QCOMPARE(cfg.logLevels, 18);
        QCOMPARE(cfg.lightName, base.lightName);
        QCOMPARE(cfg.compatibleName, base.compatibleName);
        QVERIFY(!cfg.isIsolated());
        QVERIFY(item.available(base));
        saved.append(item);
    }
    auto isolated = copyOf(manager.find("isolated"), "Clean");
    isolated.avd = manager.find("minimal").avd;
    QVERIFY(!manager.save(isolated).isEmpty());
    isolated.avd = "Other_Isolated";
    isolated.imageId = "system-images;android-36;default;x86_64";
    isolated.options["apps"] = QVariantMap{{"org.example.external",true}};
    QVERIFY(!manager.save(isolated).isEmpty());
    isolated.options.remove("apps");
    QCOMPARE(manager.save(isolated), QString());
    QCOMPARE(manager.setDefault(isolated.uuid), QString());
    const auto active = isolated.target(base);
    QVERIFY(active.isIsolated());
    QCOMPARE(active.imageId, isolated.imageId);
    QVERIFY(active.savePaths());
    const auto original = Config::read();
    QCOMPARE(original.imageId, base.imageId);
    QCOMPARE(original.name, base.name);
    ProfileManager reopened(original);
    QCOMPARE(reopened.error(), QString());
    QCOMPARE(reopened.defaultId(), isolated.uuid);
    for (const auto &item : saved) {
        const auto restored = reopened.find(item.uuid);
        QCOMPARE(restored.imageId, item.imageId);
        QCOMPARE(restored.logLevels, item.logLevels);
    }
    QVERIFY(reopened.find(isolated.uuid).target(original).isIsolated());
    const auto builtins = Profile::templates(active);
    QCOMPARE(builtins.last().imageId, isolated.imageId);
    QVERIFY(builtins.last().isolated);
    for (int i = 0; i < 4; ++i) QCOMPARE(builtins.at(i).imageId, manager.find(builtins.at(i).id).imageId);

    auto changed = saved.first();
    changed.imageId = changed.imageId == ImageCatalog::aosp34Id()
        ? ImageCatalog::google34Id() : ImageCatalog::aosp34Id();
    QVERIFY(!reopened.save(changed).isEmpty());
    auto conflict = copyOf(changed, "Busy");
    conflict.avd = changed.avd.toUpper();
    QVERIFY(!reopened.save(conflict).isEmpty());
    changed.avd = "New_Phone";
    QCOMPARE(reopened.save(changed), QString());
    QCOMPARE(reopened.find(saved.first().uuid).imageId, changed.imageId);
    changed.imageId = "system-images;android-34;unknown;x86_64";
    changed.avd = "Unsupported";
    QVERIFY(!reopened.save(changed).isEmpty());
    QCOMPARE(reopened.find(changed.uuid).avd, "New_Phone");
}

void ProfilesTest::upgradeV2()
{
    const auto base = Config::read();
    const auto store = path + "/profiles.json";
    const auto uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QJsonObject row{{"uuid", uuid}, {"title", "Android QA"}, {"avd", Config::isolatedAvd},
                          {"mode", "light"}, {"ramMiB", 0}, {"cores", 0}, {"width", 720}, {"height", 1280},
                          {"dpi", 0}, {"coldBoot", false},
                          {"options", QJsonObject{{"apps", QJsonObject{{"org.example.old", false}}}}}, {"logLevels", 18}};
    QJsonObject doc{{"version", 2}, {"defaultId", uuid}, {"profiles", QJsonArray{row}}};
    const auto bytes = QJsonDocument(doc).toJson();
    QFile file(store);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();
    ProfileManager manager(base);
    QCOMPARE(manager.error(), QString());
    auto original = manager.find(uuid);
    QCOMPARE(original.imageId, ImageCatalog::aosp34Id());
    QVERIFY(original.isolated);
    QCOMPARE(original.logLevels, 18);
    QCOMPARE(manager.defaultId(), uuid);
    QCOMPARE(readAll(store), bytes);
    original.title = "Renamed";
    QCOMPARE(manager.save(original), QString());
    const auto updated = QJsonDocument::fromJson(readAll(store)).object();
    QCOMPARE(updated.value("version").toInt(), 4);
    const auto entry = updated.value("profiles").toArray().first().toObject();
    QCOMPARE(entry.value("imageId").toString(), ImageCatalog::aosp34Id());
    QVERIFY(!entry.contains("mode") && !entry.contains("apiLevel"));
    QCOMPARE(entry.value("uuid").toString(), uuid);
    QCOMPARE(entry.value("logLevels").toInt(), 18);
    QVERIFY(entry.value("isolated").toBool());
    QCOMPARE(entry.value("options").toObject().value("apps"), row.value("options").toObject().value("apps"));
    original.options["apps"] = QVariantMap{{"org.example.old", true}};
    QVERIFY(!manager.save(original).isEmpty());
}

void ProfilesTest::upgradeV3()
{
    const auto base = Config::read();
    const auto store = path + "/profiles.json";
    const auto uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto second = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QJsonObject aosp{{"uuid", uuid}, {"title", "Test A"}, {"avd", "AOSP_Test"}, {"mode", "light"},
        {"apiLevel", 35}, {"isolated", true}, {"ramMiB", 3072}, {"cores", 2}, {"width", 900}, {"height", 1600},
        {"dpi", 320}, {"coldBoot", true}, {"options", QJsonObject{{"wifi", false}}}, {"logLevels", 18}};
    auto google = aosp;
    google["uuid"] = second;
    google["title"] = "Test B";
    google["avd"] = "Google_Test";
    google["mode"] = "compatible";
    google["isolated"] = false;
    google["width"] = 2340;
    google["height"] = 1080;
    auto write = [&](const QByteArray &bytes) {
        QFile file(store);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
    };
    const auto initial = QJsonDocument(QJsonObject{{"version", 3}, {"defaultId", second},
                                                    {"profiles", QJsonArray{aosp, google}}}).toJson();
    QVERIFY(write(initial));
    ProfileManager manager(base);
    QCOMPARE(manager.error(), QString());
    QCOMPARE(manager.defaultId(), second);
    const auto firstImage = QStringLiteral("system-images;android-35;default;x86_64");
    const auto secondImage = QStringLiteral("system-images;android-35;google_apis;x86_64");
    auto profile = manager.find(uuid);
    QCOMPARE(profile.imageId, firstImage);
    QCOMPARE(manager.find(second).imageId, secondImage);
    QVERIFY(profile.isolated && !manager.find(second).isolated);
    QCOMPARE(readAll(store), initial);
    QCOMPARE(manager.save(profile), QString());
    const auto doc = QJsonDocument::fromJson(readAll(store)).object();
    QCOMPARE(doc.value("version").toInt(), 4);
    QCOMPARE(doc.value("defaultId").toString(), second);
    const auto rows = doc.value("profiles").toArray();
    QCOMPARE(rows.size(), 2);
    for (int i = 0; i < rows.size(); ++i) {
        auto expected = i ? google : aosp;
        expected.remove("mode");
        expected.remove("apiLevel");
        expected["imageId"] = i ? secondImage : firstImage;
        const auto saved = rows.at(i).toObject();
        QCOMPARE(saved.value("options").toObject().value("wifi").toBool(true), false);
        expected["options"] = saved.value("options"); // Добавлены исходные состояния отсутствующих служб.
        QCOMPARE(saved, expected);
    }
    ProfileManager reopened(base);
    QCOMPARE(reopened.error(), QString());
    QCOMPARE(reopened.find(uuid).imageId, firstImage);
    QCOMPARE(reopened.find(second).imageId, secondImage);
    for (const auto &row : {aosp, google}) {
        const auto device = reopened.find(row.value("uuid").toString()).target(base);
        QCOMPARE(device.width, row.value("width").toInt());
        QCOMPARE(device.height, row.value("height").toInt());
        QCOMPARE(device.dpi, row.value("dpi").toInt());
    }

    auto reject = [&](int version, const QJsonObject &row) {
        const auto malformed = QJsonDocument(QJsonObject{{"version", version}, {"defaultId", uuid},
                                                         {"profiles", QJsonArray{row}}}).toJson();
        QVERIFY(write(malformed));
        ProfileManager damaged(base);
        QVERIFY(!damaged.error().isEmpty());
        QVERIFY(!damaged.setDefault("minimal").isEmpty());
        QCOMPARE(readAll(store), malformed);
    };
    for (const auto &invalid : QJsonArray{0, 32, 34.5, 37, "35", true, QJsonValue()}) {
        auto wrong = aosp;
        wrong["apiLevel"] = invalid;
        reject(3, wrong);
    }
    auto legacy = aosp;
    legacy["mode"] = "unsupported";
    reject(3, legacy);
    legacy = aosp;
    legacy["imageId"] = secondImage;
    reject(3, legacy);
    reject(4, legacy);
    const auto saved = rows.first().toObject();
    auto missing = saved;
    missing.remove("imageId");
    reject(4, missing);
    for (const auto &invalid : QJsonArray{"", "system-images;android-35;unknown;x86_64", "AOSP", 35, true, QJsonValue()}) {
        auto wrong = saved;
        wrong["imageId"] = invalid;
        reject(4, wrong);
    }
}

void ProfilesTest::invalidLevels()
{
    const auto cfg = Config::read();
    ProfileManager manager(cfg);
    auto item = copyOf(manager.find("minimal"), "Test");
    QCOMPARE(manager.save(item), QString());
    const auto pathToJson = path + "/profiles.json";
    auto doc = QJsonDocument::fromJson(readAll(pathToJson)).object();
    const auto saved = doc.value("profiles").toArray().first().toObject();
    for (int version : {1, 2, 3, 4}) {
        for (const auto &invalid : QJsonArray{version == 1 ? 6 : 0, 64, -1, 1.5, true, "3", QJsonValue()}) {
            auto row = saved;
            if (version < 4) {
                row.remove("imageId");
                row.insert("mode", "light");
                row.insert("apiLevel", 34);
            }
            if (version < 3) {
                row.remove("apiLevel");
                row.remove("isolated");
            }
            row.remove("logLevels");
            row.insert(version == 1 ? "logLevel" : "logLevels", invalid);
            doc["version"] = version;
            doc["profiles"] = QJsonArray{row};
            const auto bytes = QJsonDocument(doc).toJson();
            QFile file(pathToJson);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(bytes), bytes.size());
            file.close();
            ProfileManager damaged(cfg);
            QVERIFY(!damaged.error().isEmpty());
            QVERIFY(!damaged.setDefault("minimal").isEmpty());
            QCOMPARE(readAll(pathToJson), bytes);
        }
    }
}

void ProfilesTest::storageErrors()
{
    const auto cfg = Config::read();
    const auto file = path+"/profiles.json";
    ProfileManager manager(cfg);
    ProfileManager stale(cfg);
    auto item = copyOf(manager.find("minimal"),"New");
    {
        QLockFile lock(file+".lock");
        QVERIFY(lock.tryLock());
        QVERIFY(!manager.save(item).isEmpty());
        QVERIFY(item.uuid.isEmpty());
        QCOMPARE(manager.profiles().size(),5);
    }
    QCOMPARE(manager.save(item),QString());
    auto other = copyOf(item,"Another");
    QVERIFY(!stale.save(other).isEmpty());
    QVERIFY(other.uuid.isEmpty());
    QCOMPARE(ProfileManager(cfg).profiles().size(),6);
    const QList<QByteArray> broken{"", "broken", "[]", R"({"version":999,"profiles":[],"defaultId":""})",
        R"({"version":1,"profiles":[{}],"defaultId":""})", R"({"version":1,"profiles":[],"defaultId":"absent"})"};
    for (const auto &bytes : broken) {
        QFile invalid(file);
        QVERIFY(invalid.open(QIODevice::WriteOnly));
        QCOMPARE(invalid.write(bytes),bytes.size());
        invalid.close();
        ProfileManager damaged(cfg);
        QVERIFY(!damaged.error().isEmpty());
        QVERIFY(!damaged.save(other).isEmpty());
        QVERIFY(!damaged.setDefault("minimal").isEmpty());
        QCOMPARE(readAll(file),bytes);
    }
}
QTEST_GUILESS_MAIN(ProfilesTest)
