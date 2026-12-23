#include "window/inc/window.hpp"
#include "window/inc/apk_details.hpp"
#include "window/inc/appearance.hpp"
#include "window/inc/environment_page.hpp"
#include "android/inc/environment.hpp"
#include "window/inc/library_page.hpp"
#include "window/inc/history_page.hpp"
#include "window/inc/session_review.hpp"
#include "window/inc/settings_page.hpp"
#include "window/inc/profiles_page.hpp"
#include "android/inc/android.hpp"
#include "core/inc/paths.hpp"
#include "core/inc/settings_keys.hpp"
#include "diagnostics/inc/diagnostics_stream.hpp"
#include "diagnostics/inc/log_panel.hpp"
#include "history/inc/session_store.hpp"
#include "profiles/inc/profile_validator.hpp"
#include "setup/inc/setup.hpp"
#include "setup/inc/installer.hpp"
#include "updates/inc/update_button.hpp"
#include "ui_mainwindow.h"

#include <QButtonGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QEvent>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QMimeData>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>

#ifdef Q_OS_WIN
#include <QScopeGuard>
#include <qt_windows.h>
#include <shlobj.h>
#else
#include <QDesktopServices>
#include <QUrl>
#endif

using namespace UiLab;
namespace {
void setButtonText(QPushButton *b,const QString &text) {
    // QAbstractButton::setText can replace the shortcut with a mnemonic.
    const auto shortcut=b->shortcut();
    b->setText(text);
    b->setShortcut(shortcut);
}
QString bootStep(Emulator::State state) {
    using State=Emulator::State;
    switch (state) {
    case State::Searching: return LabWindow::tr("Поиск профиля…");
    case State::CheckingAcceleration: return LabWindow::tr("Проверка ускорения…");
    case State::Launching: return LabWindow::tr("Запуск эмулятора…");
    case State::WaitingForDevice: return LabWindow::tr("Ожидание устройства…");
    case State::Booting: return LabWindow::tr("Загрузка Android…");
    default: return LabWindow::tr("Подключение…");
    }
}
QString fileFrom(const QMimeData *data) {
    if (!data->hasUrls() || data->urls().size()!=1) return {};
    QString path=data->urls().first().toLocalFile();
    return path.endsWith(".apk",Qt::CaseInsensitive)?path:QString();
}

bool revealFile(const QFileInfo &file) {
#ifdef Q_OS_WIN
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return false;
    const auto uninitialize=qScopeGuard([]{CoUninitialize();});
    const auto path=QDir::toNativeSeparators(file.absoluteFilePath()).toStdWString();
    PIDLIST_ABSOLUTE item=nullptr;
    if (FAILED(SHParseDisplayName(path.c_str(),nullptr,&item,0,nullptr))) return false;
    // При нулевом числе дочерних элементов Проводник выделяет сам указанный файл.
    const auto result=SHOpenFolderAndSelectItems(item,0,nullptr,0);
    CoTaskMemFree(item);
    return SUCCEEDED(result);
#else
    return QDesktopServices::openUrl(QUrl::fromLocalFile(file.absolutePath()));
#endif
}

// Даже у ещё не созданного AVD образ может быть закреплён другим профилем.
// Временной цели из истории не нужны проверки имени и UUID редактора.
QString launchProfileError(const Lab::ProfileManager &manager,const Lab::Profile &profile) {
    if (const auto error=manager.error(); !error.isEmpty()) return error;
    const auto base=manager.config();
    auto profiles=manager.profiles();
    // У старого снимка может быть собственный режим изоляции того же AVD и образа.
    if (profile.id=="history") profiles.append(profile);
    const auto error=Lab::ProfileValidator::avdError(profile,base,profiles);
    return error.isEmpty()?profile.target(base).hardwareError():error;
}
}

LabWindow::LabWindow(QWidget *parent):QMainWindow(parent), android(new AndroidController(this)),
    store(new SessionStore(Lab::dataRoot(),this)), session(*android,*store,this) {
    buildShell();
    bindPages();
    bindServices();
    showProfiles(true);
    android->configure(cfg.sdk,cfg.avd,cfg.name,cfg.isIsolated());
    store->refreshLibrary();
    store->refreshSessions();
    refreshControls();
    QTimer::singleShot(0,this,[this]{
        if (QFileInfo::exists(Lab::adbPath(cfg.sdk))) android->refreshDevices();
        else notify(tr("Android SDK не настроен."));
        if (!manager.error().isEmpty()) notify(manager.error(),true);
    });
}

LabWindow::~LabWindow() { session.finish(); }
void LabWindow::checkForUpdates() { updateButton->checkOnStartup(); }
void LabWindow::firstLaunch(){
    QSettings prefs(Lab::settingsPath(),QSettings::IniFormat);
    if (prefs.value(Lab::SettingsKeys::setupOffered,false).toBool() ||
        SdkInstaller::missing(cfg.sdk,cfg.imageId).isEmpty()) return;
    if (const auto issue=launchProfileError(manager,active); !issue.isEmpty()) return notify(issue,true);
    if (cfg.profileError().isEmpty() && QFileInfo::exists(cfg.avd+"/"+cfg.name+".ini")) return;
    prefs.setValue(Lab::SettingsKeys::setupOffered,true);
    prepareSdk();
}

void LabWindow::buildShell() {
    form=std::make_unique<Ui::MainWindow>();
    auto &ui=*form;
    ui.setupUi(this);
    const auto area=screen()->availableGeometry().size();
    resize(qMin(1380, area.width()-40),qMin(910,area.height()-48));
    ui.logo->setPixmap(brand().pixmap(32,32));

    auto *group=new QButtonGroup(this);
    int index=0;
    for (auto *nav:{ui.navLaunch,ui.navLibrary,ui.navHistory,ui.navSettings,ui.navEnvironment,ui.navProfiles}) {
        setRole(nav,"nav");
        group->addButton(nav,index++);
    }
    connect(group,&QButtonGroup::idClicked,this,&LabWindow::showPage);
    journalBtn=ui.journalBtn;
    setButtonIcon(journalBtn,"list");
    setButtonIcon(ui.openBtn,"open");
    connect(journalBtn,&QPushButton::clicked,this,&LabWindow::toggleLog);
    connect(ui.openBtn,&QPushButton::clicked,this,&LabWindow::pickFile);

    log=new LogPanel;
    journalDialog=new QDialog(this);
    journalDialog->setWindowFlags(Qt::Window|Qt::WindowTitleHint|Qt::WindowSystemMenuHint|Qt::WindowCloseButtonHint|
                                  Qt::WindowMinMaxButtonsHint);
    journalDialog->setWindowTitle(tr("Журнал  ·  DroidPulse"));
    journalDialog->resize(qMin(width(),1140),qMin(height(),640));
    new QVBoxLayout(journalDialog);
    connect(journalDialog,&QDialog::finished,this,[this]{
        overview->dockLog(log);
        setButtonText(journalBtn,tr("Журнал"));
    });

    pages=ui.pages;
    overview=new OverviewPage;
    overview->dockLog(log);
    library=new LibraryPage;
    sessions=new HistoryPage;
    settings=new SettingsPage(cfg);
    pages->addWidget(overview);
    pages->addWidget(library);
    pages->addWidget(sessions);
    pages->addWidget(settings);
    environment=new EnvironmentPage(*android->environment());
    pages->addWidget(environment);
    profileEditor=new ProfilesPage(manager);
    pages->addWidget(profileEditor);
    connect(pages,&QStackedWidget::currentChanged,this,[group](int i){group->button(i)->setChecked(true);});
    group->button(0)->setChecked(true);
    status=label(tr("Готово к работе"),"caption"); status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    statusBar()->addWidget(status,1);
    updateButton=new UpdateButton([this]{
        return !profileLocked() && !profileEditor->dirty() && !settings->dirty();
    },statusBar());
    statusBar()->addPermanentWidget(updateButton);
    statusBar()->addPermanentWidget(label("DroidPulse    /    "+QCoreApplication::applicationVersion(),"caption"));
}

void LabWindow::changeEvent(QEvent *event) {
    QMainWindow::changeEvent(event);
    if (event->type()!=QEvent::LanguageChange) return;
    form->retranslateUi(this);
    showProfiles(false);
    journalDialog->setWindowTitle(tr("Журнал  ·  DroidPulse"));
    if (journalDialog->isAncestorOf(log)) setButtonText(journalBtn,tr("Вернуть журнал"));
    // Уведомления остаются в записи на исходном языке. Внизу показываем
    // текущее состояние, не отправляя повторного события в журнал.
    const auto text=booting ? bootStep(android->emulatorState()) :
        !session.id().isEmpty() ? SessionController::tr("Начат сеанс %1 на %2").arg(apk.value("package").toString(),serial) :
        currentPath.isEmpty() ? tr("Готово к работе") :
        apk.isEmpty() ? tr("Чтение манифеста %1…").arg(QFileInfo(currentPath).fileName()) :
        tr("APK открыт. %1").arg(QDir::toNativeSeparators(currentPath));
    showStatus(text,false);
}

void LabWindow::toggleLog(){
    if(journalDialog->isVisible()) {journalDialog->close();return;}
    journalDialog->layout()->addWidget(log);
    overview->logDetached();
    log->show(); journalDialog->show(); setButtonText(journalBtn,tr("Вернуть журнал"));
}

void LabWindow::clearOverview() {
    if(!session.idle() || android->environment()->busy()) return;
    currentPath.clear(); apk.clear(); fingerprint={};
    refreshControls();
    notify(tr("Готово к работе"));
}

bool LabWindow::prepareSdk() {
    if (profileLocked()) {
        notify(tr("Завершите запуск или текущий сеанс."),true);
        return false;
    }
    if (settings->dirty()) {
        notify(tr("Сначала примените изменения путей."),true);
        return false;
    }
    if (const auto issue=launchProfileError(manager,active); !issue.isEmpty()) {
        notify(issue,true);
        return false;
    }
    auto target=cfg;
    target.sdk=SetupDialog::managedSdk();
    // Для внешнего SDK пользователь подтверждает переход к каталогу DroidPulse,
    // даже если все нужные компоненты в нём уже установлены.
    if (cfg.sdk!=target.sdk || !SdkInstaller::missing(target.sdk,target.imageId).isEmpty()) {
        SetupDialog dialog(target.sdk,target.imageId,this);
        if (dialog.exec()!=QDialog::Accepted) {
            refreshSdk();
            return false;
        }
    }
    if (cfg.sdk!=target.sdk && !commitPaths(target)) return false;
    refreshSdk();
    notify(tr("Среда Android готова"));
    return true;
}

void LabWindow::refreshSdk() {
    android->configure(cfg.sdk,cfg.avd,cfg.name,cfg.isIsolated());
    if (QFileInfo::exists(Lab::adbPath(cfg.sdk))) android->refreshDevices();
    settings->refresh();
    profileEditor->refreshImageStatus();
    refreshControls();
}

void LabWindow::startAndroid(bool cold) {
    if(profileLocked())return;
    if (const auto issue=launchProfileError(manager,active); !issue.isEmpty()) return notify(issue,true);
    if(!cfg.profileError().isEmpty() && !SdkInstaller::missing(cfg.sdk,cfg.imageId).isEmpty() && !prepareSdk()) return;
    auto err=cfg.createProfile();
    if(!err.isEmpty()){showPage(3); notify(err,true);return;}
    booting=true;refreshControls();android->startEmulator(cold,cfg.isIsolated(),cfg);
}

void LabWindow::applyConfig(const Lab::Config &next) {
    if (profileLocked()) return notify(tr("Завершите текущую операцию или сеанс перед изменением настроек."),true);
    if (commitPaths(next)) notify(tr("Настройки сохранены"));
}

bool LabWindow::commitPaths(const Lab::Config &paths) {
    auto base=manager.config();
    base.sdk=paths.sdk;
    base.avd=paths.avd;
    if (const auto error=active.target(base).avdError(); !error.isEmpty()) {
        notify(error,true);
        return false;
    }
    if (!base.savePaths()) {
        notify(tr("Не удалось сохранить пути. Проверьте доступ к папке данных."),true);
        return false;
    }
    updatingConfig=true;
    manager.setConfig(base);
    updatingConfig=false;
    // «Текущий» и «Из истории» описывают конкретный телефон, которого
    // может не быть среди сохранённых профилей после изменения путей.
    const auto selected=active.id=="current" || active.id=="history" ? active : manager.find(active.uuid);
    useProfile(selected.uuid.isEmpty()?active:selected);
    settings->setConfig(cfg);
    return true;
}

bool LabWindow::profileLocked() const {
    return booting || !session.idle() || android->environment()->busy() || !pendingShots.isEmpty();
}

void LabWindow::showProfiles(bool loadConditions) {
    settings->setLaunchTarget(cfg);
    auto items=manager.profiles();
    if (!active.editable()) active.title=Lab::Profile::builtinTitle(active.id);
    // Во время записи показываем зафиксированную версию, даже если набор удалён.
    bool found=false;
    for (auto &item:items) {
        if (item.uuid==active.uuid) {item=active;found=true;}
    }
    if (!found && active.id!="history") items.append(active);
    environment->setProfiles(items,active,loadConditions);
    if (active.id=="history") items.append(active);
    overview->setProfiles(items,active.uuid,manager.defaultId());
}

void LabWindow::profilesChanged() {
    if (updatingConfig) return;
    deferredProfiles=profileLocked();
    if (deferredProfiles || active.id=="history") return showProfiles(false);
    const auto updated=manager.find(active.uuid);
    if (updated.uuid.isEmpty() || updated.avd!=cfg.name || updated.imageId!=cfg.imageId) {
        // Переименование AVD и удаление набора не меняют подключённый телефон.
        // Остаёмся на текущем AVD до явного выбора другой цели.
        active=Lab::Profile::templates(cfg).last();
        cfg=active.target(manager.config());
        showProfiles(true);
        showStatus(tr("Текущее устройство сохранено."),false);
        return;
    }
    if (updated.target(manager.config()).isIsolated()!=cfg.isIsolated()) return useProfile(updated);
    const bool conditions=active.options!=updated.options;
    active=updated;
    cfg=active.target(manager.config());
    showProfiles(conditions);
}

void LabWindow::activateProfile(const QString &uuid) {
    const auto selected=manager.find(uuid);
    if (profileLocked() || selected.uuid.isEmpty()) return showProfiles(false);
    if (const auto issue=launchProfileError(manager,selected); !issue.isEmpty()) {
        notify(issue,true);
        return showProfiles(false);
    }
    useProfile(selected);
}

void LabWindow::useProfile(const Lab::Profile &selected) {
    const auto next=selected.target(manager.config());
    const bool targetChanged=next.sdk!=cfg.sdk || next.avd!=cfg.avd || next.name!=cfg.name ||
                             next.imageId!=cfg.imageId || next.isIsolated()!=cfg.isIsolated();
    active=selected;
    cfg=next;
    deferredProfiles=false;
    if (targetChanged) {
        selectDevice({});
        overview->setDevices({},{});
        android->configure(cfg.sdk,cfg.avd,cfg.name,cfg.isIsolated());
    }
    refreshControls();
    showProfiles(true);
    if(targetChanged && QFileInfo::exists(Lab::adbPath(cfg.sdk))) android->refreshDevices();
}

void LabWindow::bindPages() {
    connect(&manager,&Lab::ProfileManager::profilesChanged,this,&LabWindow::profilesChanged);
    connect(profileEditor,&ProfilesPage::message,this,&LabWindow::showStatus);
    connect(profileEditor,&ProfilesPage::activationRequested,this,[this](const QString &uuid){
        if (profileLocked()) return;
        activateProfile(uuid);
        if (active.uuid==uuid) showPage(0);
    });
    const auto edit=[this]{profileEditor->selectProfile(active.uuid);showPage(5);};
    connect(overview,&OverviewPage::profilesRequested,this,edit);
    connect(environment,&EnvironmentPage::profilesRequested,this,edit);
    connect(overview,&OverviewPage::profileRequested,this,&LabWindow::activateProfile);
    connect(environment,&EnvironmentPage::profileRequested,this,&LabWindow::activateProfile);
    connect(environment,&EnvironmentPage::draftRequested,this,[this](const Lab::Profile &draft){
        profileEditor->editDraft(draft);
        showPage(5);
    });
    connect(overview,&OverviewPage::labelsRequested,this,[this]{
        const auto state=overviewState();
        overview->showLabels(cfg,apk,state);
        if (state.booting) environment->showBootStep(state.bootStep);
    });
    connect(overview,&OverviewPage::browseRequested,this,&LabWindow::pickFile);
    connect(overview,&OverviewPage::apkRequested,this,&LabWindow::openApk);
    connect(overview,&OverviewPage::dismissRequested,this,&LabWindow::clearOverview);
    connect(overview,&OverviewPage::detailsRequested,this,[this]{
        if (!apk.isEmpty()) ApkDetails(currentPath,apk,this,fingerprint).exec();
    });
    connect(overview,&OverviewPage::libraryRequested,this,[this]{showPage(1);});
    connect(overview,&OverviewPage::restoreLogRequested,this,&LabWindow::toggleLog);
    connect(overview,&OverviewPage::reloadRequested,android,&AndroidController::refreshDevices);
    connect(overview,&OverviewPage::deviceSelected,this,&LabWindow::selectDevice);
    connect(overview,&OverviewPage::startRequested,this,&LabWindow::startAndroid);
    connect(overview,&OverviewPage::installRequested,this,[this]{startSession(true);});
    connect(overview,&OverviewPage::launchRequested,this,[this]{
        if (session.idle()) startSession(false);
        else session.launch();
    });
    connect(overview,&OverviewPage::clearDataRequested,this,[this]{
        const auto pkg=apk.value("package").toString(), target=serial;
        if (QMessageBox::warning(this,tr("Очистка данных"),tr("Удалить все данные %1 на %2?\nДействие необратимо.").arg(pkg,target),
                 QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes && target==serial && pkg==apk.value("package").toString())
            android->clearData(pkg);
    });
    connect(overview,&OverviewPage::restartRequested,this,[this]{android->restart(apk.value("package").toString());});
    connect(overview,&OverviewPage::stopRequested,this,[this]{android->stop(apk.value("package").toString());});
    connect(overview,&OverviewPage::rotateRequested,android,&AndroidController::rotate);
    connect(overview,&OverviewPage::endRequested,&session,&SessionController::finish);
    connect(overview,&OverviewPage::exportRequested,this,[this]{exportReport(session.id());});
    connect(overview,&OverviewPage::markRequested,this,&LabWindow::mark);

    connect(library,&LibraryPage::apkRequested,this,&LabWindow::openApk);
    connect(library,&LibraryPage::revealRequested,this,[this](const QString &path){
        const QFileInfo file(path);
        const auto display=QDir::toNativeSeparators(path);
        if (!file.isFile()) return showStatus(tr("Не найден файл APK. %1").arg(display),true);
        if (!revealFile(file)) showStatus(tr("Не удалось показать файл в Проводнике. %1").arg(display),true);
    });
    connect(library,&LibraryPage::removeRequested,this,[this](const QString &path){
        // Как и у ключа apps.path в SQLite, NOCASE учитывает только регистр ASCII.
        if (path.toUtf8().compare(currentPath.toUtf8(),Qt::CaseInsensitive)==0) saveAnalysisToLibrary=false;
        store->removeApk(path);
    });
    connect(sessions,&HistoryPage::exportRequested,this,&LabWindow::exportReport);
    connect(sessions,&HistoryPage::reviewRequested,this,[this](const QString &id){
        reviewId=id;
        if(reviewId==session.id()) session.flush();
        store->loadSession(id);
    });
    connect(settings,&SettingsPage::configChanged,this,&LabWindow::applyConfig);
    connect(settings,&SettingsPage::message,this,&LabWindow::notify);
    connect(settings,&SettingsPage::setupRequested,this,&LabWindow::prepareSdk);
    connect(settings,&SettingsPage::imagesRequested,this,[this]{
        if (profileLocked()) return;
        SetupDialog::manageImages(cfg,this);
        refreshSdk();
    });
    connect(settings,&SettingsPage::checkRequested,android,&AndroidController::checkAcceleration);
    connect(environment,&EnvironmentPage::message,this,&LabWindow::notify);
    connect(environment,&EnvironmentPage::startRequested,this,[this](const Lab::Profile &target){
        if (profileLocked()) return;
        // Разные снимки истории используют один служебный UUID.
        if (target.id=="history" || target.uuid!=active.uuid) {
            if (const auto issue=launchProfileError(manager,target); !issue.isEmpty()) return notify(issue,true);
            useProfile(target);
        }
        startAndroid();
    });
}

void LabWindow::bindServices() {
    connect(&session,&SessionController::message,this,&LabWindow::showStatus);
    connect(android->environment(),&Environment::busyChanged,this,&LabWindow::refreshControls);
    connect(android,&AndroidController::emulatorStateChanged,this,&LabWindow::refreshControls);
    connect(store,&SessionStore::message,this,&LabWindow::notify);
    // Не возвращаем ошибки хранилища в очередь записи журнала.
    connect(store,&SessionStore::storageError,this,[this](const QString &text){ showStatus(text,true); });
    connect(store,&SessionStore::libraryReady,overview,&OverviewPage::showRecent);
    connect(store,&SessionStore::libraryReady,library,&LibraryPage::setItems);
    connect(store,&SessionStore::sessionsReady,this,[this](const QVariantList &rows){sessions->setItems(rows,session.id());});
    connect(store,&SessionStore::sessionReady,this,&LabWindow::review);
    log->bindStream(android->diagnostics());
    connect(&session,&SessionController::recordingStarted,this,[this](const QString &package){
        log->reset(package);
        log->setInitialLogLevels(active.logLevels);
    });
    connect(&session,&SessionController::recordingStarted,overview,&OverviewPage::resetMetrics);
    connect(&session,&SessionController::stateChanged,this,&LabWindow::refreshControls);
    connect(&session,&SessionController::metrics,overview,&OverviewPage::updateMetrics);
    connect(log,&LogPanel::issueFound,this,[this](const QString &msg){
        setTone(status,"diagnostic"); status->setText(tr("Диагностика    %1").arg(msg));
        status->setAccessibleDescription(msg);
    });
    connect(android,&AndroidController::deviceInfo,this,[this](const QString &target,int api,const QString &abi){
        if (target!=serial) return;
        deviceApi=api; deviceAbi=abi;
        refreshControls();
    });
    connect(android,&AndroidController::devicesChanged,this,&LabWindow::updateDevices);
    connect(android,&AndroidController::emulatorFailed,this,[this]{booting=false;refreshControls();});
    connect(android,&AndroidController::emulatorReady,this,[this](const QString &target){
        booting=false;
        if(!target.isEmpty() && session.idle()) overview->activateDevice(target);
        refreshControls();
        if (pages->currentWidget()==environment) environment->refresh();
    });
    connect(android,&AndroidController::analyzed,this,[this](const QString &path,QVariantMap info,quint64 request){
        if (path!=currentPath || request!=analysisRequest) return;
        if (info.isEmpty()) {currentPath.clear(); refreshControls(); return;}
        if (info.value("label").toString().trimmed().isEmpty()) info["label"]=info.value("package");
        fingerprint=QtConcurrent::run(Lab::fingerprint,path);
        apk=info; overview->showAnalysis(info);
        if (saveAnalysisToLibrary) store->saveApk(path,info);
        refreshControls(); notify(tr("APK открыт. %1").arg(QDir::toNativeSeparators(path)));
    });
    connect(android,&AndroidController::screenshotReady,this,[this](const QString &path,bool ok){
        if (pendingShots.value(path).value("editing").toBool()) {
            pendingShots[path]["finished"]=true;
            pendingShots[path]["ok"]=ok;
            return;
        }
        auto entry=pendingShots.take(path);
        if(entry.isEmpty()) return;
        refreshControls();
        store->addMark(entry.value("id").toString(),entry.value("ts").toLongLong(),entry.value("note").toString(),
                       ok?path:QString(),entry.value("metrics").toMap());
        notify(ok?tr("Отметка и снимок сохранены."):tr("Отметка сохранена без снимка."),!ok);
    });
}

void LabWindow::updateDevices(const QStringList &items) {
    QList<QPair<QString,QString>> devices;
    QString match;
    for(const auto &id:items) {
        const auto avd=android->deviceAvd(id);
        devices.emplaceBack(id,avd);
        if(avd==cfg.name && !avd.isEmpty()) match=id;
    }
    // Android may reuse the same serial for a different virtual phone.
    QString selected=serial;
    if(!items.contains(serial) || (!selectedAvd.isEmpty() && android->deviceAvd(serial)!=selectedAvd))
        selected.clear();
    if (serial.isEmpty() && !booting && !match.isEmpty() && launchProfileError(manager,active).isEmpty()
        && cfg.profileError(true).isEmpty()) selected=match;
    overview->setDevices(devices,selected);
    selectDevice(selected);
    refreshControls();
}

void LabWindow::showPage(int index) {
    if(index==1) store->refreshLibrary();
    if(index==2) store->refreshSessions();
    if(index==3) settings->refresh();
    pages->setCurrentIndex(index);
    if(pages->currentWidget()==environment) environment->refresh();
}
void LabWindow::notify(const QString &text,bool error) {
    showStatus(text,error);
    android->diagnostics()->addEvent(text,error);
}
void LabWindow::showStatus(const QString &text,bool error) {
    setTone(status,error?"error":"notice");
    status->setText(text.simplified());
    status->setAccessibleDescription(text);
}
OverviewPage::State LabWindow::overviewState() const {
    return {
        .serial=serial, .avd=android->deviceAvd(serial), .abi=deviceAbi, .api=deviceApi,
        .booting=booting, .installing=session.busy() || android->environment()->busy() || (session.idle() && !pendingShots.isEmpty()),
        .recording=!session.id().isEmpty(), .bootStep=booting?bootStep(android->emulatorState()):QString()
    };
}
void LabWindow::refreshControls() {
    profileEditor->setLocked(profileLocked());
    if (deferredProfiles && !profileLocked()) profilesChanged();
    const auto state=overviewState();
    settings->setLocked(profileLocked());
    environment->setContext(cfg,serial,selectedAvd,apk.value("package").toString(),!session.idle() || booting || !pendingShots.isEmpty(),state.bootStep,deviceApi);
    overview->refresh(cfg,apk,state);
}

void LabWindow::selectDevice(const QString &id) {
    if (serial==id && android->selectedDevice()==id) return;
    session.finish();
    android->selectDevice(id);
    serial=android->selectedDevice();
    selectedAvd=android->deviceAvd(serial);
    deviceApi=0; deviceAbi.clear();
    refreshControls();
    if (!serial.isEmpty()) android->checkDevice();
}
void LabWindow::dragEnterEvent(QDragEnterEvent *e) {
    if (!fileFrom(e->mimeData()).isEmpty()) e->acceptProposedAction();
}
void LabWindow::dropEvent(QDropEvent *e) {
    const auto path=fileFrom(e->mimeData());
    if (!path.isEmpty()) {openApk(path);e->acceptProposedAction();}
}
void LabWindow::pickFile() {
    auto path=QFileDialog::getOpenFileName(this,tr("Выберите приложение Android"),{},"Android (*.apk)");
    if(!path.isEmpty()) openApk(path);
}
void LabWindow::openApk(const QString &path) {
    if(session.busy() || android->environment()->busy()) return notify(tr("Дождитесь завершения операции с Android."),true);
    if(!QFileInfo(path).isFile() || !path.endsWith(".apk",Qt::CaseInsensitive))
        return notify(tr("Не найден файл APK. %1").arg(path),true);
    if(!session.idle() && QMessageBox::question(this,tr("Смена APK"),tr("Завершить текущий сеанс и открыть другой APK?"),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QDir tools(cfg.sdk+'/'+Lab::SdkTools::buildTools);
    bool parser=false;
    for (const auto &v:tools.entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        parser|=QFileInfo::exists(tools.filePath(v+'/'+Lab::SdkTools::aapt2));
    session.finish();showPage(0);
    if(!parser && !prepareSdk()) return;
    currentPath=QFileInfo(path).absoluteFilePath(); apk.clear(); fingerprint={};
    refreshControls();
    notify(tr("Чтение манифеста %1…").arg(QFileInfo(path).fileName()));
    saveAnalysisToLibrary=true;
    analysisRequest=android->analyze(currentPath);
}

void LabWindow::startSession(bool install) {
    if (booting) return;
    const bool managed=serial.startsWith("emulator-") && !selectedAvd.isEmpty() && selectedAvd==cfg.name;
    if (managed) {
        if (const auto issue=launchProfileError(manager,active); !issue.isEmpty()) return notify(issue,true);
    }
    session.start({
        .apk=apk, .installPath=install?currentPath:QString(),
        .serial=serial, .avd=selectedAvd, .configuredAvd=cfg.name,
        .imageLabel=managed?cfg.image().label():QString(), .api=deviceApi, .abi=deviceAbi,
        .configuredApi=cfg.image().apiLevel, .isolated=cfg.isIsolated(),
        .describeEnvironment=[this,profile=active](QVariantMap snapshot){
            return environment->forSession(std::move(snapshot),profile);
        }
    });
}
void LabWindow::mark(bool prompt) {
    if(session.id().isEmpty()) return;
    const auto stamp=QDateTime::currentMSecsSinceEpoch();
    const auto id=session.id();
    const auto snapshot=session.latestMetrics();
    const auto dir=Lab::dataRoot()+"/screens/"+id;
    const auto path=dir+"/"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
    const bool ready=QDir().mkpath(dir);
    // Capture before the note dialog so the evidence reflects the click, not the end of typing.
    if(ready) {
        pendingShots.insert(path,{{"editing",prompt},{"id",id},{"ts",stamp},{"note",prompt?tr("Проблема"):tr("Снимок экрана")},{"metrics",snapshot}});
        android->screenshot(path);
    } else if(!prompt) store->addMark(id,stamp,tr("Снимок недоступен"),{},snapshot);
    if(prompt) {
        QString note=QInputDialog::getMultiLineText(this,tr("Проблема отмечена"),tr("Комментарий к отметке (необязательно)"));
        note=note.trimmed().isEmpty()?tr("Проблема"):note.trimmed();
        if (!ready) store->addMark(id,stamp,note,{},snapshot);
        else if(pendingShots.value(path).value("finished").toBool()) {
            const bool ok=pendingShots.take(path).value("ok").toBool();
            refreshControls();
            store->addMark(id,stamp,note,ok?path:QString(),snapshot);
            notify(ok?tr("Отметка и снимок сохранены."):tr("Отметка сохранена без снимка."),!ok);
        } else {
            pendingShots[path]["note"]=note;
            pendingShots[path]["editing"]=false;
        }
        if (session.id()==id) android->diagnostics()->addEvent(tr("Отметка. %1").arg(note));
    }
}
void LabWindow::closeEvent(QCloseEvent *e) {
    if(updateButton->installing()) {e->ignore();return;}
    if(android->environment()->busy()) {notify(tr("Дождитесь завершения операции со средой."));e->ignore();return;}
    if(!pendingShots.isEmpty()) {notify(tr("Дождитесь сохранения снимка."));e->ignore();return;}
    if(!profileEditor->confirmDiscard()) {e->ignore();return;}
    session.finish();
    e->accept();
}
void LabWindow::exportReport(const QString &id) {
    if(id.isEmpty()) return;
    QString target=id;
    if(QMessageBox::question(this,tr("Экспорт сеанса"),tr("Отчёт может содержать данные журналов, снимки экрана и имена пакетов эмулятора. Проверьте его перед передачей другим людям.\n\nСохранить отчёт?"),
       QMessageBox::Yes|QMessageBox::Cancel)!=QMessageBox::Yes) return;
    const auto filters=tr("Архив (*.zip);;Веб-страница (*.html);;Данные (*.json);;Журнал (*.txt)");
    QString filter=filters.section(";;",0,0);
    auto file=QFileDialog::getSaveFileName(this,tr("Сохранить отчёт"),"DroidPulse-"+target.left(8),
        filters,&filter);
    if(file.isEmpty())return;
    if(QFileInfo(file).suffix().isEmpty()) file+=filter.section('*',1).section(')',0,0);
    if(target==session.id()) session.flush();
    store->exportSession(target,file);
}

void LabWindow::review(const QString &id,const QVariantList &logs,const QVariantList &values,const QVariantList &marks,
                       const QVariantMap &snapshot,bool truncated) {
    if(reviewId!=id) return;
    reviewId.clear();
    auto *dialog=new SessionReview(id,logs,values,marks,this,snapshot,truncated);
    connect(dialog,&SessionReview::restoreEnvironmentRequested,this,[this,dialog](const QVariantMap &data){
        if (booting || !session.idle() || android->environment()->busy())
            return notify(tr("Завершите текущую операцию или сеанс перед повтором условий."),true);
        dialog->close();
        environment->restore(data);
        showPage(4);
        notify(tr("Условия из истории открыты для проверки. Изменения ещё не применены."));
    });
    connect(dialog,&SessionReview::exportRequested,this,&LabWindow::exportReport);
    dialog->show();
}
