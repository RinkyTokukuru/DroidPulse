#include <QtTest>
#include <algorithm>
#include "window.h"
#include "updatespanel.h"
#include "appearance.h"
#include <QTableWidget>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QTabWidget>
#include <QComboBox>
#include <QInputDialog>
#include "android.h"
#include "diagnostics.h"
#include "history.h"
#include "setup.h"
#include <QPlainTextEdit>
#include <QCheckBox>

class DesktopTest : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
private slots:
    void initTestCase(){
        QVERIFY(tmp.isValid());
        qputenv("APKLAB_DATA",tmp.path().toUtf8());
        UiLab::applyTheme(*qApp);
        qApp->setApplicationVersion("1.2.1");
    }
    void updates(){
        QSettings prefs(tmp.path()+"/settings.ini",QSettings::IniFormat);
        prefs.beginGroup("updates");
        prefs.remove("");
        {
            LabWindow w;
            w.show();
            w.showPage(3);
            auto *panel = w.findChild<UpdatesPanel *>();
            QVERIFY(panel);
            auto *repo = panel->findChild<QLineEdit *>("updateRepo");
            auto *automatic = panel->findChild<QCheckBox *>();
            auto *service = panel->findChild<Updates::Releases *>();
            auto *action = panel->actionButton();
            QVERIFY(repo && automatic && service && action);
            QVERIFY(automatic->isChecked());
            QCOMPARE(repo->text(),"RinkyTokukuru/DroidPulse");
            repo->clear();
            QTest::keyClick(repo,Qt::Key_Return);
            QVERIFY(prefs.contains("repo"));
            w.checkForUpdates();
            QVERIFY(!prefs.contains("lastCheck"));
            QVERIFY(!action->isVisible());
            repo->setText("https://example.com/team/project");
            QTest::keyClick(repo,Qt::Key_Return);
            QVERIFY(prefs.value("repo").toString().isEmpty());
            repo->setText("https://github.com/team/project.git");
            QTest::keyClick(repo,Qt::Key_Return);
            QCOMPARE(prefs.value("repo").toString(),"team/project");
            automatic->setChecked(false);
            w.checkForUpdates();
            QVERIFY(!prefs.contains("lastCheck"));
            Updates::Release newer;
            newer.version = "1.10.0";
            service->checked(newer);
            w.showPage(0);
            QVERIFY(action->isVisible());
            QCOMPARE(action->text(),"Обновить приложение");
            QVERIFY(action->toolTip().contains("1.10.0"));
            if (qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS")) {
                w.resize(1080,745);
                w.showPage(3);
                QTest::qWait(100);
                w.grab().save(QCoreApplication::applicationDirPath()+"/../updates.png");
            }
        }
        const auto recent = QDateTime::currentSecsSinceEpoch()-30;
        prefs.setValue("lastCheck",recent);
        {
            LabWindow w;
            w.show();
            auto *panel = w.findChild<UpdatesPanel *>();
            auto *automatic = panel->findChild<QCheckBox *>();
            QVERIFY(!automatic->isChecked());
            automatic->setChecked(true);
            w.checkForUpdates();
            QCOMPARE(prefs.value("lastCheck").toLongLong(),recent);
            QVERIFY(panel->actionButton()->isVisible());
            auto *service = panel->findChild<Updates::Releases *>();
            service->checked({});
            QVERIFY(!panel->actionButton()->isVisible());
            w.showPage(3);
            auto *repo = panel->findChild<QLineEdit *>("updateRepo");
            repo->clear();
            QTest::keyClick(repo,Qt::Key_Return);
            QVERIFY(prefs.value("repo").toString().isEmpty());
            QVERIFY(!prefs.contains("lastCheck"));
        }
        {
            LabWindow w;
            QVERIFY(w.findChild<QLineEdit *>("updateRepo")->text().isEmpty());
            w.checkForUpdates();
            QVERIFY(!prefs.contains("lastCheck"));
        }
        prefs.remove("");
    }
    void consent(){
        const QString root=tmp.path()+"/fresh/sdk";
        SetupDialog setup(root,Lab::AndroidMode::Light); setup.show();
        auto *picker=setup.findChild<QComboBox *>("androidMode");
        auto *packages=setup.findChild<QLabel *>("subtitle");
        auto *terms=setup.findChild<QPlainTextEdit *>("terms");
        auto *check=setup.findChild<QCheckBox *>("licenseConsent");
        auto *go=setup.findChild<QPushButton *>("primary");
        QVERIFY(terms && check && go && picker && packages);
        QCOMPARE(setup.selectedMode(),Lab::AndroidMode::Light);
        QVERIFY(packages->text().contains("AOSP"));
        QVERIFY(!packages->text().contains("Google APIs"));
        QVERIFY(terms->toPlainText().contains("Android Software Development Kit License Agreement"));
        QVERIFY(!go->isEnabled());
        check->setChecked(true); QVERIFY(go->isEnabled());
        picker->setCurrentIndex(1);
        QCOMPARE(setup.selectedMode(),Lab::AndroidMode::Compatible);
        QVERIFY(packages->text().contains("Google APIs"));
        QVERIFY(!packages->text().contains("AOSP"));
        QVERIFY(!check->isChecked() && !go->isEnabled());
        picker->setCurrentIndex(0);
        check->setChecked(false); QVERIFY(!go->isEnabled());
        if(qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS"))
            setup.grab().save(QCoreApplication::applicationDirPath()+"/../modes-setup.png");
        setup.close();
        QVERIFY(!QDir(root).exists());
    }
    void switchModes(){
        QCOMPARE(Lab::Config::read().mode,Lab::AndroidMode::Light);
        LabWindow w;
        w.show();
        auto *shortcut=w.findChild<QPushButton *>("modeShortcut");
        auto *picker=w.findChild<QComboBox *>("androidMode");
        auto *name=w.findChild<QLineEdit *>("profileName");
        QVERIFY(shortcut && picker && name);
        shortcut->click();
        QVERIFY(picker->isVisible());
        QCOMPARE(picker->currentIndex(),0);
        QCOMPARE(name->text(),QString("APK_Lab_34_AOSP"));
        picker->setCurrentIndex(1);
        QCOMPARE(Lab::Config::read().mode,Lab::AndroidMode::Compatible);
        QCOMPARE(name->text(),QString("APK_Lab_34"));
        QCOMPARE(Lab::Config::read().name,name->text());
        picker->setCurrentIndex(0);
        QCOMPARE(Lab::Config::read().name,QString("APK_Lab_34_AOSP"));
        QCOMPARE(Lab::Config::read().mode,Lab::AndroidMode::Light);
        w.close();
    }
    void profile() {
        Lab::Config cfg{tmp.path()+"/sdk",tmp.path()+"/avd","demo"};
        QVERIFY(!cfg.createProfile().isEmpty());
        for(const auto &file : QStringList{cfg.sdk+"/emulator/emulator.exe",cfg.sdk+"/platform-tools/adb.exe",cfg.imageDir()+"/system.img"}){
            QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()));
            QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly));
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
    void basic(){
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
        w.openApk("missing.apk");
        w.close();
    }
    void openDemo(){
        const auto path=QCoreApplication::applicationDirPath()+"/../fixture/demo.apk";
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
        if(qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS")){
            w.resize(1250,800);
            for(int i=0;i<4;i++){
                w.showPage(i); QTest::qWait(70);
                w.grab().save(QCoreApplication::applicationDirPath()+"/../modes-tab"+QString::number(i)+".png");
            }
        }
        w.close();
    }
    void emulator(){
        const QString serial=qEnvironmentVariable("APKLAB_TEST_EMULATOR");
        if(serial.isEmpty()) QSKIP("Set APKLAB_TEST_EMULATOR to run the optional Android test.");
        QVERIFY(QRegularExpression("^emulator-[0-9]+$").match(serial).hasMatch());
        const auto sdk=qEnvironmentVariable("ANDROID_HOME");
        const auto path=QCoreApplication::applicationDirPath()+"/../fixture/demo.apk";
        QVERIFY(QFileInfo::exists(path));
        auto adb=[&](QStringList args) {
            QProcess p;
            p.start(sdk+"/platform-tools/adb.exe",QStringList{"-s",serial}+args);
            if(!p.waitForFinished(15000) || p.exitCode()!=0) return QString();
            return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        };
        QCOMPARE(adb({"shell","getprop","sys.boot_completed"}),QString("1"));
        const auto avd=adb({"emu","avd","name"}).section('\n',0,0).trimmed();
        const bool light=avd=="APK_Lab_34_AOSP";
        QVERIFY(light || avd=="APK_Lab_34");
        const auto packages=adb({"shell","pm","list","packages"}).split(QRegularExpression("[\\r\\n]+"),Qt::SkipEmptyParts);
        QVERIFY(packages.contains("package:com.android.settings"));
        QCOMPARE(packages.contains("package:com.google.android.gms"),!light);
        QCOMPARE(packages.contains("package:com.google.android.gsf"),!light);
        auto cfg=Lab::Config::read();
        cfg.setMode(light?Lab::AndroidMode::Compatible:Lab::AndroidMode::Light);
        cfg.save();
        LabWindow w;
        w.resize(1320,850); w.show();
        auto *ctrl=w.findChild<AndroidController *>();
        auto *store=w.findChild<SessionStore *>();
        auto *panel=w.findChild<LogPanel *>();
        auto *devices=w.findChild<QComboBox *>("devices");
        auto btn=[&](QString title){
            for(auto *b:w.findChildren<QPushButton *>())
                if(b->text()==title || b->toolTip()==title) return b;
            return static_cast<QPushButton *>(nullptr);
        };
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
        auto *picker=w.findChild<QComboBox *>("androidMode");
        QVERIFY(picker);
        QTRY_VERIFY_WITH_TIMEOUT(devices->findData(serial)>0,15000);
        QCOMPARE(ctrl->deviceAvd(serial),avd);
        QVERIFY(devices->currentData().toString()!=serial);
        picker->setCurrentIndex(light?0:1);
        QTRY_COMPARE_WITH_TIMEOUT(devices->currentData().toString(),serial,15000);
        w.openApk(path);
        QTRY_VERIFY_WITH_TIMEOUT(devices->findData(serial)>0,15000);
        devices->setCurrentIndex(devices->findData(serial));
        auto *run=btn("Установить и запустить");
        QVERIFY(run);
        QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled(),15000);
        run->click();
        QVERIFY(!picker->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(lines.join('\n').contains("fixture started"),45000);
        QTRY_VERIFY_WITH_TIMEOUT(sample.contains("ram"),25000);
        qInfo()<<"Measurements"<<sample;
        QVERIFY(!sample.value("pids").toStringList().isEmpty());
        QVERIFY(sample.value("activity").toString().contains("MainActivity"));
        QVERIFY(sample.contains("cpu"));
        const auto first=sample.value("pids").toStringList();
        auto *shot=btn("Сохранить снимок в сеансе"); QVERIFY(shot);
        shot->click();
        QTRY_VERIFY_WITH_TIMEOUT(!captures.isEmpty(),15000);
        QVERIFY(captures.first()[1].toBool());
        QVERIFY(QFileInfo::exists(captures.first()[0].toString()));
        auto tap=[&](const QString &title){
            adb({"shell","uiautomator","dump","/data/local/tmp/lab-view.xml"});
            auto tree=adb({"shell","cat","/data/local/tmp/lab-view.xml"});
            auto re=QRegularExpression("text=\""+title+"\"[^>]+bounds=\"\\[(\\d+),(\\d+)\\]\\[(\\d+),(\\d+)\\]",QRegularExpression::CaseInsensitiveOption);
            auto match=re.match(tree);
            if(!match.hasMatch()) { qWarning()<<tree.left(3000); return false; }
            auto x=(match.captured(1).toInt()+match.captured(3).toInt())/2;
            auto y=(match.captured(2).toInt()+match.captured(4).toInt())/2;
            adb({"shell","input","tap",QString::number(x),QString::number(y)});
            return true;
        };
        QVERIFY(tap("Проверка клавиатуры"));
        adb({"shell","input","text","hello"});
        adb({"shell","uiautomator","dump","/data/local/tmp/lab-view.xml"});
        QVERIFY(adb({"shell","cat","/data/local/tmp/lab-view.xml"}).contains("text=\"hello\""));
        if(adb({"shell","dumpsys","input_method"}).contains("mInputShown=true"))
            adb({"shell","input","keyevent","KEYCODE_BACK"});
        QVERIFY(tap("Запись в журнал"));
        QTRY_VERIFY_WITH_TIMEOUT(lines.join('\n').contains("Manual event"),10000);
        auto *flag=btn("Отметить проблему"); QVERIFY(flag);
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
        auto *restart=btn("Перезапустить приложение"); QVERIFY(restart);
        restart->click();
        QTRY_VERIFY_WITH_TIMEOUT(sample.value("pids").toStringList()!=first,30000);
        w.grab().save(QCoreApplication::applicationDirPath()+(light?"/../modes-aosp.png":"/../modes-google.png"));
        auto *rotate=btn("Альбомная ориентация или автоповорот"); QVERIFY(rotate); rotate->click();
        QTRY_COMPARE_WITH_TIMEOUT(adb({"shell","wm","user-rotation"}),QString("lock 1"),6000);
        rotate->click();
        QTRY_VERIFY_WITH_TIMEOUT(adb({"shell","wm","user-rotation"}).startsWith("free"),6000);
        auto *stop=btn("Остановить приложение, оставив журнал открытым"); QVERIFY(stop);
        stop->click();
        QTRY_VERIFY_WITH_TIMEOUT(adb({"shell","pidof","dev.apklab.fixture"}).isEmpty(),10000);
        auto *finish=btn("Завершить сеанс"); QVERIFY(finish); finish->click();
        QTRY_VERIFY_WITH_TIMEOUT(!sessions.isEmpty()&&!sessions.last().first().toList().isEmpty()
               &&sessions.last().first().toList().first().toMap().value("end").toLongLong()>0,10000);
        store->loadSession(sessions.last().first().toList().first().toMap().value("id").toString());
        QTRY_VERIFY_WITH_TIMEOUT(!saved.isEmpty(),15000);
        QCOMPARE(saved.first()[3].toList().size(),2);
        QCOMPARE(saved.first()[3].toList().last().toMap().value("note").toString(),QString("Контрольная отметка"));
        QVERIFY(!saved.first()[2].toList().isEmpty());
        bool crash=false,recordedProfile=false;
        for(auto v:saved.first()[1].toList()){
            const auto m=v.toMap();
            if (m.value("text").toString().contains("Lab demo crash") && m.value("app").toBool()) crash=true;
            if (m.value("text").toString().contains(avd) &&
                m.value("text").toString().contains(light?"Облегчённый":"Совместимый")) recordedProfile=true;
        }
        QVERIFY(crash);
        QVERIFY(recordedProfile);
        if(qEnvironmentVariable("APKLAB_TEST_VIEWS")=="1"){
            w.showPage(2);
            auto *table=w.findChild<QTableWidget *>("sessions");
            auto *review=btn("Просмотреть");
            QVERIFY(table && review);
            QTRY_VERIFY(table->rowCount()>0);
            table->selectRow(0);
            review->click();
            auto marks=[&]()->QTabWidget *{
                for(auto *tabs:w.findChildren<QTabWidget *>())
                    if(tabs->count()==3 && tabs->tabText(2)=="Отметки") return tabs;
                return nullptr;
            };
            QTRY_VERIFY_WITH_TIMEOUT(marks(),10000);
            auto *tabs=marks();
            tabs->setCurrentIndex(2);
            auto *list=tabs->currentWidget()->findChild<QListWidget *>();
            auto *context=tabs->currentWidget()->findChild<QPlainTextEdit *>();
            QVERIFY(list && context && list->count()==2);
            list->setCurrentRow(1);
            QVERIFY(context->toPlainText().contains("Контрольная отметка"));
            QTest::qWait(100);
            if(context->find("Manual event")) context->centerCursor();
            QVERIFY(tabs->window()->grab().save(QCoreApplication::applicationDirPath()+"/../mark.png"));
        }
        const auto report=tmp.filePath("session.zip");
        store->exportSession(saved.first().at(0).toString(),report);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(report).size()>10000,15000);
        qInfo()<<"Logs"<<saved.first()[1].toList().size()<<"Metrics"<<saved.first()[2].toList().size()<<"Issues"<<issues.size();
        w.close();
    }
};
QTEST_MAIN(DesktopTest)
#include "desktop_test.moc"
