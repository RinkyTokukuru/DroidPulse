#include "window/inc/environment_page_test.hpp"
#include "window/inc/window_fixture.hpp"
#include "window/inc/environment_page.hpp"
#include "window/inc/profiles_page.hpp"
#include "window/inc/window.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/environment.hpp"
#include "core/inc/localization.hpp"
#include "profiles/inc/profile_manager.hpp"

#include <QComboBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QMessageBox>

using Lab::Profile;

void EnvironmentPageTest::initTestCase()
{
    initWindowTest(tmp);
}

void EnvironmentPageTest::profiles()
{
    QSettings legacy(tmp.filePath("settings.ini"),QSettings::IniFormat);
    legacy.setValue("mode","light");
    legacy.setValue("lightName","Example");
    legacy.sync();
    const auto cfg=Lab::Config::read();
    QVERIFY(cfg.savePaths());
    const auto list=Profile::templates(cfg);
    QCOMPARE(list.size(),5);
    QCOMPARE(Profile::displayTitle("minimal","Minimal"),list[0].title);
    QCOMPARE(Profile::displayTitle("integration","Integration"),list[3].title);
    QCOMPARE(Profile::displayTitle("integration","Интеграция <QA>"),QString("Интеграция <QA>"));
    QCOMPARE(Profile::displayTitle("custom","Standard"),QString("Standard"));
    QCOMPARE(list[0].avd,"Example");
    const auto isolated=list[2].target(cfg);
    QCOMPARE(isolated.name,Lab::Config::isolatedAvd);
    legacy.setValue("environment/avd",isolated.name);
    legacy.sync();
    QVERIFY(isolated.savePaths());
    const auto restored=Lab::Config::read();
    QCOMPARE(restored.name,isolated.name);
    QCOMPARE(restored.lightName,"Example");
    auto integration=list[3].target(restored);
    QCOMPARE(integration.name,Lab::Config::integrationAvd);
    QCOMPARE(integration.imageId,Lab::ImageCatalog::google34Id());
    legacy.setValue("mode","compatible");
    legacy.setValue("environment/avd",integration.name);
    legacy.sync();
    QVERIFY(integration.savePaths());
    integration=Lab::Config::read();
    QCOMPARE(integration.compatibleName,"APK_Lab_34");
    integration=list.first().target(integration);
    QCOMPARE(integration.name,"Example");
    legacy.setValue("mode","light");
    legacy.remove("environment/avd");
    legacy.sync();
}

void EnvironmentPageTest::persistence()
{
    const auto cfg=Lab::Config::read();
    QVariantMap snapshot{{"package","dev.mine"},{"avd",cfg.name},{"mode","light"},{"wifi",true},
                         {"packages",QStringList{"dev.mine","dev.other"}},{"disabled",QStringList{"dev.other"}},
                         {"services",QVariantMap{}},{"path","sensitive.apk"}};
    Lab::ProfileManager manager(cfg);
    auto profile=Profile::fromSession(snapshot);
    QCOMPARE(profile.imageId,Lab::ImageCatalog::aosp34Id());
    QCOMPARE(profile.options.value("apps").toMap(),QVariantMap({{"dev.other",false}}));
    QVERIFY(!profile.options.contains("path"));
    profile.title="Тест / данные";
    profile.id="custom";
    profile.applyDefaults(cfg);
    QVERIFY(manager.save(profile).isEmpty());
    const auto saved=Lab::ProfileManager(cfg).find(profile.uuid);
    QCOMPARE(saved.options,profile.options);
    QCOMPARE(saved.title,profile.title);
    const auto diff=Profile::changes(profile.options,{{"wifi",false},{"mobile",true},
        {"services",QVariantMap{{"com.android.settings",false}}},{"apps",QVariantMap{{"dev.other",true},{"dev.mine",false}}}});
    QCOMPARE(diff,QVariantMap({{"wifi",false},{"apps",QVariantMap{{"dev.other",true}}}}));
    QVERIFY(manager.remove(saved.uuid).isEmpty());
    QCOMPARE(manager.profiles().size(),5);
}

void EnvironmentPageTest::controls()
{
    Adb adb;
    Environment service(adb);
    EnvironmentPage page(service);
    const auto cfg=Lab::Config::read();
    const auto *apply=page.findChild<QPushButton *>("applyEnvironment");
    auto *picker=page.findChild<QComboBox *>("environmentProfile");
    auto *switches=page.findChild<QTableWidget *>("environmentSwitches");
    QVERIFY(apply && picker && switches);
    auto *packages=page.findChild<QTableWidget *>("environmentPackages");
    QVERIFY(packages);
    for (auto *table:{switches,packages}) {
        QCOMPARE(table->horizontalHeader()->defaultAlignment(),Qt::AlignLeft|Qt::AlignVCenter);
        QCOMPARE(table->horizontalHeaderItem(2)->textAlignment(),int(Qt::AlignCenter));
    }
    page.setContext(cfg,"USB-1",{},"dev.mine",false,{});
    QVERIFY(!apply->isEnabled());
    QVERIFY(!page.findChild<QPushButton *>("installPackage")->isEnabled());
    QVERIFY(!page.forSession({},Profile::templates(cfg).first()).value("managed").toBool());
    page.setContext(cfg,"emulator-5554",cfg.name,"dev.mine",true,{});
    QVERIFY(!picker->isEnabled());
    page.setContext(cfg,"emulator-5554",cfg.name,"dev.mine",false,{});
    QVERIFY(picker->isEnabled());
    auto active=Profile::templates(cfg).first();
    active.id="custom";
    active.uuid="4298bdb8-e05e-41fa-82df-c794a7384119";
    active.title="QA";
    active.logLevels=2 | 16;
    page.setProfiles({active},active,true);
    const auto data=page.forSession({{"wifi",true},{"mobile",true},{"location",true},{"services",QVariantMap{}},
                                     {"packages",QStringList{"dev.mine","dev.other"}}},active);
    QCOMPARE(data.value("packages").toStringList(),QStringList{"dev.other"});
    QVERIFY(data.value("captured").toBool());
    QVERIFY(data.value("profileMatched").toBool()); // На AOSP нет части системных служб.
    active.logLevels=16 | 32;
    active.cores=2;
    active.coldBoot=true;
    page.setProfiles({active},active,false);
    const auto another=page.forSession({{"wifi",true},{"packages",QStringList{"dev.mine","dev.other"}}},active);
    QCOMPARE(data.value("profileSettings").toMap().value("logLevels").toInt(),2 | 16);
    QCOMPARE(another.value("profileSettings").toMap().value("logLevels").toInt(),16 | 32);
    QCOMPARE(another.value("profileSettings").toMap().value("cores").toInt(),2);
    QVERIFY(another.value("profileSettings").toMap().value("coldBoot").toBool());
    QCOMPARE(another.value("profileUuid").toString(),active.uuid);
    QCOMPARE(another.value("imageId").toString(),active.imageId);
    QVERIFY(!another.contains("mode") && !another.value("profileSettings").toMap().contains("apiLevel"));
    QCOMPARE(another.value("profileSettings").toMap().value("isolated"),QVariant(false));
    page.restore(data);
    QCOMPARE(picker->currentText(),"Из истории");
    const auto *label=page.findChild<QLabel *>("profileImage");
    QVERIFY(label);
    QCOMPARE(label->text(),active.image().label());
    const auto afterPreview=page.forSession({{"wifi",true},{"packages",QStringList{"dev.mine","dev.other"}}},active);
    QCOMPARE(afterPreview,another);
    auto history=Profile::fromSession(data);
    QCOMPARE(history.logLevels,2|16);
    QVERIFY(history.logLevels!=active.logLevels);
    auto otherTarget=data;
    otherTarget["avd"]="AnotherDevice";
    page.restore(otherTarget);
    QCOMPARE(page.forSession({{"wifi",true}},active).value("profileUuid"),active.uuid);
    auto otherImage=data;
    otherImage["imageId"]=Lab::ImageCatalog::google34Id();
    page.restore(otherImage);
    QCOMPARE(label->text(),Lab::ImageCatalog::get(Lab::ImageCatalog::google34Id()).label());
    QVERIFY(!page.findChild<QPushButton *>("refreshEnvironment")->isEnabled());
    QVERIFY(!page.findChild<QPushButton *>("startProfile")->isEnabled());
    otherImage["imageId"]="unknown";
    page.restore(otherImage);
    QCOMPARE(label->text(),Lab::ImageCatalog::get(Lab::ImageCatalog::google34Id()).label());
    page.restore(data);
    QVERIFY(page.findChild<QLabel *>("envStatus")->text().contains("emulator-5554"));
    QVERIFY(apply->accessibleDescription().contains(cfg.name));
    QVERIFY(apply->toolTip().isEmpty() && picker->toolTip().isEmpty());
    QVERIFY(switches->item(0,0) && switches->item(0,0)->toolTip().isEmpty());
    QVERIFY(!service.busy());
    QVERIFY(!apply->isEnabled());
    auto *search=page.findChild<QLineEdit *>("filterPackages");
    auto *permissions=page.findChild<QComboBox *>("packagePermission");
    QVERIFY(search && permissions);
    QStringList names;
    for (int i = 0; i < permissions->count(); ++i) names.append(permissions->itemData(i).toString());
    QCOMPARE(names, QStringList({"android.permission.CAMERA", "android.permission.RECORD_AUDIO",
              "android.permission.ACCESS_COARSE_LOCATION", "android.permission.POST_NOTIFICATIONS",
              "android.permission.READ_CONTACTS"}));
    search->setText("keep.filter");
    permissions->setCurrentIndex(2);
    auto *toggle=switches->item(0,2);
    QVERIFY(toggle);
    toggle->setCheckState(Qt::Checked);
    QSignalSpy selection(picker,&QComboBox::currentIndexChanged);
    for (const QString &code : {QStringLiteral("en"),QStringLiteral("ru")}) {
        const bool en=code=="en";
        QVERIFY(Lab::setLanguage(code));
        QTRY_COMPARE(picker->currentText(),en?"From history":"Из истории");
        QCOMPARE(label->text(),active.image().label());
        QCOMPARE(search->text(),"keep.filter");
        QCOMPARE(permissions->currentData().toString(),"android.permission.ACCESS_COARSE_LOCATION");
        QCOMPARE(permissions->currentText(), en ? "Approximate location" : "Примерное местоположение");
        QCOMPARE(switches->item(0,2),toggle);
        QCOMPARE(toggle->checkState(),Qt::Checked);
        QVERIFY(selection.isEmpty() && !service.busy());
    }
    active.imageId="system-images;android-31;default;x86_64";
    active.isolated=true;
    active.avd="Snapshot31";
    const auto legacy=active.target(cfg);
    page.setContext(legacy,"emulator-5554",legacy.name,"dev.mine",false,{},35);
    page.setProfiles({active},active,true);
    QVERIFY(!page.findChild<QPushButton *>("refreshEnvironment")->isEnabled());
    QVERIFY(!page.findChild<QPushButton *>("startProfile")->isEnabled());
    QCOMPARE(permissions->findData("android.permission.POST_NOTIFICATIONS"),-1);
    QCOMPARE(permissions->count(), 4);
    page.setContext(legacy,"emulator-5554",legacy.name,"dev.mine",false,{},31);
    active.options["apps"]=QVariantMap{{"dev.unavailable",false}};
    const auto old=page.forSession({{"api",31},{"wifi",true}},active);
    QVERIFY(!old.value("profileSettings").toMap().value("options").toMap().contains("apps"));
    QCOMPARE(old.value("api").toInt(),31);
    QCOMPARE(old.value("imageId").toString(),active.imageId);
    QCOMPARE(old.value("profileSettings").toMap().value("isolated"),QVariant(true));
    page.restore(old);
    QCOMPARE(label->text(),active.image().label());
    page.setContext(cfg,{},{},"dev.mine",false,{});
    QVERIFY(permissions->findData("android.permission.POST_NOTIFICATIONS")>=0);

    // Проверяем делегат на локальной строке без подключения ADB и записи в Android.
    const QSignalBlocker block(switches);
    auto *flag=switches->item(0,2);
    flag->setText({});
    flag->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsUserCheckable);
    flag->setCheckState(Qt::Unchecked);
    page.resize(1100,660);
    page.show();
    switches->setEnabled(true);
    switches->setCurrentCell(0,2);
    switches->setFocus();
    QTest::mouseClick(switches->viewport(),Qt::LeftButton,Qt::NoModifier,switches->visualItemRect(flag).center());
    QCOMPARE(flag->checkState(),Qt::Checked);
    QTest::keyClick(switches,Qt::Key_Space);
    QCOMPARE(flag->checkState(),Qt::Unchecked);
}

void EnvironmentPageTest::missingApps_data()
{
    QTest::addColumn<QString>("beforeInstall");
    QTest::newRow("profile") << QString();
    QTest::newRow("history-after-stop") << QString("stop");
    QTest::newRow("profile-after-apply") << QString("apply");
    QTest::newRow("profile-after-refresh") << QString("refresh");
}

void EnvironmentPageTest::missingApps()
{
    QFETCH(QString,beforeInstall);
    Adb adb;
    Environment service(adb);
    EnvironmentPage page(service);
    const auto cfg=Lab::Config::read();
    page.setContext(cfg,"emulator-5554",cfg.name,"dev.mine",false,{});
    const QVariantMap history{{"avd",cfg.name},{"imageId",cfg.imageId},{"wifi",true},
        {"packages",QStringList{"dev.mine","dev.present","dev.future","dev.later"}},
        {"disabled",QStringList{"dev.mine","dev.future","dev.later"}}};
    Lab::ProfileManager manager(cfg);
    auto profile=Profile::fromSession(history);
    profile.id="custom";
    profile.title="Additional APK";
    profile.applyDefaults(cfg);
    QCOMPARE(manager.save(profile),QString());
    const auto cleanup=qScopeGuard([&]{manager.remove(profile.uuid);});
    page.setProfiles(manager.profiles(),profile,true);
    if (beforeInstall=="stop") page.restore(history);

    // У клиента нет ни пути к ADB, ни устройства. Вместо синхронного отказа
    // передаём странице по одному контролируемому снимку на каждый запрос.
    QVariantMap snapshot{{"wifi",true},{"packages",QStringList{"dev.mine","dev.present"}}};
    const auto respond=[&](auto request){
        { const QSignalBlocker block(service); request(); }
        emit service.finished(snapshot,{});
    };
    respond([&]{page.refresh();});
    auto *apps=page.findChild<QTableWidget *>("environmentPackages");
    auto *switches=page.findChild<QTableWidget *>("environmentSwitches");
    auto *note=page.findChild<QLabel *>("changeNote");
    auto *install=page.findChild<QPushButton *>("installPackage");
    auto *apply=page.findChild<QPushButton *>("applyEnvironment");
    QVERIFY(apps && switches && note && install && apply);
    QCOMPARE(apps->rowCount(),1);
    QCOMPARE(apps->item(0,0)->text(),"dev.present");
    QVERIFY(note->text().contains("dev.future") && !note->text().contains("dev.mine"));
    QVERIFY(!note->isHidden() && note->toolTip().isEmpty());
    QVERIFY(!apply->isEnabled());
    switches->item(0,2)->setCheckState(Qt::Unchecked);
    apps->item(0,2)->setCheckState(Qt::Unchecked);
    QVERIFY(apply->isEnabled());
    const auto confirm=[]{
        auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(box && box->button(QMessageBox::Yes));
        box->button(QMessageBox::Yes)->click();
    };
    if (beforeInstall=="stop") {
        apps->setCurrentCell(0,0);
        respond([&]{page.findChild<QPushButton *>("stopPackage")->click();});
    } else if (beforeInstall=="refresh") {
        respond([&]{page.findChild<QPushButton *>("refreshEnvironment")->click();});
    } else if (beforeInstall=="apply") {
        QTimer::singleShot(0,&page,confirm);
        snapshot["wifi"]=false;
        snapshot["disabled"]=QStringList{"dev.present"};
        respond([&]{apply->click();});
        QVERIFY(!apply->isEnabled());
    }
    QVERIFY(note->text().contains("dev.future"));
    QVERIFY(install->isEnabled());
    const auto apk=tmp.filePath("future.apk");
    QFile file(apk);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    const bool nonNative=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restore=qScopeGuard([=]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,nonNative);});
    QTimer::singleShot(0,&page,[&]{
        auto *dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->selectFile(apk);
        static_cast<QDialog *>(dialog)->accept();
        QTimer::singleShot(0,&page,confirm);
    });
    snapshot["packages"]=QStringList{"dev.mine","dev.present","dev.future"};
    respond([&]{install->click();});
    QCOMPARE(apps->rowCount(),2);
    QCOMPARE(apps->item(0,0)->text(),"dev.future");
    QCOMPARE(apps->item(0,1)->data(Qt::UserRole),QVariant(true));
    QCOMPARE(apps->item(0,2)->checkState(),Qt::Unchecked);
    QCOMPARE(apps->item(1,2)->checkState(),Qt::Unchecked);
    QCOMPARE(switches->item(0,2)->checkState(),Qt::Unchecked);
    QVERIFY(note->text().contains("dev.later") && !note->text().contains("dev.mine"));
    QVERIFY(apply->isEnabled());
    Profile copy;
    connect(&page,&EnvironmentPage::draftRequested,&page,[&](const Profile &item){copy=item;});
    page.findChild<QPushButton *>("captureProfile")->click();
    QCOMPARE(copy.options.value("apps").toMap(),
             QVariantMap({{"dev.future",false},{"dev.present",false},{"dev.later",false}}));
    page.findChild<QPushButton *>("resetEditor")->click();
    QVERIFY(!apply->isEnabled());
    QVERIFY(!note->text().contains("dev.later"));
    QCOMPARE(Lab::ProfileManager(cfg).find(profile.uuid).options,profile.options);

    profile.avd=Lab::Config::isolatedAvd;
    profile.isolated=true;
    const auto isolated=profile.target(cfg);
    page.setContext(isolated,"emulator-5554",isolated.name,"dev.mine",false,{});
    page.setProfiles({profile},profile,true);
    snapshot["wifi"]=true;
    respond([&]{page.refresh();});
    QCOMPARE(apps->rowCount(),0);
    QVERIFY(!install->isEnabled() && !apply->isEnabled());
    QVERIFY(!note->text().contains("dev.later"));
    page.findChild<QPushButton *>("captureProfile")->click();
    QVERIFY(!copy.options.contains("apps"));
}

void EnvironmentPageTest::navigation()
{
    LabWindow window;
    window.resize(1150,750);
    window.show();
    window.showPage(4);
    QTest::qWait(60);
    auto *page=window.findChild<EnvironmentPage *>();
    QVERIFY(page && page->isVisible());
    auto *picker=page->findChild<QComboBox *>("environmentProfile");
    QVERIFY(picker && picker->count()>=5);
    picker->setCurrentIndex(2);
    QVERIFY(page->findChild<QPushButton *>("startProfile")->isEnabled());
    QVERIFY(!page->findChild<QPushButton *>("applyEnvironment")->isEnabled());
    auto *launch=window.findChild<QComboBox *>("launchProfile");
    auto *manager=window.findChild<Lab::ProfileManager *>();
    auto *editor=window.findChild<ProfilesPage *>();
    QVERIFY(launch && manager && editor);
    QCOMPARE(launch->currentData().toString(),"isolated");
    const auto original=Lab::Config::read();
    auto kit=manager->find("standard");
    kit.title="Example QA";
    kit.avd="OtherAvd";
    kit.id="custom";
    kit.uuid.clear();
    kit.applyDefaults(manager->config());
    QCOMPARE(manager->save(kit),QString());
    QCOMPARE(manager->setDefault(kit.uuid),QString());
    QCOMPARE(launch->currentData().toString(),"isolated");
    launch->setCurrentIndex(launch->findData(kit.uuid));
    QCOMPARE(picker->currentData().toString(),kit.uuid);
    QVERIFY(launch->currentText().startsWith("★ "));
    QCOMPARE(Lab::Config::read().lightName,original.lightName);
    QCOMPARE(Lab::Config::read().compatibleName,original.compatibleName);
    window.showPage(5);
    QVERIFY(editor->isVisible());
    for (const QString &code : {QStringLiteral("en"),QStringLiteral("ru")}) {
        QVERIFY(Lab::setLanguage(code));
        auto nav=window.findChildren<QPushButton *>();
        nav.removeIf([](QPushButton *button){return button->property("styleRole").toString()!="nav";});
        QCOMPARE(nav.size(),6);
        for (auto *button : nav) QTRY_VERIFY(button->width()>=button->sizeHint().width());
        QCOMPARE(launch->currentData().toString(),kit.uuid);
        QCOMPARE(picker->currentData().toString(),kit.uuid);
    }
    {
        LabWindow next;
        QCOMPARE(next.findChild<QComboBox *>("launchProfile")->currentData().toString(),kit.uuid);
    }
    QCOMPARE(manager->remove(kit.uuid),QString());
    QCOMPARE(launch->currentData().toString(),"current");
    window.showPage(4);
    picker->setCurrentIndex(picker->findData("isolated"));
    if (qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS")) {
        window.resize(1150,750);
        QTest::qWait(100);
        QVERIFY(window.grab().save(testViewPath("environment.png")));
    }
}

void EnvironmentPageTest::disposableDevice()
{
    const QString name=qEnvironmentVariable("APKLAB_TEST_AVD_NAME");
    const QString serial=qEnvironmentVariable("APKLAB_TEST_EMULATOR");
    if (serial.isEmpty() || !name.startsWith("DP_Check_")) QSKIP("A disposable Google APIs AVD is required");
    Adb adb;
    adb.configure(qEnvironmentVariable("ANDROID_HOME")+"/platform-tools/adb.exe");
    adb.selectDevice(serial);
    Environment service(adb);
    QSignalSpy finished(&service,&Environment::finished);
    Lab::Config cfg=Lab::Config::read();
    cfg.imageId=Lab::ImageCatalog::google34Id();
    cfg.name=name;
    EnvironmentPage page(service);
    page.resize(1100,660);
    page.setContext(cfg,serial,name,{},false,{});
    page.show();
    page.refresh();
    auto result=[&]()->QVariantMap {
        if (finished.isEmpty() && !finished.wait(45000)) return {};
        const auto args=finished.takeFirst();
        if (!args[1].toString().isEmpty()) qWarning()<<args[1].toString();
        return args[0].toMap();
    };
    const auto before=result();
    QVERIFY(!before.isEmpty());
    QCOMPARE(before.value("google").toString(),"enabled");
    auto *list=page.findChild<QTableWidget *>("environmentSwitches");
    auto *apply=page.findChild<QPushButton *>("applyEnvironment");
    QVERIFY(list && apply);
    const auto rows=list->findItems("Google Play Services",Qt::MatchExactly);
    QCOMPARE(rows.size(),1);
    const auto toggle=[&]{
        QTimer::singleShot(30,&page,[]{
            if (auto *prompt=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                prompt->button(QMessageBox::Yes)->click();
        });
        apply->click();
    };
    list->item(rows.first()->row(),2)->setCheckState(Qt::Unchecked);
    QVERIFY(apply->isEnabled());
    toggle();
    QCOMPARE(result().value("google").toString(),"disabled");
    page.findChild<QPushButton *>("restoreSwitches")->click();
    QVERIFY(apply->isEnabled());
    toggle();
    QCOMPARE(result().value("google").toString(),"enabled");
    if (qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS"))
        QVERIFY(page.grab().save(testViewPath("environment-live.png")));
    QVariantMap original,inverted;
    for (const auto key:{"wifi","location","mobile"}) {
        if (!before.contains(key)) continue;
        original[key]=before.value(key);
        inverted[key]=!before.value(key).toBool();
    }
    QVERIFY(original.contains("wifi") && original.contains("location"));
    service.apply(name,inverted);
    const auto changed=result();
    service.apply(name,original);
    const auto restored=result();
    for (auto it=original.cbegin(); it!=original.cend(); ++it) {
        QCOMPARE(changed.value(it.key()),inverted.value(it.key()));
        QCOMPARE(restored.value(it.key()),it.value());
    }
    const QString demo="dev.apklab.fixture";
    const QString path=demoApkPath();
    QVERIFY(QFileInfo::exists(path));
    service.packageAction(name,"install",path);
    QVERIFY(result().value("packages").toStringList().contains(demo));
    for (const auto action:{"launch","stop","disable","enable","clear","uninstall"}) {
        service.packageAction(name,action,demo);
        QVERIFY2(!result().isEmpty(),action);
    }
}

QTEST_MAIN(EnvironmentPageTest)
