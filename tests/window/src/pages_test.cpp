#include "window/inc/pages_test.hpp"
#include "window/inc/window_fixture.hpp"
#include "window/inc/window.hpp"
#include "window/inc/library_page.hpp"
#include "window/inc/history_page.hpp"
#include "window/inc/apk_details.hpp"
#include "window/inc/screenshot_dialog.hpp"
#include "window/inc/session_review.hpp"
#include "diagnostics/inc/log_model.hpp"
#include "window/inc/overview_page.hpp"
#include "window/inc/environment_page.hpp"
#include "window/inc/settings_page.hpp"
#include "core/inc/localization.hpp"
#include "core/inc/formatting.hpp"
#include "history/inc/session_store.hpp"
#include "setup/inc/setup.hpp"
#include "updates/inc/update_button.hpp"
#include "profiles/inc/profile_manager.hpp"

#include <QStatusBar>
#include <QTimer>

#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPromise>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QTableWidget>
#include <QTabWidget>

void PagesTest::initTestCase()
{
    initWindowTest(tmp);
    QSettings prefs(tmp.filePath("settings.ini"),QSettings::IniFormat);
    prefs.setValue("sdk",tmp.filePath("sdk"));
}

void PagesTest::bundledResources()
{
    QFile theme(":/styles/theme.qss");
    QVERIFY(theme.open(QIODevice::ReadOnly));
    QVERIFY(theme.size() > 0);
    QCOMPARE(qApp->styleSheet(), QString::fromUtf8(theme.readAll()));
    QVERIFY(!UiLab::brand().isNull());
    for (const auto &name : {"home", "library", "history", "settings", "phone",
                             "chevron-down", "chevron-up", "chevron-down-dark", "chevron-up-dark",
                             "refresh", "open", "package", "play", "stop", "rotate",
                             "mark", "menu", "save", "list", "camera", "link"}) {
        // At native size, a 1.75 px stroke may contain only antialiased pixels.
        const auto pixmap = UiLab::icon(name, "#bf4023").pixmap(48, 48);
        QVERIFY2(!pixmap.isNull(), name);
        const auto image = pixmap.toImage();
        bool tinted = false;
        for (int y = 0; y < image.height() && !tinted; ++y)
            for (int x = 0; x < image.width() && !tinted; ++x)
                tinted = image.pixelColor(x, y) == QColor("#bf4023");
        QVERIFY2(tinted, name);
    }
}

void PagesTest::updates()
{
    QSettings prefs(tmp.filePath("settings.ini"),QSettings::IniFormat);
    const auto now=QDateTime::currentSecsSinceEpoch()-30;
    prefs.beginGroup("updates");
    prefs.setValue("repo","example/other");
    prefs.setValue("available","99.1.1");
    prefs.setValue("lastCheck",now);
    prefs.sync();
    {
        LabWindow w;
        w.show();
        auto *action=w.findChild<UpdateButton *>();
        QVERIFY(action && !action->isVisible());
        QVERIFY(!w.findChild<QLineEdit *>("updateRepo"));
        QVERIFY(!w.findChild<SettingsPage *>()->findChild<UpdateButton *>());
    }
    const QString key="RinkyTokukuru/DroidPulse/";
    prefs.setValue(key+"lastCheck",now);
    prefs.setValue(key+"available","99.0.0");
    prefs.sync();
    {
        LabWindow w;
        w.show();
        auto *action=w.statusBar()->findChild<UpdateButton *>();
        QVERIFY(action && action->isVisible());
        QCOMPARE(action->text(),"Обновить приложение");
        QVERIFY(action->toolTip().isEmpty());
        QVERIFY(action->accessibleDescription().contains("99.0.0"));
        QVERIFY(action->accessibleDescription().contains("RinkyTokukuru/DroidPulse"));
        w.checkForUpdates();
        QVERIFY(action->isEnabled() && !action->installing());
        QCOMPARE(prefs.value(key+"lastCheck").toLongLong(),now);
        w.showPage(3);
        QVERIFY(action->isVisible());
        if (qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS")) {
            QTest::qWait(100);
            QVERIFY(w.grab().save(testViewPath("update-button.png")));
        }
    }
    prefs.setValue(key+"available",qApp->applicationVersion());
    prefs.sync();
    {
        LabWindow w;
        w.show();
        auto *action=w.statusBar()->findChild<UpdateButton *>();
        QVERIFY(action && !action->isVisible());
        w.checkForUpdates();
        QVERIFY(!action->isVisible());
        QCOMPARE(prefs.value(key+"lastCheck").toLongLong(),now);
    }
    prefs.remove("");
}

void PagesTest::consent()
{
    const QString root=tmp.path()+"/fresh/sdk";
    for (const auto &image:Lab::ImageCatalog::all()) {
        SetupDialog setup(root,image.id);
        setup.show();
        auto *platform=setup.findChild<QLabel *>("platform");
        auto *packages=setup.findChild<QLabel *>("subtitle");
        auto *hint=setup.findChild<QLabel *>("hint");
        auto *terms=setup.findChild<QPlainTextEdit *>("terms");
        auto *check=setup.findChild<QCheckBox *>("licenseConsent");
        auto *go=setup.findChild<QPushButton *>("primary");
        QVERIFY(terms && check && go && platform && packages && hint);
        QCOMPARE(hint->property("styleRole").toString(),"caption");
        QCOMPARE(setup.findChildren<QLabel *>("caption").size(),1);
        QVERIFY(!setup.findChild<QComboBox *>("androidMode"));
        QCOMPARE(platform->text(),image.label());
        QVERIFY(packages->text().contains(image.label()));
        QVERIFY(terms->toPlainText().contains("Android Software Development Kit License Agreement"));
        QVERIFY(!check->isChecked() && !go->isEnabled());
        check->setChecked(true); QVERIFY(go->isEnabled());
        check->setChecked(false); QVERIFY(!go->isEnabled());
        if (image.id=="system-images;android-35;default;x86_64" && qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS"))
            QVERIFY(setup.grab().save(testViewPath("setup.png")));
        setup.close();
        QVERIFY(!QDir(root).exists());
    }
    SetupDialog invalid(root,Lab::ImageCatalog::all().first().target());
    invalid.findChild<QCheckBox *>("licenseConsent")->setChecked(true);
    QVERIFY(!invalid.findChild<QPushButton *>("primary")->isEnabled());
    QVERIFY(!QDir(root).exists());
}

void PagesTest::profilePaths()
{
    QSettings prefs(tmp.filePath("settings.ini"),QSettings::IniFormat);
    prefs.setValue("mode","light");
    prefs.setValue("lightName","LegacyAOSP");
    prefs.setValue("name","LegacyGoogle");
    prefs.setValue("avd",QDir::toNativeSeparators(tmp.filePath("legacy-avd")));
    prefs.sync();
    Lab::Profile kit;
    {
        Lab::ProfileManager manager(Lab::Config::read());
        kit=manager.find("standard");
        kit.id="custom";
        kit.uuid.clear();
        kit.avd="QA35";
        kit.imageId="system-images;android-35;google_apis;x86_64";
        kit.title="Example QA";
        kit.applyDefaults(manager.config());
        QCOMPARE(manager.save(kit),QString());
        QCOMPARE(manager.setDefault(kit.uuid),QString());
    }
    LabWindow w;
    w.show();
    auto *page=w.findChild<SettingsPage *>();
    auto *launch=w.findChild<QComboBox *>("launchProfile");
    auto *manager=w.findChild<Lab::ProfileManager *>();
    auto *title=w.findChild<QLabel *>("railTitle");
    auto *sdk=w.findChild<QLineEdit *>("sdkPath");
    auto *avd=w.findChild<QLineEdit *>("avdPath");
    auto *images=w.findChild<QPushButton *>("imagesBtn");
    auto *install=w.findChild<QPushButton *>("setupBtn");
    auto *apply=w.findChild<QPushButton *>("applyBtn");
    auto *imageState=w.findChild<QLabel *>("imageState");
    QVERIFY(page && launch && manager && title && sdk && avd && images && install && apply && imageState);
    QVERIFY(!w.findChild<QPushButton *>("modeShortcut"));
    QVERIFY(!w.findChild<QComboBox *>("androidMode"));
    QVERIFY(!w.findChild<QLineEdit *>("profileName"));
    QCOMPARE(launch->currentData().toString(),kit.uuid);
    QCOMPARE(title->text(),kit.image().name);
    QCOMPARE(w.findChild<QLabel *>("imageTitle")->text(),kit.image().label());
    QVERIFY(launch->toolTip().isEmpty());
    QVERIFY(!launch->currentData(Qt::ToolTipRole).isValid());
    QVERIFY(launch->currentData(Qt::AccessibleDescriptionRole).toString().contains(kit.image().label()));
    const auto checkDialog=[&](auto open) {
        bool shown=false;
        QObject guard;
        QTimer::singleShot(0,&guard,[&]{
            auto *dialog=QApplication::activeModalWidget();
            QVERIFY(dialog);
            const auto close=qScopeGuard([dialog]{dialog->close();});
            auto *target=dialog->findChild<QLabel *>("platform");
            QVERIFY(target && target->text().contains("API 35") && target->text().contains("Google APIs"));
            QVERIFY(!dialog->findChild<QComboBox *>("androidMode"));
            QVERIFY(!dialog->findChild<QPushButton *>("primary")->isEnabled());
            shown=true;
        });
        open();
        QVERIFY(shown);
        QVERIFY(!QDir(SetupDialog::managedSdk()).exists());
        QVERIFY(!prefs.contains("android/acceptedUtc"));
    };
    checkDialog([&]{w.firstLaunch();});
    w.showPage(3);
    QVERIFY(images->isVisible() && images->isEnabled() && install->isVisible());
    QVERIFY(!page->dirty() && !apply->isEnabled());
    page->setLocked(true);
    QVERIFY(!images->isEnabled() && !install->isEnabled());
    page->setLocked(false);
    sdk->setText(tmp.filePath("other-sdk"));
    avd->setText(tmp.filePath("other-avd"));
    QVERIFY(page->dirty() && apply->isEnabled() && !images->isEnabled() && !install->isEnabled());
    launch->setCurrentIndex(launch->findData("minimal"));
    QCOMPARE(w.findChild<QLabel *>("imageTitle")->text(),manager->find("minimal").image().label());
    QCOMPARE(sdk->text(),tmp.filePath("other-sdk"));
    QCOMPARE(avd->text(),tmp.filePath("other-avd"));
    launch->setCurrentIndex(launch->findData(kit.uuid));
    apply->click();
    QVERIFY(!page->dirty());
    const auto persisted=Lab::Config::read();
    QCOMPARE(persisted.sdk,tmp.filePath("other-sdk"));
    QCOMPARE(persisted.avd,tmp.filePath("other-avd"));
    QCOMPARE(persisted.name,"LegacyAOSP");
    QCOMPARE(persisted.compatibleName,"LegacyGoogle");
    QCOMPARE(launch->currentData().toString(),kit.uuid);
    QVERIFY(imageState->toolTip().isEmpty());
    QCOMPARE(imageState->accessibleDescription(),kit.image().label());
    checkDialog([&]{install->click();});
    // При переименовании AVD «Текущий» сохраняет старую цель даже после смены путей.
    kit.avd="Replacement35";
    QCOMPARE(manager->save(kit),QString());
    QCOMPARE(launch->currentData().toString(),"current");
    avd->setText(tmp.filePath("third-avd"));
    apply->click();
    QCOMPARE(launch->currentData().toString(),"current");
    QVERIFY(imageState->toolTip().isEmpty());
    QCOMPARE(imageState->accessibleDescription(),kit.image().label());
    QVERIFY(!launch->currentData(Qt::ToolTipRole).isValid());
    QVERIFY(launch->currentData(Qt::AccessibleDescriptionRole).toString().contains("QA35"));
    QCOMPARE(manager->remove(kit.uuid),QString());
}

void PagesTest::invalidLaunchProfile()
{
    const auto previous=qgetenv("APKLAB_DATA");
    const auto restore=qScopeGuard([previous]{qputenv("APKLAB_DATA",previous);});
    for (const bool damaged:{false,true}) {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(qputenv("APKLAB_DATA",root.path().toUtf8()));
        QSettings prefs(root.filePath("settings.ini"),QSettings::IniFormat);
        prefs.setValue("sdk",root.filePath("sdk"));
        prefs.sync();
        // У профиля и шаблона «Минимальный» один AVD, но разные пакеты API 34.
        const QByteArray json=damaged?"{":R"({
            "version":4,"defaultId":"5ac98357-5345-4efe-a203-15563f51afbf",
            "profiles":[{"uuid":"5ac98357-5345-4efe-a203-15563f51afbf","title":"QA",
            "avd":"APK_Lab_34_AOSP","imageId":"system-images;android-34;google_apis;x86_64",
            "options":{},"ramMiB":0,"cores":0,"width":720,"height":1280,"dpi":0,
            "coldBoot":false,"isolated":false,"logLevels":63}]})";
        QFile file(root.filePath("profiles.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(json),json.size());
        file.close();
        LabWindow w;
        auto *manager=w.findChild<Lab::ProfileManager *>();
        auto *launch=w.findChild<QComboBox *>("launchProfile");
        auto *start=w.findChild<QPushButton *>("light");
        auto *setup=w.findChild<QPushButton *>("setupBtn");
        auto *status=w.statusBar()->findChild<QLabel *>();
        QVERIFY(manager && launch && start && setup && status);
        const auto id=manager->defaultId();
        QCOMPARE(launch->currentData().toString(),id);
        QCOMPARE(!manager->error().isEmpty(),damaged);
        const auto error=damaged?manager->error():manager->validate(manager->find(id));
        QVERIFY(!error.isEmpty());
        const auto check=[&](auto attempt,bool expectSetup=false) {
            QObject guard;
            bool opened=false;
            QTimer::singleShot(0,&guard,[&]{
                if (auto *dialog=QApplication::activeModalWidget()) {
                    opened=true;
                    dialog->close();
                }
            });
            status->clear();
            attempt();
            QCOMPARE(opened,expectSetup);
            if (!expectSetup) QCOMPARE(status->text(),error.simplified());
        };
        check([&]{w.firstLaunch();});
        QVERIFY(!prefs.contains("android/setupOffered"));
        check([&]{start->click();});
        check([&]{setup->click();});
        if (!damaged) {
            launch->setCurrentIndex(launch->findData("standard"));
            QCOMPARE(launch->currentData().toString(),"standard");
            check([&]{launch->setCurrentIndex(launch->findData(id));});
            QCOMPARE(launch->currentData().toString(),"standard");
            // Снимку разрешено восстановить режим изоляции, но не сменить пакет того же AVD.
            auto *environment=w.findChild<EnvironmentPage *>();
            auto *resume=w.findChild<QPushButton *>("startProfile");
            QVERIFY(environment && resume);
            const auto standard=manager->find("standard");
            QVariantMap snapshot{{"avd",standard.avd},{"imageId",Lab::ImageCatalog::aosp34Id()},
                                 {"profileSettings",QVariantMap{{"isolated",true}}}};
            environment->restore(snapshot);
            check([&]{resume->click();});
            QCOMPARE(launch->currentData().toString(),"standard");
            snapshot["imageId"]=standard.imageId;
            environment->restore(snapshot);
            check([&]{resume->click();},true);
            QCOMPARE(launch->currentData().toString(),"history");
        }
        QVERIFY(!QDir(root.filePath("avd")).exists());
        QVERIFY(!QDir(root.filePath("sdk")).exists());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(),json);
    }
}

void PagesTest::librarySelection()
{
    LibraryPage page;
    auto *view=page.findChild<QPushButton *>("view");
    auto *files=page.findChild<QTableWidget *>("library");
    auto *empty=page.findChild<QLabel *>("emptyHint");
    QVERIFY(view && files && empty);
    page.show();
    QVERIFY(empty->isVisible() && files->viewport()->isAncestorOf(empty));
    QCOMPARE(empty->text(),"Библиотека пока пуста.");
    QVERIFY(!view->isEnabled());
    QCOMPARE(files->horizontalHeader()->defaultAlignment(),Qt::AlignLeft|Qt::AlignVCenter);
    QCOMPARE(files->columnCount(),4);
    QVERIFY(!page.findChild<QPushButton *>("save"));
    QSignalSpy opened(&page,&LibraryPage::apkRequested);
    view->click();
    QVERIFY(opened.isEmpty());
    const QVariantMap first{{"label","Example"},{"path","first.apk"},{"package","org.first"}};
    const QVariantMap second{{"label","Example"},{"path","dir/second.apk"},{"package","org.second"}};
    page.setItems({first,second});
    QVERIFY(view->isEnabled() && empty->isHidden());
    view->click();
    QCOMPARE(opened.size(),1);
    QCOMPARE(opened.takeFirst().first().toString(),"first.apk");
    files->selectRow(1);
    page.setItems({QVariantMap{{"path","new.apk"}},first,second});
    QCOMPARE(files->currentRow(),2);
    QCOMPARE(files->item(2,2)->text(),"org.second");
    QCOMPARE(files->item(2,3)->text(),QDir::toNativeSeparators("dir/second.apk"));
    for (const QString &code : {QStringLiteral("en"),QStringLiteral("ru")}) {
        QVERIFY(Lab::setLanguage(code));
        QTRY_COMPARE(files->horizontalHeaderItem(3)->text(),code=="en"?"APK path":"Путь к APK");
        QCOMPARE(view->text(),code=="en"?"Open file":"Открыть файл");
        QCOMPARE(empty->text(),code=="en"?"Your library is empty.":"Библиотека пока пуста.");
        QCOMPARE(files->currentRow(),2);
        emit files->cellDoubleClicked(2,1);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst().first().toString(),"dir/second.apk");
    }
    page.setItems({});
    QVERIFY(empty->isVisible() && !view->isEnabled());
    view->click();
    QVERIFY(opened.isEmpty());
}

namespace {
QMenu *requestMenu(QWidget *target,const QPoint &pos,QContextMenuEvent::Reason reason=QContextMenuEvent::Mouse)
{
    QContextMenuEvent event(reason,pos,target->mapToGlobal(pos));
    QApplication::sendEvent(target,&event);
    return qobject_cast<QMenu *>(QApplication::activePopupWidget());
}

void chooseAction(QMenu *menu,int index)
{
    QVERIFY(menu && menu->actions().size()>index);
    menu->setActiveAction(menu->actions().at(index));
    QTest::keyClick(menu,Qt::Key_Return);
}
}

void PagesTest::libraryContextMenu()
{
    LibraryPage page;
    page.show();
    auto *files=page.findChild<QTableWidget *>("library");
    QVERIFY(files);
    QSignalSpy opened(&page,&LibraryPage::apkRequested);
    QSignalSpy revealed(&page,&LibraryPage::revealRequested);
    QSignalSpy removed(&page,&LibraryPage::removeRequested);
    const auto path=tmp.filePath("Пример, два & три.apk");
    const QVariantMap first{{"label","Example"},{"path","first.apk"}};
    const QVariantMap second{{"label","Example"},{"path",path}};
    page.setItems({first,second});
    QCOMPARE(files->currentRow(),0);
    auto *view=files->viewport();
    QVERIFY(!requestMenu(view,view->rect().bottomRight()));
    const auto position=files->visualItemRect(files->item(1,2)).center();
    auto *menu=requestMenu(view,position);
    QVERIFY(menu && menu->actions().size()>=3);
    QCOMPARE(files->currentRow(),1);
    QCOMPARE(menu->actions().at(0)->text(),"Открыть APK");
    QCOMPARE(menu->actions().at(1)->text(),"Показать в Проводнике");
    QCOMPARE(menu->actions().at(2)->text(),"Удалить из библиотеки");
    files->selectRow(0);
    chooseAction(menu,0);
    QCOMPARE(opened.size(),1);
    QCOMPARE(opened.takeFirst().first().toString(),path);
    QVERIFY(removed.isEmpty() && revealed.isEmpty());

    QVERIFY(Lab::setLanguage("en"));
    QTRY_COMPARE(files->horizontalHeaderItem(3)->text(),"APK path");
    files->selectRow(1);
    menu=requestMenu(files,QPoint(1,1),QContextMenuEvent::Keyboard);
    QVERIFY(menu && menu->actions().size()>=3);
    QCOMPARE(menu->actions().at(0)->text(),"Open APK");
    QCOMPARE(menu->actions().at(1)->text(),"Show in File Explorer");
    QCOMPARE(menu->actions().at(2)->text(),"Remove from library");
    chooseAction(menu,1);
    QCOMPARE(revealed.size(),1);
    QCOMPARE(revealed.takeFirst().first().toString(),path);
    QVERIFY(Lab::setLanguage("ru"));
    QTRY_COMPARE(files->horizontalHeaderItem(3)->text(),"Путь к APK");

    files->clearSelection();
    QVERIFY(!requestMenu(files,position,QContextMenuEvent::Keyboard));
    menu=requestMenu(view,position);
    page.setItems({first});
    chooseAction(menu,2);
    QCOMPARE(removed.size(),1);
    QCOMPARE(removed.takeFirst().first().toString(),path);
    QVERIFY(opened.isEmpty() && revealed.isEmpty());
    page.setItems({});
    QVERIFY(!requestMenu(view,position));
}

void PagesTest::libraryRemoval()
{
    QTemporaryDir root(tmp.filePath("library-XXXXXX"));
    QVERIFY(root.isValid());
    const auto previous=qgetenv("APKLAB_DATA");
    const auto restore=qScopeGuard([previous]{qputenv("APKLAB_DATA",previous);});
    QVERIFY(qputenv("APKLAB_DATA",root.path().toUtf8()));
    QSettings prefs(root.filePath("settings.ini"),QSettings::IniFormat);
    prefs.setValue("sdk",root.filePath("sdk"));
    prefs.sync();
    QFile apk(root.filePath("Копия & 1.apk"));
    QVERIFY(apk.open(QIODevice::WriteOnly));
    QCOMPARE(apk.write("sample"),6);
    apk.close();
    const auto missing=root.filePath("Пропавший файл.apk");
    const QVariantMap info{{"package","dev.example"},{"label","Example"},{"version","1"}};

    LabWindow window;
    window.show();
    window.showPage(1);
    auto *store=window.findChild<SessionStore *>();
    auto *page=window.findChild<LibraryPage *>();
    auto *overview=window.findChild<OverviewPage *>();
    auto *status=window.statusBar()->findChild<QLabel *>();
    QVERIFY(store && page && overview && status);
    auto *files=page->findChild<QTableWidget *>("library");
    auto *view=page->findChild<QPushButton *>("view");
    auto *empty=page->findChild<QLabel *>("emptyHint");
    QVERIFY(files && view && empty);
    store->saveApk(apk.fileName(),info);
    store->saveApk(missing,info);
    QTRY_COMPARE(files->rowCount(),2);
    QTRY_COMPARE(overview->findChildren<QPushButton *>("recent").size(),2);
    QCOMPARE(files->item(0,3)->text(),QDir::toNativeSeparators(missing));
    const auto rowMenu=[files]{
        return requestMenu(files->viewport(),files->visualItemRect(files->item(0,0)).center());
    };
    chooseAction(rowMenu(),1);
    QCOMPARE(status->text(),LabWindow::tr("Не найден файл APK. %1").arg(QDir::toNativeSeparators(missing)));
    chooseAction(rowMenu(),2);
    QTRY_COMPARE(files->rowCount(),1);
    QCOMPARE(files->item(0,3)->text(),QDir::toNativeSeparators(apk.fileName()));
    QTRY_COMPARE(overview->findChildren<QPushButton *>("recent").size(),1);
    auto *recent=overview->findChild<QPushButton *>("recent");
    QVERIFY(recent && recent->toolTip().isEmpty());
    QCOMPARE(recent->accessibleDescription(),QDir::toNativeSeparators(apk.fileName()));
    chooseAction(rowMenu(),2);
    QTRY_COMPARE(files->rowCount(),0);
    QVERIFY(empty->isVisible() && !view->isEnabled());
    QTRY_VERIFY(overview->findChildren<QPushButton *>("recent").isEmpty());
    QVERIFY(apk.open(QIODevice::ReadOnly));
    QCOMPARE(apk.readAll(),"sample");
}

void PagesTest::historySelection()
{
    HistoryPage page;
    auto *view=page.findChild<QPushButton *>("view");
    auto *save=page.findChild<QPushButton *>("save");
    auto *rows=page.findChild<QTableWidget *>("sessions");
    auto *empty=page.findChild<QLabel *>("emptyHint");
    QVERIFY(view && save && rows && empty);
    page.show();
    QVERIFY(empty->isVisible() && rows->viewport()->isAncestorOf(empty));
    QCOMPARE(empty->text(),"Сеансов пока нет.");
    QVERIFY(!view->isEnabled() && !save->isEnabled());
    QCOMPARE(rows->horizontalHeader()->defaultAlignment(),Qt::AlignLeft|Qt::AlignVCenter);
    QCOMPARE(rows->columnCount(),5);
    QSignalSpy reviewed(&page,&HistoryPage::reviewRequested);
    QSignalSpy exported(&page,&HistoryPage::exportRequested);
    view->click();
    save->click();
    QVERIFY(reviewed.isEmpty() && exported.isEmpty());
    const auto now=QDateTime::currentMSecsSinceEpoch();
    const QVariantMap past{{"id","past"},{"start",now-62000},{"end",now},{"version","1.1"}};
    const QVariantMap active{{"id","active"},{"start",now},{"device","test-device"}};
    const QVariantMap interrupted{{"id","interrupted"},{"start",now-1000}};
    page.setItems({past,active},"active");
    QVERIFY(view->isEnabled() && save->isEnabled() && empty->isHidden());
    view->click();
    QCOMPARE(reviewed.size(),1);
    QCOMPARE(reviewed.takeFirst().first().toString(),"past");
    rows->selectRow(1);
    page.setItems({past,interrupted,active},"active");
    QCOMPARE(rows->item(0,1)->text(),"1.1");
    QCOMPARE(rows->item(2,1)->text(),"—");
    QCOMPARE(rows->item(2,2)->text(),"test-device");
    for (const QString &code : {QStringLiteral("en"),QStringLiteral("ru")}) {
        const bool en=code=="en";
        QVERIFY(Lab::setLanguage(code));
        QTRY_COMPARE(rows->horizontalHeaderItem(4)->text(),en?"Duration":"Длительность");
        QCOMPARE(empty->text(),en?"No sessions yet.":"Сеансов пока нет.");
        QCOMPARE(rows->currentRow(),2);
        QCOMPARE(rows->item(0,4)->text(),en?"1 min 2 s":"1 мин 2 с");
        QCOMPARE(rows->item(1,4)->text(),en?"Interrupted":"Прерван");
        QCOMPARE(rows->item(2,4)->text(),en?"Recording":"Идёт запись");
        QVERIFY(rows->item(2,4)->toolTip().isEmpty());
        QCOMPARE(rows->item(2,3)->text(),Lab::clockText(now));
        emit rows->cellDoubleClicked(2,3);
        save->click();
        QCOMPARE(reviewed.size(),1);
        QCOMPARE(exported.size(),1);
        QCOMPARE(reviewed.takeFirst().first().toString(),"active");
        QCOMPARE(exported.takeFirst().first().toString(),"active");
    }
    page.setItems({past});
    QCOMPARE(rows->currentRow(),0);
    rows->clearSelection();
    QVERIFY(!view->isEnabled() && !save->isEnabled());
    save->click();
    QVERIFY(exported.isEmpty());
    page.setItems({});
    QVERIFY(empty->isVisible());
}

void PagesTest::deviceSelection()
{
    OverviewPage page;
    auto *devices=page.findChild<QComboBox *>("devices");
    QVERIFY(devices);
    QSignalSpy selected(&page,&OverviewPage::deviceSelected);
    page.setDevices({{"first","APK_Lab_34_AOSP"},{"second","APK_Lab_34"}},"first");
    QCOMPARE(devices->currentData().toString(),"first");
    QVERIFY(devices->currentText().contains("APK_Lab_34_AOSP"));
    QVERIFY(!devices->currentData(Qt::ToolTipRole).isValid());
    QVERIFY(selected.isEmpty());
    page.activateDevice("second");
    QCOMPARE(selected.size(),1);
    QCOMPARE(selected.first().first().toString(),"second");
    page.setDevices({},"second");
    QCOMPARE(devices->currentIndex(),0);
    QVERIFY(devices->currentData().toString().isEmpty());
    QCOMPARE(selected.size(),1);
    auto cfg=Lab::Config::read();
    cfg.imageId="system-images;android-31;default;x86_64";
    cfg.name="Demo12";
    QVariantMap apk{{"package","dev.mine"},{"minSdk",33},{"abi","arm64-v8a"}};
    auto *title=page.findChild<QLabel *>("railTitle");
    OverviewPage::State state{};
    page.refresh(cfg,apk,state);
    QLabel *compat=nullptr;
    for (auto *label:page.findChildren<QLabel *>())
        if (label->property("tone").toString()=="incompatible") compat=label;
    auto *run=page.findChild<QPushButton *>("runBtn");
    auto *browse=page.findChild<QPushButton *>("browseBtn");
    auto *start=page.findChild<QPushButton *>("light");
    auto *cold=page.findChild<QPushButton *>("subtle");
    auto *warning=page.findChild<QLabel *>("helpText");
    auto *image=page.findChild<QLabel *>("deviceImage");
    QVERIFY(compat && title && run && browse && start && cold && warning && image);
    const auto primary=[](QPushButton *button){return button->property("styleRole").toString()=="primary";};
    QVERIFY(primary(start) && !primary(run) && !primary(browse));
    QCOMPARE(title->text(),"AOSP");
    QVERIFY(image->text().contains("Android 12") && image->text().contains("API 31"));
    QVERIFY(image->text().contains("x86_64"));
    QVERIFY(compat->text().contains("33") && compat->text().contains("31"));
    cfg.imageId="system-images;android-36;default;x86_64";
    QTemporaryDir sdk;
    QVERIFY(sdk.isValid());
    cfg.sdk=sdk.path();
    cfg.avd=sdk.filePath("devices");
    auto files=QStringList{sdk.filePath("platform-tools/adb.exe"),sdk.filePath("emulator/emulator.exe")};
    auto images=Lab::ImageCatalog::requiredFiles();
    images.append("userdata.img");
    for (const auto &name:images) files.append(QDir(cfg.imageDir()).filePath(name));
    for (const auto &path:files) {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile stub(path);
        QVERIFY(stub.open(QIODevice::WriteOnly));
        QCOMPARE(stub.write("stub"),4);
    }
    QCOMPARE(cfg.profileError(),QString());
    page.refresh(cfg,{},state);
    QVERIFY(primary(browse) && !primary(start) && !primary(run));
    QVERIFY(!cold->isHidden() && warning->isHidden() && warning->text().isEmpty());
    QVERIFY(cold->toolTip().isEmpty() && start->toolTip().isEmpty());
    cfg.coldBoot=true;
    page.refresh(cfg,{},state);
    QVERIFY(cold->isHidden() && warning->isHidden() && warning->text().isEmpty());
    QVERIFY(start->toolTip().isEmpty());
    cfg.coldBoot=false;
    cfg.isolated=true;
    page.refresh(cfg,{},state);
    QVERIFY(cold->isHidden() && !warning->isHidden() && !warning->text().isEmpty());
    QVERIFY(!warning->text().contains("Quick Boot") && start->toolTip().isEmpty());
    cfg.isolated=false;
    page.refresh(cfg,{},state);
    QVERIFY(warning->isHidden() && warning->text().isEmpty());
    page.refresh(cfg,apk,state);
    QVERIFY(primary(start) && !primary(browse) && !primary(run));
    QVERIFY(image->text().contains("Android 16") && image->text().contains("API 36"));
    QVERIFY(compat->text().contains("Архитектура"));
    state.serial="emulator-5554";
    state.avd=cfg.name;
    state.api=31;
    // Несовпадение API важно и до выбора APK.
    page.refresh(cfg,{},state);
    QVERIFY(!warning->isHidden() && warning->text().contains("API 36") && warning->text().contains("API 31"));
    QVERIFY(run->toolTip().isEmpty() && !run->isEnabled());
    page.refresh(cfg,apk,state);
    QVERIFY(!run->isEnabled());
    QVERIFY(compat->text().contains("36") && compat->text().contains("31"));
    state.api=36;
    state.abi="x86_64,arm64-v8a";
    page.refresh(cfg,apk,state);
    QVERIFY(run->isEnabled());
    QVERIFY(primary(run) && !primary(start) && !primary(browse));
    QVERIFY(compat->text().contains("API 36"));
    QVERIFY(warning->isHidden() && warning->text().isEmpty());
    state.serial="USB-1";
    state.avd.clear();
    state.api=34;
    state.abi="arm64-v8a";
    page.refresh(cfg,apk,state);
    QVERIFY(run->isEnabled());
    QVERIFY(title->text().contains("Android 14"));
    QVERIFY(image->isHidden() && image->text().isEmpty());
    QVERIFY(page.findChild<QLabel *>("hardware")->text().contains(state.abi));
    state.api=40;
    state.avd=cfg.name; // Имя само по себе не делает внешний телефон управляемым.
    page.refresh(cfg,apk,state);
    QCOMPARE(title->text(),"API 40");
    QVERIFY(run->isEnabled() && image->isHidden() && image->text().isEmpty());

    LabWindow window;
    window.resize(window.minimumSize());
    window.show();
    auto *overview=window.findChild<OverviewPage *>();
    QVERIFY(overview);
    auto *plot=overview->findChild<QWidget *>("plot");
    auto *peak=overview->findChild<QLabel *>("peak");
    auto *pids=overview->findChild<QLabel *>("pids");
    QVERIFY(plot && peak && pids);
    overview->updateMetrics({{"cpu",7.5},{"ram",128},{"pids",QStringList{"1234"}}});
    for (const auto &device : {state,OverviewPage::State{}}) {
        overview->refresh(cfg,apk,device);
        QCoreApplication::processEvents();
        QVERIFY(plot->isVisible() && peak->isVisible() && pids->isVisible());
        QVERIFY(plot->geometry().bottom()<peak->geometry().top());
        QVERIFY(pids->mapTo(&window,QPoint(0,pids->height())).y()<window.statusBar()->geometry().top());
        QCOMPARE(window.size(),window.minimumSize());
    }
}

void PagesTest::sessionReview()
{
    QTemporaryDir review(tmp.filePath("review-XXXXXX"));
    QVERIFY(review.isValid());
    const auto previous=qgetenv("APKLAB_DATA");
    const auto restore=qScopeGuard([previous]{qputenv("APKLAB_DATA",previous);});
    QVERIFY(qputenv("APKLAB_DATA",review.path().toUtf8()));
    LabWindow w;
    w.show();
    auto *store=w.findChild<SessionStore *>();
    auto *sessions=w.findChild<QTableWidget *>("sessions");
    QVERIFY(store && sessions);
    const auto id=store->startSession("dev.apklab.review","Review","1","test-device");
    const auto now=QDateTime::currentMSecsSinceEpoch();
    const QVariantMap sample{{"ts",now},{"cpu",12},{"ram",34},{"activity","ReviewActivity"}};
    store->addMetrics(id,sample);
    store->addMark(id,now,"Без снимка",{},sample);
    const auto path=review.filePath("screen.png");
    QPixmap original(720,1280);
    original.fill(QColor("#392044"));
    {
        QPainter painter(&original);
        UiLab::brand().paint(&painter,original.rect().adjusted(100,0,-100,0));
    }
    QVERIFY(original.save(path));
    store->addMark(id,now+1,"Со снимком",path,sample);
    store->finishSession(id);

    w.showPage(2);
    QTRY_COMPARE(sessions->rowCount(),1);
    sessions->selectRow(0);
    auto *view=sessions->parentWidget()->findChild<QPushButton *>("view");
    QVERIFY(view && view->isVisible() && view->isEnabled());
    view->click();
    QTRY_VERIFY(w.findChild<QDialog *>("SessionReview"));
    auto *dialog=w.findChild<QDialog *>("SessionReview");
    auto *tabs=dialog->findChild<QTabWidget *>("tabs");
    QVERIFY(dialog->isVisible() && tabs);
    QCOMPARE(tabs->count(),3);
    auto *metrics=tabs->widget(1)->findChild<QTableWidget *>("metrics");
    auto *marks=tabs->widget(2)->findChild<QListWidget *>("marks");
    auto *context=tabs->widget(2)->findChild<QPlainTextEdit *>("context");
    auto *openShot=tabs->widget(2)->findChild<QPushButton *>("openShot");
    QVERIFY(metrics && marks && context && openShot);
    QCOMPARE(metrics->rowCount(),1);
    QVERIFY(metrics->item(0,1) && metrics->item(0,2));
    QCOMPARE(metrics->item(0,1)->text(),"12");
    QCOMPARE(metrics->item(0,2)->text(),"34");
    for (int c=0;c<metrics->columnCount();++c) {
        const auto align=(c==1 || c==2) ? Qt::AlignRight : Qt::AlignLeft;
        QCOMPARE(metrics->horizontalHeaderItem(c)->textAlignment(),int(align|Qt::AlignVCenter));
        QCOMPARE(metrics->item(0,c)->textAlignment(),metrics->horizontalHeaderItem(c)->textAlignment());
    }
    auto *table=tabs->widget(0)->findChild<QTableView *>("logTable");
    QVERIFY(table && table->model());
    for (int c=0;c<5;++c) {
        const int align=(c==1 || c==2) ? int(Qt::AlignCenter) : int(Qt::AlignLeft|Qt::AlignVCenter);
        QCOMPARE(table->model()->headerData(c,Qt::Horizontal,Qt::TextAlignmentRole).toInt(),align);
    }
    QCOMPARE(marks->count(),2);
    QVERIFY(marks->item(0)->text().contains("Без снимка"));
    QVERIFY(context->toPlainText().contains("Без снимка"));
    QVERIFY(context->toPlainText().contains("ReviewActivity"));
    QVERIFY(!openShot->isEnabled());
    tabs->setCurrentIndex(2);
    auto *page=dialog->findChild<QLabel *>("preview");
    QVERIFY(page);
    QVERIFY(page->toolTip().isEmpty());
    QTest::mouseDClick(page,Qt::LeftButton);
    QVERIFY(!dialog->findChild<ScreenshotDialog *>());
    marks->setCurrentRow(1);
    QVERIFY(openShot->isEnabled() && !page->pixmap().isNull());
    QCOMPARE(page->cursor().shape(),Qt::PointingHandCursor);
    QVERIFY(page->toolTip().isEmpty());
    QTRY_VERIFY(openShot->geometry().top()>page->geometry().bottom());
    QCOMPARE(openShot->geometry().center().x(),page->geometry().center().x());
    QTest::mouseDClick(page,Qt::LeftButton);
    QPointer<ScreenshotDialog> full=dialog->findChild<ScreenshotDialog *>("fullScreenshot");
    QVERIFY(full && full->isVisible());
    QCOMPARE(full->size(),dialog->size());
    auto *area=full->findChild<QScrollArea *>("scrollArea");
    auto *image=full->findChild<QLabel *>("image");
    QVERIFY(area && image && area->widget()==image);
    QCOMPARE(image->pixmap().size(),original.size());
    QCOMPARE(image->size(),original.size());
    marks->setCurrentRow(0);
    QVERIFY(page->pixmap().isNull());
    QVERIFY(page->cursor().shape()!=Qt::PointingHandCursor);
    const auto titleId=id.left(8);
    LibraryPage library;
    library.setItems({QVariantMap{{"label","One"}},QVariantMap{{"label","Two"}}});
    auto *files=library.findChild<QTableWidget *>("library");
    QVERIFY(files);
    files->selectRow(1);
    ApkDetails details("sample.apk",{{"label","Мой APK"},{"size",1536}});
    details.show();
    auto *summary=details.findChild<QPlainTextEdit *>("summary");
    auto *permissions=details.findChild<QPlainTextEdit *>("permissions");
    QVERIFY(summary && permissions);
    for (const QString &code : {QStringLiteral("en"),QStringLiteral("ru")}) {
        const bool en=code=="en";
        QVERIFY(Lab::setLanguage(code));
        QTRY_COMPARE(tabs->tabText(2),en?"Bookmarks":"Отметки");
        QCOMPARE(tabs->count(),3);
        QCOMPARE(tabs->currentIndex(),2);
        QCOMPARE(marks->currentRow(),0);
        QCOMPARE(metrics->item(0,0)->text(),Lab::clockText(now));
        QVERIFY(marks->item(0)->text().startsWith(Lab::clockText(now)));
        QVERIFY(dialog->windowTitle().endsWith(titleId));
        QCOMPARE(page->text(),en?"Screenshot unavailable":"Снимок недоступен");
        QVERIFY(context->toPlainText().contains(en?"Log entries from":"Контекст за"));
        QVERIFY(context->toPlainText().contains("Без снимка"));
        QVERIFY(!openShot->isEnabled());
        QTRY_COMPARE(full->windowTitle(),en?"Screenshot":"Снимок экрана");
        QCOMPARE(image->pixmap().size(),original.size());
        QVERIFY(page->toolTip().isEmpty());
        marks->setCurrentRow(1);
        QVERIFY(openShot->isEnabled() && !page->pixmap().isNull());
        QVERIFY(page->toolTip().isEmpty());
        QCOMPARE(openShot->text(),en?"Open screenshot":"Открыть снимок");
        if (qEnvironmentVariableIsSet("APKLAB_TEST_VIEWS")) {
            for (const bool dark : {true,false}) {
                QVERIFY(UiLab::setTheme(dark ? UiLab::Theme::Dark : UiLab::Theme::Light));
                QCoreApplication::processEvents();
                const auto prefix=code+(dark ? "-dark-" : "-light-");
                QVERIFY(dialog->grab().save(testViewPath(prefix+"bookmarks.png")));
                QVERIFY(full->grab().save(testViewPath(prefix+"screenshot.png")));
            }
        }
        marks->setCurrentRow(0);
        QCOMPARE(files->currentRow(),1);
        QCOMPARE(files->item(1,0)->text(),"Two");
        QCOMPARE(sessions->currentRow(),0);
        QVERIFY(sessions->item(0,4)->text().contains(en?"min":"мин"));
        QTRY_COMPARE(permissions->toPlainText(),en?"No data":"Нет данных");
        QVERIFY(summary->toPlainText().contains(Lab::prettySize(1536)));
        QVERIFY(summary->toPlainText().contains("Мой APK"));
    }
    full->close();
    QTRY_VERIFY(full.isNull());
    marks->setCurrentRow(1);
    openShot->click();
    QVERIFY(dialog->findChild<ScreenshotDialog *>());
    dialog->close();
}

void PagesTest::reviewLimit()
{
    const auto capacity=Diagnostics::LogModel::capacity;
    QVariantList logs(capacity,QVariantMap{{"ts",180000},{"text","recent"}});
    logs.prepend(QVariantMap{{"ts",100001},{"text","too-late"}});
    logs.prepend(QVariantMap{{"ts",100000},{"text","last-boundary"}});
    logs.prepend(QVariantMap{{"ts",90000},{"text","retained"}});
    logs.prepend(QVariantMap{{"ts",60000},{"text","first-boundary"}});
    logs.prepend(QVariantMap{{"ts",59999},{"text","too-early"}});
    const QVariantList marks{QVariantMap{{"ts",1}},QVariantMap{{"ts",90000}}};
    auto dialog=std::make_unique<SessionReview>("review",logs,QVariantList{},marks,nullptr,QVariantMap{},true);
    auto *subtitle=dialog->findChild<QLabel *>("subtitle");
    auto *hint=dialog->findChild<QLabel *>("limitHint");
    auto *context=dialog->findChild<QPlainTextEdit *>("context");
    auto *items=dialog->findChild<QListWidget *>("marks");
    QVERIFY(subtitle && hint && context && items);
    const auto count=QLocale(Lab::languageCode()).toString(capacity);
    QVERIFY(subtitle->text().contains(count));
    QVERIFY(!hint->isHidden() && hint->text().contains(count));
    QVERIFY(context->toPlainText().contains("нет записей"));
    QVERIFY(context->toPlainText().contains("Экспортируйте"));
    items->setCurrentRow(1);
    const auto text=context->toPlainText();
    QVERIFY(text.contains("Контекст за 30 с до отметки и 10 с после"));
    QVERIFY(text.contains("first-boundary"));
    QVERIFY(text.contains("retained"));
    QVERIFY(text.contains("last-boundary"));
    QVERIFY(!text.contains("too-early"));
    QVERIFY(!text.contains("too-late"));
    QVERIFY(!text.contains("recent"));
    QVERIFY(!text.contains("Экспортируйте"));
}

void PagesTest::apkFingerprint()
{
    QPromise<QVariantMap> first,second;
    first.start();
    second.start();
    const QVariantMap apk{{"size",1536},{"label","Test"}};
    ApkDetails earlier("same.apk",apk,nullptr,first.future());
    ApkDetails reopened("same.apk",apk,nullptr,second.future());
    earlier.show();
    reopened.show();
    auto *oldText=earlier.findChild<QPlainTextEdit *>("summary");
    auto *newText=reopened.findChild<QPlainTextEdit *>("summary");
    auto *tabs=reopened.findChild<QTabWidget *>("tabs");
    QVERIFY(oldText && newText && tabs);
    tabs->setCurrentIndex(1);
    QVERIFY(oldText->toPlainText().contains("Вычисляется"));
    const QString oldHash(64,'a'),newHash(64,'b');
    second.addResult(QVariantMap{{"size",1536},{"sha256",newHash}});
    second.finish();
    QTRY_VERIFY(newText->toPlainText().contains(newHash));
    QCOMPARE(tabs->currentIndex(),1);
    QVERIFY(!oldText->toPlainText().contains(newHash));
    first.addResult(QVariantMap{{"size",1536},{"sha256",oldHash}});
    first.finish();
    QTRY_VERIFY(oldText->toPlainText().contains(oldHash));
    QVERIFY(newText->toPlainText().contains(newHash));
    QVERIFY(!newText->toPlainText().contains(oldHash));
    ApkDetails ready("same.apk",apk,nullptr,second.future());
    auto *readyText=ready.findChild<QPlainTextEdit *>("summary");
    QVERIFY(readyText);
    QTRY_VERIFY(readyText->toPlainText().contains(newHash));
    ApkDetails changed("same.apk",{{"size",2048}},nullptr,second.future());
    auto *changedText=changed.findChild<QPlainTextEdit *>("summary");
    QVERIFY(changedText);
    QTRY_VERIFY(changedText->toPlainText().endsWith("SHA-256    —"));
}

QTEST_MAIN(PagesTest)
