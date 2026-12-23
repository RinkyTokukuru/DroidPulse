#include "window/inc/desktop_test.hpp"
#include "window/inc/window_fixture.hpp"
#include "window/inc/appearance.hpp"
#include "window/inc/window.hpp"
#include "window/inc/library_page.hpp"
#include "window/inc/overview_page.hpp"
#include "window/inc/profiles_page.hpp"
#include "window/inc/session_review.hpp"
#include "android/inc/android.hpp"
#include "android/inc/platform.hpp"
#include "core/inc/localization.hpp"
#include "diagnostics/inc/log_panel.hpp"
#include "diagnostics/inc/log_level_picker.hpp"
#include "diagnostics/inc/diagnostics_stream.hpp"
#include "history/inc/session_store.hpp"
#include "profiles/inc/profile_manager.hpp"
#include "session/inc/session_controller.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScopeGuard>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <algorithm>
#include <cstdio>

namespace {
QPushButton *installButton(OverviewPage *page)
{
    return page ? page->findChild<QPushButton *>("runBtn") : nullptr;
}
}

void DesktopTest::initTestCase()
{
    initWindowTest(tmp);
}

void DesktopTest::profile()
{
    Lab::Config cfg{tmp.path()+"/sdk",tmp.path()+"/avd","demo"};
    QVERIFY(!cfg.createProfile().isEmpty());
    QStringList files{cfg.sdk+"/emulator/emulator.exe",cfg.sdk+"/platform-tools/adb.exe",cfg.imageDir()+"/userdata.img"};
    for (const auto &name:Lab::ImageCatalog::requiredFiles()) files.append(cfg.imageDir()+"/"+name);
    for(const auto &file : std::as_const(files)){
        QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()));
        QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write("fixture"),7);
    }
    QCOMPARE(cfg.createProfile(),QString());
    auto file=cfg.avd+"/demo.avd/config.ini";
    QVERIFY(QFileInfo::exists(file));
    auto first=Lab::fingerprint(file);
    QVERIFY(!first.isEmpty());
    QVERIFY(cfg.createProfile().isEmpty());
    QCOMPARE(first,Lab::fingerprint(file));
    cfg.name="../bad";
    QVERIFY(!cfg.createProfile().isEmpty());
    QVERIFY(QDir(tmp.path()+"/sdk").rename("platform-tools","test-tools"));
}

void DesktopTest::basic()
{
    LabWindow w;
    w.show();
    for(int i=3;i>=0;--i) w.showPage(i);
    auto *library=w.findChild<QTableWidget *>("library");
    QVERIFY(library);
    auto *log=w.findChild<LogPanel *>();
    QVERIFY(log);
    auto *journal=w.findChild<QDialog *>();
    QVERIFY(journal);
    QTRY_VERIFY(w.isActiveWindow());
    QTest::keyClick(&w,Qt::Key_J,Qt::ControlModifier);
    QTRY_VERIFY(journal->isVisible());
    QVERIFY(journal->isAncestorOf(log));
    journal->close();
    QVERIFY(!journal->isAncestorOf(log));
    auto *toggle=w.findChild<QPushButton *>("journalBtn");
    QVERIFY(toggle);
    QCOMPARE(toggle->shortcut(),QKeySequence("Ctrl+J"));
    w.openApk("missing.apk");
    w.close();
}

void DesktopTest::removeDuringAnalysis()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto previous=qgetenv("APKLAB_DATA");
    const auto restore=qScopeGuard([&]{qputenv("APKLAB_DATA",previous);});
    QVERIFY(qputenv("APKLAB_DATA",dir.path().toUtf8()));
    QSettings prefs(dir.filePath("settings.ini"),QSettings::IniFormat);
    prefs.setValue("sdk",dir.filePath("sdk"));
    prefs.sync();
    const auto parser=dir.filePath("sdk/build-tools/36.0.0/aapt2.exe");
    QVERIFY(QDir().mkpath(QFileInfo(parser).absolutePath()));
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(),parser));
    const auto path=dir.filePath("sample.apk");
    const auto stored=dir.filePath("SAMPLE.apk");
    QVERIFY(QFile(path).open(QIODevice::WriteOnly));

    LabWindow window;
    auto *library=window.findChild<LibraryPage *>();
    auto *files=window.findChild<QTableWidget *>("library");
    auto *package=window.findChild<QLabel *>("packageLabel");
    auto *store=window.findChild<SessionStore *>();
    auto *android=window.findChild<AndroidController *>();
    QVERIFY(library && files && package && store && android);
    store->saveApk(stored,{{"label","Previous"}});
    QTRY_COMPARE(files->rowCount(),1);
    QSignalSpy analyzed(android,&AndroidController::analyzed);
    window.openApk(path);
    // Удаляем до возврата в цикл событий, куда поступает ответ тестового aapt2.
    emit library->removeRequested(stored);
    QTRY_COMPARE_WITH_TIMEOUT(analyzed.size(),1,10000);
    QCOMPARE(package->text(),"dev.test");
    // Дожидаемся всех операций в очереди хранилища, включая возможную повторную запись.
    QSignalSpy drained(store,&SessionStore::sessionsReady);
    store->refreshSessions();
    QTRY_COMPARE(drained.size(),1);
    QCOMPARE(files->rowCount(),0);
    window.openApk(path);
    QTRY_COMPARE_WITH_TIMEOUT(files->rowCount(),1,10000);
    QCOMPARE(files->item(0,2)->text(),"dev.test");
    emit library->removeRequested(path);
    QTRY_COMPARE(files->rowCount(),0);
    QCOMPARE(package->text(),"dev.test");
}

void DesktopTest::monitorStartup_data()
{
    QTest::addColumn<bool>("install");
    QTest::addColumn<bool>("close");
    QTest::newRow("installation blocked") << true << false;
    QTest::newRow("launch blocked") << false << false;
    QTest::newRow("closed during startup") << true << true;
}

void DesktopTest::monitorStartup()
{
    QFETCH(bool, install);
    QFETCH(bool, close);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto previous = qgetenv("APKLAB_DATA");
    const auto restore = qScopeGuard([&] { qputenv("APKLAB_DATA", previous); });
    QVERIFY(qputenv("APKLAB_DATA", dir.path().toUtf8()));
    for (const auto &name : {"sdk/platform-tools/adb.exe", "sdk/build-tools/36.0.0/aapt2.exe"}) {
        const auto dest = dir.filePath(name);
        QVERIFY(QDir().mkpath(QFileInfo(dest).absolutePath()));
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), dest));
    }
    const auto path = dir.filePath("sample.apk");
    QVERIFY(QFile(path).open(QIODevice::WriteOnly));
    LabWindow w;
    w.show();
    auto *ctrl = w.findChild<AndroidController *>();
    auto *devices = w.findChild<QComboBox *>("devices");
    auto *page = w.findChild<OverviewPage *>();
    auto *run = installButton(page);
    auto *store = w.findChild<SessionStore *>();
    QVERIFY(ctrl && devices && page && run && store);
    w.openApk(path);
    QTRY_VERIFY_WITH_TIMEOUT(devices->findData("test-device") > 0, 10000);
    devices->setCurrentIndex(devices->findData("test-device"));
    QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled(), 10000);
    auto *stream = ctrl->diagnostics();
    // У потока команд исправный имитатор ADB. Только собиратель журнала получает неверный путь.
    if (!close) stream->configure(dir.filePath("missing-adb.exe"));
    QSignalSpy started(stream, &DiagnosticsStream::monitorStarted);
    QSignalSpy sessions(store, &SessionStore::sessionsReady);
    QSignalSpy saved(store, &SessionStore::sessionReady);
    if (install) run->click();
    else emit page->launchRequested();
    if (close) w.close();
    else {
        QTRY_COMPARE(started.size(), 1);
        QVERIFY(!started.first().first().toBool());
        QVERIFY(run->isEnabled());
    }
    auto last = [&] {
        return sessions.isEmpty() ? QVariantMap{} : sessions.last().first().toList().value(0).toMap();
    };
    QTRY_VERIFY(last().value("end").toLongLong() > 0);
    store->loadSession(last().value("id").toString());
    QTRY_COMPARE(saved.size(), 1);
    QStringList logs;
    for (const auto &row : saved.first().at(1).toList()) logs << row.toMap().value("text").toString();
    if (!close) QVERIFY(logs.join(' ').contains("Не удалось запустить Logcat"));
    QVERIFY(logs.contains("Сеанс завершён"));
    QVERIFY(!QFileInfo::exists(dir.filePath("command-sent")));
}

void DesktopTest::openDemo()
{
    const auto path=demoApkPath();
    if (!QFileInfo::exists(path)) QSKIP("Build the fixture APK for integration test");
    QDir tools(Lab::Config::read().sdk+"/build-tools");
    const auto versions=tools.entryList(QDir::Dirs|QDir::NoDotAndDotDot);
    if (std::none_of(versions.cbegin(),versions.cend(),[&](const QString &folder){
        return QFileInfo(tools.filePath(folder+"/aapt2.exe")).isFile();
    })) QSKIP("Configure ANDROID_HOME with Android Build-Tools for the APK integration test");
    LabWindow w;
    w.show();
    auto *library=w.findChild<QTableWidget *>("library");
    QVERIFY(library);
    w.openApk(path);
    QTRY_COMPARE_WITH_TIMEOUT(library->rowCount(),1,15000);
    QCOMPARE(library->item(0,0)->text(),"DroidPulse Demo");
    auto *info=w.findChild<QPushButton *>("infoBtn");
    QVERIFY(info && info->isVisible() && info->isEnabled());
    QString dialogName,summary;
    int pageCount=0;
    QTimer::singleShot(0,&w,[&]{
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        dialogName=dialog->objectName();
        if (auto *tabs=dialog->findChild<QTabWidget *>("tabs")) pageCount=tabs->count();
        if (auto *box=dialog->findChild<QPlainTextEdit *>("summary")) summary=box->toPlainText();
        dialog->reject();
    });
    // Keep an unexpected modal window from blocking the test runner.
    QTimer::singleShot(3000,&w,[&w]{
        for (auto *dialog:w.findChildren<QDialog *>())
            if (dialog->isVisible() && dialog->isModal()) dialog->reject();
    });
    info->click();
    QCOMPARE(dialogName,"ApkDetails");
    QCOMPARE(pageCount,4);
    QVERIFY(summary.contains("dev.apklab.fixture"));
    if(qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS")){
        w.resize(1250,800);
        for(int i=0;i<4;i++){
            w.showPage(i); QTest::qWait(70);
            w.grab().save(testViewPath("modes-tab"+QString::number(i)+".png"));
        }
    }
    w.close();
}

void DesktopTest::emulator()
{
    const QString serial=qEnvironmentVariable("APKLAB_TEST_EMULATOR");
    if(serial.isEmpty()) QSKIP("Set APKLAB_TEST_EMULATOR to run the optional Android test.");
    QVERIFY(QRegularExpression("^emulator-[0-9]+$").match(serial).hasMatch());
    const auto sdk=qEnvironmentVariable("ANDROID_HOME");
    const auto path=demoApkPath();
    QVERIFY(QFileInfo::exists(path));
    auto adb=[&](QStringList args, bool *ok=nullptr) {
        QProcess p;
        p.start(sdk+"/platform-tools/adb.exe",QStringList{"-s",serial}+args);
        const bool done=p.waitForFinished(15000) && p.exitStatus()==QProcess::NormalExit && p.exitCode()==0;
        if (ok) *ok=done;
        if (!done) {
            qWarning()<<"adb failed"<<args<<p.errorString()<<p.exitCode()<<p.readAllStandardError().left(500);
            return QString();
        }
        return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    };
    QCOMPARE(adb({"shell","getprop","sys.boot_completed"}),QString("1"));
    const auto avd=adb({"emu","avd","name"}).section('\n',0,0).trimmed();
    const bool disposable=avd.startsWith("DP_Check_") && avd==qEnvironmentVariable("APKLAB_TEST_AVD_NAME");
    QVERIFY(avd=="APK_Lab_34_AOSP" || avd=="APK_Lab_34" || disposable);
    auto cfg=Lab::Config::read();
    const auto aosp=Lab::ImageCatalog::aosp34Id();
    const auto google=Lab::ImageCatalog::google34Id();
    const bool explicitId=qEnvironmentVariableIsSet("APKLAB_TEST_IMAGE_ID");
    const bool explicitApi=qEnvironmentVariableIsSet("APKLAB_TEST_API");
    auto imageId=qEnvironmentVariable("APKLAB_TEST_IMAGE_ID");
    if (explicitId) QVERIFY(Lab::ImageCatalog::get(imageId).valid());
    if (disposable) {
        const auto home=QDir::fromNativeSeparators(qEnvironmentVariable("ANDROID_AVD_HOME"));
        if (!home.isEmpty()) {
            QVERIFY(QDir::isAbsolutePath(home));
            cfg.avd=home;
        }
        auto probe=cfg;
        probe.name=avd;
        if (QFileInfo::exists(cfg.avd+"/"+avd+".ini")) {
            QStringList matches;
            for (const auto &entry:Lab::ImageCatalog::all()) {
                probe.imageId=entry.id;
                if (probe.avdError().isEmpty()) matches.append(entry.id);
            }
            if (explicitId) QVERIFY(matches.contains(imageId));
            else {
                QCOMPARE(matches.size(),1);
                imageId=matches.first();
            }
        } else if (!explicitId) {
            QVERIFY2(!explicitApi,"Set APKLAB_TEST_IMAGE_ID or ANDROID_AVD_HOME to identify the AVD package");
            imageId=google;
        }
        probe.imageId=imageId;
        QCOMPARE(probe.avdError(),QString());
        if (imageId==aosp) cfg.lightName=avd;
        if (imageId==google) cfg.compatibleName=avd;
    } else {
        const auto expected=avd=="APK_Lab_34_AOSP"?aosp:google;
        if (explicitId) QCOMPARE(imageId,expected);
        imageId=expected;
    }
    const auto &image=Lab::ImageCatalog::get(imageId);
    QVERIFY(image.valid());
    const int api=image.apiLevel;
    if (explicitApi) QCOMPARE(qEnvironmentVariableIntValue("APKLAB_TEST_API"),api);
    QCOMPARE(adb({"shell","getprop","ro.build.version.sdk"}).toInt(),api);
    QCOMPARE(adb({"shell","getprop","ro.product.cpu.abi"}),image.abi);
    const bool googleApps=image.tag=="google_apis";
    qInfo()<<"Android image verified"<<image.label()<<image.id<<avd;
    const auto packages=adb({"shell","pm","list","packages"}).split(QRegularExpression("[\\r\\n]+"),Qt::SkipEmptyParts);
    QVERIFY(packages.contains("package:com.android.settings"));
    QCOMPARE(packages.contains("package:com.google.android.gms"),googleApps);
    QCOMPARE(packages.contains("package:com.google.android.gsf"),googleApps);
    const bool english=qEnvironmentVariable("APKLAB_TEST_LANGUAGE")=="en";
    if (english) {
        QCOMPARE(qEnvironmentVariable("APKLAB_DATA"),tmp.path());
        QVERIFY(Lab::saveLanguagePreference("en"));
        Lab::installTranslations(*qApp);
        QCOMPARE(Lab::languageCode(),QString("en"));
    }
    // Старые привязки AVD продолжают работать, но окно больше их не записывает.
    QSettings legacy(tmp.filePath("settings.ini"),QSettings::IniFormat);
    legacy.setValue("mode",imageId==aosp?"compatible":"light");
    legacy.setValue("name",cfg.compatibleName);
    legacy.setValue("lightName",cfg.lightName);
    legacy.sync();
    QVERIFY(cfg.savePaths());
    LabWindow w;
    w.resize(1320,850); w.show();
    auto *ctrl=w.findChild<AndroidController *>();
    auto *store=w.findChild<SessionStore *>();
    auto *panel=w.findChild<LogPanel *>();
    auto *devices=w.findChild<QComboBox *>("devices");
    auto *page=w.findChild<OverviewPage *>();
    QVERIFY(page);
    auto btn=[page](const QString &name){return page->findChild<QPushButton *>(name);};
    QStringList lines; QVariantMap sample;
    connect(ctrl,&AndroidController::message,&w,[](QString text,bool error){qInfo()<<error<<text;});
    connect(ctrl,&AndroidController::logLine,&w,[&](QString text){
        if(text.contains("LabDemo")||text.contains("Lab demo crash")) lines<<text;
    });
    connect(ctrl,&AndroidController::metrics,&w,[&](QVariantMap data){
        if(data.contains("ram")) sample=data;
    });
    QSignalSpy issues(panel,&LogPanel::issueFound);
    QSignalSpy captures(ctrl,&AndroidController::screenshotReady);
    QSignalSpy sessions(store,&SessionStore::sessionsReady);
    QSignalSpy saved(store,&SessionStore::sessionReady);
    auto *launch=w.findChild<QComboBox *>("launchProfile");
    QVERIFY(launch);
    QTRY_VERIFY_WITH_TIMEOUT(devices->findData(serial)>0,15000);
    QCOMPARE(ctrl->deviceAvd(serial),avd);
    QVERIFY(devices->currentData().toString()!=serial);
    const bool builtin=imageId==aosp || imageId==google;
    if (builtin) {
        launch->setCurrentIndex(launch->findData(imageId==aosp?"minimal":"standard"));
        QTRY_COMPARE_WITH_TIMEOUT(devices->currentData().toString(),serial,15000);
    }
    auto *manager=w.findChild<Lab::ProfileManager *>();
    auto *profiles=w.findChild<ProfilesPage *>();
    const bool profileRun=disposable && (!builtin || qEnvironmentVariable("APKLAB_TEST_PROFILES")=="1");
    Lab::Profile kit;
    if (profileRun) {
        QVERIFY(manager && launch && profiles);
        kit.id="custom";
        kit.title="Device QA";
        kit.avd=avd;
        kit.imageId=image.id;
        kit.applyDefaults(manager->config());
        kit.logLevels=2 | 16; // Debug и Error, без Info и Warn.
        kit.ramMiB=2048;
        kit.cores=2;
        kit.coldBoot=true;
        QCOMPARE(manager->save(kit),QString());
        QVERIFY(!kit.uuid.isEmpty());
        QTRY_VERIFY(launch->isEnabled());
        launch->setCurrentIndex(launch->findData(kit.uuid));
        QCOMPARE(launch->currentData().toString(),kit.uuid);
        QCOMPARE(w.findChild<QComboBox *>("environmentProfile")->currentData().toString(),kit.uuid);
        QTRY_COMPARE_WITH_TIMEOUT(devices->currentData().toString(),serial,15000);
        QCOMPARE(Lab::Config::read().compatibleName,cfg.compatibleName);
        QCOMPARE(Lab::Config::read().lightName,cfg.lightName);
        QCOMPARE(Lab::Config::read().imageId,imageId==aosp?google:aosp);
        auto *images=w.findChild<QPushButton *>("imagesBtn");
        QVERIFY(images && images->isEnabled());
        profiles->selectProfile(kit.uuid);
        QCOMPARE(profiles->findChild<QComboBox *>("kitImage")->currentData().toString(),image.id);
        if (qEnvironmentVariable("APKLAB_TEST_VIEWS")=="1") {
            w.showPage(5);
            QTest::qWait(150);
            QVERIFY(w.grab().save(testViewPath("android-profile.png")));
            w.showPage(3);
            QTest::qWait(150);
            QVERIFY(images->isVisible());
            QVERIFY(w.grab().save(testViewPath("android-settings.png")));
            w.showPage(0);
        }
    }
    w.openApk(path);
    QTRY_VERIFY_WITH_TIMEOUT(devices->findData(serial)>0,15000);
    devices->setCurrentIndex(devices->findData(serial));
    auto *run=installButton(page);
    QVERIFY(run);
    QCOMPARE(run->text(),english?"Install and run":"Установить и запустить");
    if (english) qInfo()<<"English UI verified: Install and run";
    QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled(),15000);
    run->click();
    QVERIFY(!launch->isEnabled());
    QVERIFY(!w.findChild<QPushButton *>("imagesBtn")->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(lines.join('\n').contains("fixture started"),45000);
    QTRY_VERIFY_WITH_TIMEOUT(sample.contains("ram"),25000);
    qInfo()<<"Measurements"<<sample;
    QVERIFY(!sample.value("pids").toStringList().isEmpty());
    QVERIFY(sample.value("activity").toString().contains("MainActivity"));
    QVERIFY(sample.contains("cpu"));
    const auto first=sample.value("pids").toStringList();
    QString themedSession;
    if (disposable && qEnvironmentVariable("APKLAB_TEST_VIEWS")=="1") {
        auto *session=w.findChild<SessionController *>();
        QVERIFY(session);
        themedSession=session->id();
        QVERIFY(!themedSession.isEmpty());
        auto *severity=panel->findChild<Diagnostics::LogLevelPicker *>("logLevels");
        auto *levelButton=panel->findChild<QPushButton *>("logSeverity");
        auto showLevels=[&](const QString &theme) {
            QVERIFY(levelButton && severity);
            levelButton->click();
            QTRY_VERIFY(severity->isVisible());
            QTest::qWait(80);
            // Qt::Popup имеет собственное окно. Сохраняем его в координатах главного.
            auto image=w.grab();
            QPainter painter(&image);
            painter.drawPixmap(w.mapFromGlobal(severity->mapToGlobal(QPoint())),severity->grab());
            painter.end();
            QVERIFY(image.save(testViewPath("levels-"+theme+".png")));
            QTest::keyClick(severity,Qt::Key_Escape);
            QTRY_VERIFY(!severity->isVisible());
        };
        if (profileRun) {
            QVERIFY(severity && !launch->isEnabled());
            QCOMPARE(severity->levels(),kit.logLevels);
            showLevels("light");
            w.showPage(5);
            profiles->selectProfile(kit.uuid);
            auto *name=profiles->findChild<QLineEdit *>("kitName");
            auto *level=profiles->findChild<Diagnostics::LogLevelPicker *>("kitLogLevels");
            auto *save=profiles->findChild<QPushButton *>("saveProfile");
            auto *activate=profiles->findChild<QPushButton *>("activateProfile");
            QVERIFY(name && level && save && activate && !activate->isEnabled());
            QCOMPARE(name->text(),kit.title);
            name->setText("Device QA v2");
            auto *errorLevels=level->findChild<QPushButton *>("errorLevels");
            QVERIFY(errorLevels && errorLevels->isEnabled());
            errorLevels->click();
            QVERIFY(save->isEnabled());
            save->click();
            QCOMPARE(manager->find(kit.uuid).title,"Device QA v2");
            QCOMPARE(manager->find(kit.uuid).logLevels,16 | 32);
            QCOMPARE(launch->currentText(),kit.title);
            QCOMPARE(launch->currentData().toString(),kit.uuid);
            QCOMPARE(session->id(),themedSession);
            QCOMPARE(devices->currentData().toString(),serial);
            QCOMPARE(severity->levels(),kit.logLevels);
            QTest::qWait(100);
            QVERIFY(w.grab().save(testViewPath("profiles-recording.png")));
        }
        w.showPage(3);
        auto *theme=w.findChild<QComboBox *>("themePicker");
        QVERIFY(theme && theme->isVisible() && theme->isEnabled());
        QCOMPARE(UiLab::currentTheme(),UiLab::Theme::Light);
        theme->setCurrentIndex(1);
        QTRY_COMPARE(UiLab::currentTheme(),UiLab::Theme::Dark);
        QVERIFY(qApp->palette().color(QPalette::Window).lightness()<128);
        w.showPage(0);
        QTRY_VERIFY(run->isVisible());
        QCOMPARE(session->id(),themedSession);
        QVERIFY(!launch->isEnabled());
        qInfo()<<"Dark theme applied during recording";
        if (profileRun) {
            QCOMPARE(severity->levels(),kit.logLevels);
            showLevels("dark");
        }
        if (english) {
            auto *language=w.findChild<QComboBox *>("languagePicker");
            auto *search=panel->findChild<QLineEdit *>("logSearch");
            auto *title=page->findChild<QLabel *>("title");
            auto *icon=page->findChild<QLabel *>("fileIcon");
            auto *logo=w.findChild<QLabel *>("logo");
            auto *end=btn("endBtn");
            QVERIFY(language && search && title && icon && logo && end);
            QCOMPARE(language->count(),2);
            QCOMPARE(title->text(),"DroidPulse Demo");
            QVERIFY(!icon->pixmap().isNull() && !logo->pixmap().isNull());
            const auto iconKey=icon->pixmap().cacheKey(),logoKey=logo->pixmap().cacheKey();
            QSignalSpy states(session,&SessionController::stateChanged);
            QSignalSpy targets(page,&OverviewPage::deviceSelected);
            search->setText("fixture");
            for (const QString &code : {QStringLiteral("ru"),QStringLiteral("en")}) {
                w.showPage(3);
                QVERIFY(language->isVisible() && language->isEnabled());
                language->setCurrentIndex(language->findData(code));
                QTRY_COMPARE(Lab::languageCode(),code);
                QTRY_COMPARE(run->text(),code=="en"?"Install and run":"Установить и запустить");
                QCOMPARE(end->text(),code=="en"?"End session":"Завершить сеанс");
                QCOMPARE(Lab::languagePreference(),code);
                w.showPage(0);
                QTRY_VERIFY(run->isVisible());
                // После LanguageChange Qt пересчитывает геометрию в очереди событий.
                for (auto name : {"navLaunch","navLibrary","navHistory","navSettings","navEnvironment","navProfiles"}) {
                    auto *button=w.findChild<QPushButton *>(name);
                    QVERIFY(button);
                    QCOMPARE(button->property("styleRole").toString(),"nav");
                    QTRY_VERIFY(button->width()>=button->sizeHint().width());
                }
                auto *open=w.findChild<QPushButton *>("openBtn");
                QVERIFY(open);
                QTRY_VERIFY(open->width()>=open->sizeHint().width());
                QTest::qWait(100);
                QCOMPARE(session->state(),SessionController::State::Recording);
                QCOMPARE(session->id(),themedSession);
                QCOMPARE(session->latestMetrics().value("pids").toStringList(),first);
                QCOMPARE(devices->currentData().toString(),serial);
                QCOMPARE(ctrl->deviceAvd(serial),avd);
                QCOMPARE(title->text(),"DroidPulse Demo");
                QCOMPARE(icon->pixmap().cacheKey(),iconKey);
                QCOMPARE(logo->pixmap().cacheKey(),logoKey);
                QCOMPARE(search->text(),"fixture");
                if (profileRun) QCOMPARE(severity->levels(),kit.logLevels);
                QVERIFY(!launch->isEnabled() && !run->isEnabled() && end->isEnabled());
                QVERIFY(states.isEmpty() && targets.isEmpty());
                QVERIFY(w.grab().save(testViewPath("recording-"+code+".png")));
            }
            search->clear();
            qInfo()<<"Live language switch verified during recording"<<themedSession<<first;
        }
        if (profileRun) severity->setLevels(Lab::LogLevels::all);
    }
    auto *shot=btn("captureBtn"); QVERIFY(shot);
    shot->click();
    QTRY_VERIFY_WITH_TIMEOUT(!captures.isEmpty(),15000);
    QVERIFY(captures.first()[1].toBool());
    QVERIFY(QFileInfo::exists(captures.first()[0].toString()));
    // У одноразового AVD во время первой загрузки возможны системные ANR.
    // Ошибки самого APK и диалоги на пользовательских устройствах не закрываем.
    const QRegularExpression systemDialog(
        R"xml(text="(System UI|Process system) isn't responding" resource-id="android:id/alertTitle"[^>]+package="android")xml");
    const QRegularExpression waitButton(
        R"xml(resource-id="android:id/aerr_wait"[^>]+package="android"[^>]+bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]")xml");
    int waitsLeft=4;
    auto currentView=[&] {
        for (;;) {
            const auto result=adb({"shell","uiautomator","dump","/data/local/tmp/lab-view.xml"});
            if (!result.contains("lab-view.xml")) return QString();
            const auto tree=adb({"shell","cat","/data/local/tmp/lab-view.xml"});
            if (!disposable || !waitsLeft) return tree;
            const auto dialog=systemDialog.match(tree), button=waitButton.match(tree);
            if (!dialog.hasMatch() || !button.hasMatch() ||
                adb({"emu","avd","name"}).section('\n',0,0).trimmed()!=avd) return tree;
            const auto x=(button.captured(1).toInt()+button.captured(3).toInt())/2;
            const auto y=(button.captured(2).toInt()+button.captured(4).toInt())/2;
            qWarning()<<"Choosing Wait on disposable AVD"<<avd<<"for system ANR:"<<dialog.captured(1);
            --waitsLeft;
            adb({"shell","input","tap",QString::number(x),QString::number(y)});
            QTest::qWait(1000);
        }
    };
    auto tap=[&](const QString &title){
        const auto tree=currentView();
        auto re=QRegularExpression("text=\""+title+"\"[^>]+bounds=\"\\[(\\d+),(\\d+)\\]\\[(\\d+),(\\d+)\\]",QRegularExpression::CaseInsensitiveOption);
        auto match=re.match(tree);
        if(!match.hasMatch()) { qWarning()<<tree.left(3000); return false; }
        auto x=(match.captured(1).toInt()+match.captured(3).toInt())/2;
        auto y=(match.captured(2).toInt()+match.captured(4).toInt())/2;
        adb({"shell","input","tap",QString::number(x),QString::number(y)});
        return true;
    };
    QVERIFY(tap("Проверка клавиатуры"));
    // QTRY не учитывает время внутри блокирующих вызовов ADB. На холодном старте
    // фокус уже может быть у поля, когда соединение с клавиатурой ещё не готово.
    const QRegularExpression field(
        R"xml(text="([^"]*)"[^>]+class="android\.widget\.EditText" package="dev\.apklab\.fixture"[^>]+focused="true")xml");
    const QRegularExpression focusedApp(R"(mCurrentFocus=[^\n]*dev\.apklab\.fixture/)");
    const QRegularExpression connected(R"(mServedInputConnection=(?!null)[^\n]*mServedView=android\.widget\.EditText)");
    QDeadlineTimer until(30000);
    QString text;
    int attempts=0;
    while (!until.hasExpired()) {
        const auto input=field.match(currentView());
        if (input.hasMatch()) {
            text=input.captured(1);
            if (text=="hello") break;
            if (!text.isEmpty() && text!="Проверка клавиатуры") break;
            if (attempts<2 && focusedApp.match(adb({"shell","dumpsys","window"})).hasMatch()
                && connected.match(adb({"shell","dumpsys","input_method"})).hasMatch()) {
                if (attempts>0) qWarning()<<"Retrying input into the empty, focused demo field";
                ++attempts;
                bool sent=false;
                adb({"shell","input","text","hello"}, &sent);
                QVERIFY(sent);
            }
        }
        QTest::qWait(250);
    }
    QVERIFY(attempts>0);
    QCOMPARE(text,QString("hello"));
    if(adb({"shell","dumpsys","input_method"}).contains("mInputShown=true"))
        adb({"shell","input","keyevent","KEYCODE_BACK"});
    QVERIFY(tap("Запись в журнал"));
    QTRY_VERIFY_WITH_TIMEOUT(lines.join('\n').contains("Manual event"),10000);
    auto *flag=btn("markBtn"); QVERIFY(flag);
    QTimer::singleShot(500,&w,[]{
        if(auto *dialog=qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
            dialog->setTextValue("Контрольная отметка");
            dialog->accept();
        }
    });
    flag->click();
    QTRY_COMPARE_WITH_TIMEOUT(captures.size(),2,15000);
    QVERIFY(captures.last()[1].toBool());
    QVERIFY(tap("Тестовый вылет"));
    QTRY_VERIFY_WITH_TIMEOUT(lines.join('\n').contains("Lab demo crash"),10000);
    QTRY_VERIFY_WITH_TIMEOUT(!issues.isEmpty(),10000);
    auto *restart=btn("restartBtn"); QVERIFY(restart);
    restart->click();
    QTRY_VERIFY_WITH_TIMEOUT(sample.value("pids").toStringList()!=first,30000);
    QVERIFY(w.grab().save(testViewPath(googleApps?"modes-google.png":"modes-aosp.png")));
    auto *rotate=btn("rotateBtn"); QVERIFY(rotate); rotate->click();
    QTRY_COMPARE_WITH_TIMEOUT(adb({"shell","wm","user-rotation"}),QString("lock 1"),6000);
    rotate->click();
    QTRY_VERIFY_WITH_TIMEOUT(adb({"shell","wm","user-rotation"}).startsWith("free"),6000);
    auto *stop=btn("stopBtn"); QVERIFY(stop);
    stop->click();
    QTRY_VERIFY_WITH_TIMEOUT(adb({"shell","pidof","dev.apklab.fixture"}).isEmpty(),10000);
    auto *finish=btn("endBtn"); QVERIFY(finish); finish->click();
    QTRY_VERIFY_WITH_TIMEOUT(!sessions.isEmpty()&&!sessions.last().first().toList().isEmpty()
           &&sessions.last().first().toList().first().toMap().value("end").toLongLong()>0,10000);
    store->loadSession(sessions.last().first().toList().first().toMap().value("id").toString());
    QTRY_VERIFY_WITH_TIMEOUT(!saved.isEmpty(),15000);
    if (!themedSession.isEmpty()) QCOMPARE(saved.first().at(0).toString(),themedSession);
    const auto environment=saved.first()[4].toMap();
    QCOMPARE(environment.value("imageId").toString(),image.id);
    QVERIFY(!environment.contains("mode"));
    QVERIFY(!environment.value("profileSettings").toMap().contains("apiLevel"));
    if (profileRun) {
        QCOMPARE(environment.value("profileId").toString(),"custom");
        QCOMPARE(environment.value("profileUuid").toString(),kit.uuid);
        QCOMPARE(environment.value("profile").toString(),kit.title);
        const auto requested=environment.value("profileSettings").toMap();
        QVERIFY(requested.contains("isolated") && !requested.value("isolated").toBool());
        QCOMPARE(requested.value("logLevels").toInt(),kit.logLevels);
        QCOMPARE(requested.value("ramMiB").toInt(),kit.ramMiB);
        QCOMPARE(requested.value("cores").toInt(),kit.cores);
        QVERIFY(requested.value("coldBoot").toBool());
        QTRY_COMPARE(launch->currentText(),themedSession.isEmpty()?kit.title:QString("Device QA v2"));
        QCOMPARE(launch->currentData().toString(),kit.uuid);
    }
    QCOMPARE(environment.value("avd").toString(),avd);
    QCOMPARE(environment.value("api").toInt(),api);
    QCOMPARE(environment.value("captured").toBool(),true);
    QCOMPARE(environment.value("google").toString(),googleApps?"enabled":"missing");
    QVERIFY(!environment.value("packages").toStringList().contains("dev.apklab.fixture"));
    QCOMPARE(saved.first()[3].toList().size(),2);
    QCOMPARE(saved.first()[3].toList().last().toMap().value("note").toString(),QString("Контрольная отметка"));
    QVERIFY(!saved.first()[2].toList().isEmpty());
    bool crash=false,recordedProfile=false;
    for(auto v:saved.first()[1].toList()){
        const auto m=v.toMap();
        if (m.value("text").toString().contains("Lab demo crash") && m.value("app").toBool()) crash=true;
        if (m.value("text").toString().contains(avd) &&
            m.value("text").toString().contains(image.label())) recordedProfile=true;
    }
    QVERIFY(crash);
    QVERIFY(recordedProfile);
    if(qEnvironmentVariable("APKLAB_TEST_VIEWS")=="1"){
        w.showPage(2);
        auto *table=w.findChild<QTableWidget *>("sessions");
        QVERIFY(table);
        auto *review=table->parentWidget()->findChild<QPushButton *>("view");
        QVERIFY(review);
        QTRY_VERIFY(table->rowCount()>0);
        table->selectRow(0);
        review->click();
        QTRY_VERIFY_WITH_TIMEOUT(w.findChild<SessionReview *>(),10000);
        auto *tabs=w.findChild<SessionReview *>()->findChild<QTabWidget *>("tabs");
        QVERIFY(tabs && tabs->count()==4);
        QCOMPARE(tabs->tabText(2),english?"Bookmarks":"Отметки");
        tabs->setCurrentIndex(2);
        auto *list=tabs->currentWidget()->findChild<QListWidget *>();
        auto *context=tabs->currentWidget()->findChild<QPlainTextEdit *>();
        QVERIFY(list && context && list->count()==2);
        list->setCurrentRow(1);
        QVERIFY(context->toPlainText().contains("Контрольная отметка"));
        QTest::qWait(100);
        if(context->find("Manual event")) context->centerCursor();
        QVERIFY(tabs->window()->grab().save(testViewPath("mark.png")));
        tabs->setCurrentIndex(3);
        auto *restore=tabs->currentWidget()->findChild<QPushButton *>("restoreEnvironment");
        QVERIFY(restore && restore->isEnabled());
        restore->click();
        auto *profile=w.findChild<QComboBox *>("environmentProfile");
        QTRY_VERIFY(profile && profile->isVisible());
        QCOMPARE(profile->currentText(),english?"From history":"Из истории");
    }
    const auto report=tmp.filePath("session.zip");
    store->exportSession(saved.first().at(0).toString(),report);
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(report).size()>10000,15000);
    {
        QTemporaryDir unpacked;
        QVERIFY(unpacked.isValid());
        QProcess tar;
        tar.setWorkingDirectory(unpacked.path());
        tar.start(QDir(qEnvironmentVariable("SystemRoot","C:/Windows")).filePath("System32/tar.exe"),{"-xf",report});
        QVERIFY(tar.waitForFinished(15000));
        QCOMPARE(tar.exitCode(),0);
        QFile html(unpacked.filePath("report.html"));
        QVERIFY(html.open(QIODevice::ReadOnly));
        const auto body=html.readAll();
        if (english) {
            QVERIFY(body.contains("<html lang=\"en\">"));
            QVERIFY(body.contains("<h2>Session log</h2>"));
            QVERIFY(body.contains("Manual event"));
        }
        QVERIFY(body.contains(QStringLiteral("Контрольная отметка").toUtf8()));
        QFile json(unpacked.filePath("session.json"));
        QVERIFY(json.open(QIODevice::ReadOnly));
        const auto reportSession=QJsonDocument::fromJson(json.readAll()).toVariant().toMap().value("session").toMap();
        const auto profile=reportSession.value("environment").toMap();
        QCOMPARE(profile.value("api").toInt(),api);
        QCOMPARE(profile.value("imageId").toString(),image.id);
        QVERIFY(!profile.contains("mode"));
        QVERIFY(!profile.value("profileSettings").toMap().contains("apiLevel"));
        qInfo()<<"Android image and API in history and exported ZIP verified"<<image.id<<api;
        if (profileRun) {
            if (english) QVERIFY(body.contains("Profile settings") && body.contains("Android state at launch"));
            QVERIFY(body.contains(kit.uuid.toUtf8()) && body.contains(kit.title.toUtf8()));
            QCOMPARE(profile.value("profileUuid").toString(),kit.uuid);
            QCOMPARE(profile.value("profile").toString(),kit.title);
            QCOMPARE(profile.value("profileSettings").toMap().value("logLevels").toInt(),kit.logLevels);
            bool recordedInfo=false;
            for (const auto &row:saved.first()[1].toList()) {
                const auto entry=row.toMap();
                if (entry.value("level")=="I" && entry.value("text").toString().contains("fixture started"))
                    recordedInfo=true;
            }
            QVERIFY(recordedInfo);
            qInfo()<<"Independent D and E levels verified";
            qInfo()<<"Profile snapshot and initial filter verified"<<kit.uuid<<kit.title<<kit.logLevels;
        }
        if (english) qInfo()<<"English ZIP verified: Session log, original Logcat and comment";
    }
    qInfo()<<"Logs"<<saved.first()[1].toList().size()<<"Metrics"<<saved.first()[2].toList().size()<<"Issues"<<issues.size();
    w.close();
}

int main(int argc, char **argv)
{
    // Копии EXE из тестового SDK создают одно устройство и минимальный манифест.
    const auto tool = QFileInfo(QString::fromLocal8Bit(argv[0])).fileName();
    if (tool == "aapt2.exe" || tool == "adb.exe") {
        QCoreApplication app(argc, argv);
        const auto args = app.arguments().mid(1);
        if (tool == "aapt2.exe") {
            std::puts("package: name='dev.test' versionName='1'");
        } else if (args == QStringList{"devices"}) {
            std::puts("List of devices attached\ntest-device\tdevice");
        } else if (args.contains("install") || args.contains("resolve-activity")) {
            QFile marker(qEnvironmentVariable("APKLAB_DATA")+"/command-sent");
            if (!marker.open(QIODevice::WriteOnly)) return 3;
        }
        return 0;
    }
    QApplication app(argc, argv);
    DesktopTest suite;
    return QTest::qExec(&suite, argc, argv);
}
