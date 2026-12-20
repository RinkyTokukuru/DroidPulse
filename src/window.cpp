#include "window.h"
#include "android.h"
#include "history.h"
#include "diagnostics.h"
#include "appearance.h"
#include "setup.h"
#include "installer.h"
#include "updatespanel.h"

#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>

using namespace UiLab;
namespace {
QLabel *label(const QString &text,const QString &role={}) {
    auto *w=new QLabel(text); w->setObjectName(role); w->setTextFormat(Qt::PlainText);
    return w;
}
QPushButton *button(const QString &text,const QString &symbol={},bool primary=false) {
    auto *b=new QPushButton(text);
    if (!symbol.isEmpty()) b->setIcon(icon(symbol,primary?"#ffffff":"#57395b"));
    if (primary) b->setObjectName("primary");
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    return b;
}
QFrame *frame(const QString &name="card") {
    auto *w=new QFrame; w->setObjectName(name); return w;
}
template<class T> T *boxLayout(QWidget *w,int h=0,int v=0,int gap=8) {
    auto *l=new T(w); l->setContentsMargins(h,v,h,v); l->setSpacing(gap); return l;
}
void fit(QLabel *w,const QString &value,int width) {
    w->setText(w->fontMetrics().elidedText(value,Qt::ElideMiddle,width));
    w->setToolTip(value);
}
QWidget *scrollable(QWidget *content) {
    auto *s=new QScrollArea;
    s->setFrameShape(QFrame::NoFrame); s->setWidgetResizable(true); s->setWidget(content);
    return s;
}
QString fileFrom(const QMimeData *data) {
    if (!data->hasUrls() || data->urls().size()!=1) return {};
    QString path=data->urls().first().toLocalFile();
    return path.endsWith(".apk",Qt::CaseInsensitive)?path:QString();
}
QString activityName(const QString &name) {return name.section('/',-1).section('.',-1);}
QString modeLabel(Lab::AndroidMode mode) {
    return mode==Lab::AndroidMode::Light ? QString("Облегчённый") : QString("Совместимый");
}
}

LabWindow::LabWindow(QWidget *parent):QMainWindow(parent), android(new AndroidController(this)),
    store(new SessionStore(Lab::dataRoot(),this)) {
    setWindowTitle("DroidPulse   ·   Диагностика Android");
    setAcceptDrops(true);
    setMinimumSize(980,650);
    const auto area=screen()->availableGeometry().size();
    resize(qMin(1380, area.width()-40),qMin(910,area.height()-48));
    buildShell();
    bind();
    android->configure(cfg.sdk,cfg.avd,cfg.name);
    store->refreshLibrary();
    store->refreshSessions();
    refreshControls();
    refreshSettings();
    QTimer::singleShot(0,this,[this]{
        if (QFileInfo::exists(cfg.sdk+"/platform-tools/adb.exe")) android->refreshDevices();
        else notify("Подготовьте среду Android или выберите существующий SDK в настройках.");
    });
    auto *tick=new QTimer(this);
    connect(tick,&QTimer::timeout,this,[this]{
        if(!session.isEmpty()) {
            auto sec=elapsed.elapsed()/1000;
            timerLabel->setText(QString("%1:%2:%3").arg(sec/3600,2,10,QChar('0')).arg(sec/60%60,2,10,QChar('0')).arg(sec%60,2,10,QChar('0')));
        }
    });
    tick->start(1000);
}
LabWindow::~LabWindow() { endSession(); }
void LabWindow::checkForUpdates() { updates->checkOnStartup(); }
void LabWindow::firstLaunch(){
    QSettings prefs(Lab::dataRoot()+"/settings.ini",QSettings::IniFormat);
    if (prefs.value("android/setupOffered",false).toBool() ||
        SdkInstaller::missing(cfg.sdk,cfg.mode).isEmpty()) return;
    if (cfg.profileError().isEmpty() && QFileInfo::exists(cfg.avd+"/"+cfg.name+".ini")) return;
    prefs.setValue("android/setupOffered",true);
    prepareSdk();
}
void LabWindow::buildShell() {
    auto *root=new QWidget; root->setObjectName("shell"); setCentralWidget(root);
    auto *l=boxLayout<QVBoxLayout>(root,0,0,0);
    auto *top=frame("top");
    auto *row=boxLayout<QHBoxLayout>(top,21,0,4);
    auto *logo=label({}); logo->setPixmap(brand().pixmap(32,32)); row->addWidget(logo);
    auto *wordmark=label({},"brand");
    wordmark->setTextFormat(Qt::RichText);
    wordmark->setText("Droid<span style='color:#b13c1f'>Pulse</span>");
    wordmark->setAccessibleName("DroidPulse");
    row->addSpacing(4);row->addWidget(wordmark);row->addSpacing(23);
    auto *group=new QButtonGroup(this);
    const QStringList names={"Запуск","Библиотека","История","Настройки"};
    for (int i=0;i<names.size();i++) {
        auto *b=button(names[i]); b->setObjectName("nav"); b->setCheckable(true);
        group->addButton(b,i); row->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,i]{showPage(i);});
    }
    row->addStretch();
    journalBtn=button("Журнал","list"); journalBtn->setToolTip("Отдельное окно журнала  •  Ctrl+J");
    journalBtn->setShortcut(QKeySequence("Ctrl+J"));
    connect(journalBtn,&QPushButton::clicked,this,&LabWindow::toggleLog);
    row->addWidget(journalBtn);row->addSpacing(4);
    auto *open=button("Открыть APK","open");
    open->setShortcut(QKeySequence::Open);
    open->setToolTip("Открыть APK  •  Ctrl+O");
    connect(open,&QPushButton::clicked,this,&LabWindow::pickFile);
    row->addWidget(open); l->addWidget(top);
    log=new LogPanel;
    journalDialog=new QDialog(this);
    journalDialog->setWindowFlags(Qt::Window|Qt::WindowTitleHint|Qt::WindowSystemMenuHint|Qt::WindowCloseButtonHint|
                                  Qt::WindowMinMaxButtonsHint);
    journalDialog->setWindowTitle("Журнал  ·  DroidPulse");
    journalDialog->resize(qMin(width(),1140),qMin(height(),640));
    new QVBoxLayout(journalDialog);
    connect(journalDialog,&QDialog::finished,this,[this]{
        logLayout->insertWidget(0,log,1); log->show(); journalBtn->setText("Журнал");
    });
    pages=new QStackedWidget;
    pages->addWidget(buildOverview());
    pages->addWidget(buildList(false)); pages->addWidget(buildList(true));
    pages->addWidget(scrollable(buildSettings()));
    connect(pages,&QStackedWidget::currentChanged,this,[group](int i){group->button(i)->setChecked(true);});
    group->button(0)->setChecked(true); l->addWidget(pages,1);
    status=label("Готово к работе","caption"); status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    statusBar()->addWidget(status,1);
    statusBar()->addPermanentWidget(updates->actionButton());
    statusBar()->addPermanentWidget(label("DroidPulse    /    "+QCoreApplication::applicationVersion(),"caption"));
}

void LabWindow::toggleLog(){
    if(journalDialog->isVisible()) {journalDialog->close();return;}
    journalDialog->layout()->addWidget(log);
    log->show(); journalDialog->show(); journalBtn->setText("Вернуть журнал");
}

void LabWindow::showRecent(const QVariantList &items){
    while(auto *child=recents->takeAt(0)){
        if(child->widget()) child->widget()->deleteLater();
        delete child;
    }
    if(items.isEmpty()){
        auto *intro=label("Здесь сохранятся последние открытые APK.","caption");
        recents->addWidget(intro);recents->addStretch();return;
    }
    for(const auto &v:items.mid(0,4)){
        auto item=v.toMap();auto file=item.value("path").toString();
        QString name=item.value("label").toString();
        const auto info=item.value("package").toString();
        auto *b=button({}); b->setObjectName("recent");b->setMinimumHeight(53);
        b->setToolTip(QDir::toNativeSeparators(file).toHtmlEscaped());b->setAccessibleName(name);
        auto *line=boxLayout<QHBoxLayout>(b,4,0,13);
        auto *symbol=label({});symbol->setPixmap(icon("package","#9a442c").pixmap(25,25));
        line->addWidget(symbol);
        auto *title=label({},"subtitle");fit(title,name,190);line->addWidget(title);
        auto *version=label("v"+item.value("version").toString().left(14),"caption");line->addWidget(version);
        line->addStretch();
        auto *pkg=label({},"caption");fit(pkg,info,195);line->addWidget(pkg);
        line->addWidget(label("  →","subtitle"));
        for(auto *w:b->findChildren<QLabel *>()) w->setAttribute(Qt::WA_TransparentForMouseEvents);
        connect(b,&QPushButton::clicked,this,[this,file]{openApk(file);});
        recents->addWidget(b);
    }
    recents->addStretch();
}

QWidget *LabWindow::buildOverview() {
    auto *page=new QWidget; auto *main=boxLayout<QHBoxLayout>(page,0,0,0);
    fileView=new QStackedWidget;
    auto *start=new QWidget;start->setObjectName("page");
    auto *launch=boxLayout<QVBoxLayout>(start,38,27,10);
    launch->addStretch(1);
    launch->addWidget(label("РУЧНОЕ ТЕСТИРОВАНИЕ","eyebrow"));
    auto *heading=label("Откройте приложение","hero");
    launch->addWidget(heading);
    auto *intro=label("Перетащите APK в окно или выберите его на компьютере.","blurb");
    intro->setWordWrap(true);launch->addWidget(intro);launch->addSpacing(11);
    auto *buttons=new QHBoxLayout;buttons->setSpacing(15);
    auto *browse=button("Выбрать APK","open",true);browse->setMinimumHeight(24);
    buttons->addWidget(browse);buttons->addWidget(label("Ctrl + O","caption"));buttons->addStretch();
    connect(browse,&QPushButton::clicked,this,&LabWindow::pickFile);
    launch->addLayout(buttons);
    launch->addSpacing(31);
    auto *recentTitle=new QHBoxLayout;
    recentTitle->addWidget(label("Недавние приложения","subtitle"));recentTitle->addStretch();
    auto *seeAll=button("Все APK   →");seeAll->setObjectName("textButton");
    connect(seeAll,&QPushButton::clicked,this,[this]{showPage(1);});
    recentTitle->addWidget(seeAll);launch->addLayout(recentTitle);
    launch->addWidget(frame("rule"));
    recents=new QVBoxLayout; recents->setSpacing(0); launch->addLayout(recents);
    launch->addStretch(2);
    fileView->addWidget(scrollable(start));

    auto *work=new QWidget;
    auto *workspace=boxLayout<QVBoxLayout>(work,18,14,9);
    auto *appRow=new QHBoxLayout;appRow->setSpacing(11);
    fileIcon=label({});fileIcon->setFixedSize(46,46);appRow->addWidget(fileIcon);
    auto *titles=new QVBoxLayout;titles->setSpacing(1);
    apkName=label({},"title");packageLabel=label({},"caption");
    titles->addWidget(apkName);titles->addWidget(packageLabel);
    appRow->addLayout(titles,1);
    auto *info=button("Сведения","list");info->setToolTip("Сведения об APK, разрешения и компоненты");
    connect(info,&QPushButton::clicked,this,&LabWindow::showDetails);
    appRow->addWidget(info);
    dismissBtn=button("×");dismissBtn->setToolTip("Закрыть APK и вернуться к недавним приложениям");
    connect(dismissBtn,&QPushButton::clicked,this,&LabWindow::clearOverview);
    appRow->addWidget(dismissBtn);
    workspace->addLayout(appRow);
    fileSummary=label({},"caption");fileSummary->setWordWrap(true);workspace->addWidget(fileSummary);
    compat=label({},"caption");compat->setWordWrap(true);workspace->addWidget(compat);
    auto *actions=new QHBoxLayout;actions->setSpacing(6);
    runBtn=button("Установить и запустить","play",true);
    restartBtn=button({},"refresh"); restartBtn->setToolTip("Перезапустить приложение");
    stopBtn=button({},"stop"); stopBtn->setToolTip("Остановить приложение, оставив журнал открытым");
    rotateBtn=button({},"rotate");rotateBtn->setToolTip("Альбомная ориентация или автоповорот");
    captureBtn=button({},"camera");captureBtn->setToolTip("Сохранить снимок в сеансе");
    for(auto *b:{runBtn,restartBtn,stopBtn,rotateBtn,captureBtn})actions->addWidget(b);
    moreBtn=new QToolButton; moreBtn->setIcon(icon("menu"));
    moreBtn->setToolTip("Другие действия"); moreBtn->setPopupMode(QToolButton::InstantPopup);
    auto *menu=new QMenu(moreBtn);
    menu->addAction("Запустить уже установленное приложение",this,[this]{
        if (session.isEmpty()) beginSession();
        android->launch(apk.value("package").toString());
    });
    menu->addAction("Очистить данные приложения…",this,[this]{
        const auto pkg=apk.value("package").toString(), target=serial;
        if (QMessageBox::warning(this,"Очистка данных","Удалить все данные "+pkg+" на "+target+"?\nДействие необратимо.",
                 QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes && target==serial && pkg==apk.value("package").toString())
            android->clearData(pkg);
    });
    moreBtn->setMenu(menu); actions->addWidget(moreBtn);
    actions->addStretch();
    markBtn=button("Отметить проблему","mark");
    markBtn->setShortcut(QKeySequence("Ctrl+M")); markBtn->setToolTip("Снимок, комментарий и логи  •  Ctrl+M");
    actions->addWidget(markBtn);
    workspace->addLayout(actions);
    workspace->addWidget(frame("rule"));
    auto *sessionLine=new QHBoxLayout;
    sessionState=label("Нет активного сеанса","caption");timerLabel=label("00:00:00","clock");
    sessionLine->addWidget(timerLabel);sessionLine->addSpacing(8);sessionLine->addWidget(sessionState,1);
    exportBtn=button("Отчёт","save");endBtn=button("Завершить сеанс");
    sessionLine->addWidget(exportBtn);sessionLine->addWidget(endBtn);workspace->addLayout(sessionLine);
    logLayout=new QVBoxLayout;logLayout->setSpacing(0);logLayout->addWidget(log,1);
    auto *restore=button("Вернуть журнал в окно");
    connect(restore,&QPushButton::clicked,this,&LabWindow::toggleLog);
    logLayout->addWidget(restore,1,Qt::AlignCenter);restore->hide();
    connect(journalBtn,&QPushButton::clicked,this,[this,restore]{restore->setVisible(journalDialog->isVisible());});
    connect(journalDialog,&QDialog::finished,restore,&QWidget::hide);
    workspace->addLayout(logLayout,1);
    fileView->addWidget(work);
    main->addWidget(fileView,1);
    auto *slab=frame("slab"); slab->setMinimumWidth(288);slab->setMaximumWidth(322);
    auto *side=boxLayout<QVBoxLayout>(slab,20,23,10);
    side->addWidget(label("УСТРОЙСТВО","railOverline"));
    deviceName=label("Android 14","railTitle");side->addWidget(deviceName);
    hardware=label({},"caption");hardware->setWordWrap(true);side->addWidget(hardware);
    modeShortcut=button({});
    modeShortcut->setObjectName("modeShortcut");
    modeShortcut->setToolTip("Изменить режим эмулятора в настройках");
    connect(modeShortcut,&QPushButton::clicked,this,[this]{showPage(3);modePicker->setFocus();});
    side->addWidget(modeShortcut);
    illustration=new DeviceArt; side->addWidget(illustration,1);
    deviceLabel=label({},"railStatus");side->addWidget(deviceLabel);
    auto *target=new QHBoxLayout;
    devices=new QComboBox; devices->setMinimumWidth(140);devices->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    devices->setObjectName("devices");devices->setToolTip("Выберите устройство Android");
    devices->addItem("Нет устройства",QString());
    target->addWidget(devices,1);
    reloadBtn=button({});reloadBtn->setIcon(icon("refresh","#ffefe2"));reloadBtn->setToolTip("Обновить список устройств");
    connect(reloadBtn,&QPushButton::clicked,android,&AndroidController::refreshDevices);
    target->addWidget(reloadBtn);side->addLayout(target);
    emuBtn=button("Запустить эмулятор");emuBtn->setObjectName("light");emuBtn->setIcon(icon("play","#3b2338"));
    side->addWidget(emuBtn);
    helpText=label({},"caption");helpText->setWordWrap(true);side->addWidget(helpText);
    auto *cold=button("Полная загрузка Android");cold->setObjectName("subtle");
    cold->setToolTip("Запустить без восстановления снимка. Данные приложений сохранятся.");
    connect(cold,&QPushButton::clicked,this,[this]{startAndroid(true);});
    side->addWidget(cold);
    monitor=new QWidget;auto *meters=boxLayout<QVBoxLayout>(monitor,0,3,7);
    meters->addWidget(frame("rule"));meters->addSpacing(3);
    meters->addWidget(label("РЕСУРСЫ","railOverline"));
    auto *values=new QHBoxLayout;
    cpu=label("CPU   —");ram=label("PSS   —");
    cpu->setStyleSheet("color:#ffb98e; font-weight:600"); ram->setStyleSheet("color:#e0c3ff; font-weight:600");
    ram->setToolTip("Память приложения с учётом доли общих страниц");
    values->addWidget(cpu);values->addStretch();values->addWidget(ram);
    meters->addLayout(values);
    plot=new Plot;plot->setProperty("plum",true);
    plot->setToolTip("Последние 60 измерений. CPU и память имеют отдельные шкалы.");
    meters->addWidget(plot,1);
    peak=label("Пик PSS   —","caption"); activity=label("Activity    —","caption");pids=label("PID           —","caption");
    meters->addWidget(peak);meters->addWidget(activity);meters->addWidget(pids);
    side->addWidget(monitor,1);
    main->addWidget(slab);
    return page;
}

void LabWindow::clearOverview() {
    if(!session.isEmpty() || !pendingInstall.isEmpty()) return;
    currentPath.clear(); apk.clear();
    fileView->setCurrentIndex(0);refreshControls();
    notify("Готово к работе");
}

bool LabWindow::prepareSdk() {
    if(!session.isEmpty() || booting || !pendingInstall.isEmpty()) {
        notify("Завершите запуск или текущий сеанс.",true);return false;
    }
    const auto target=SetupDialog::managedSdk();
    auto next=cfg;
    if (!SdkInstaller::missing(target,next.mode).isEmpty()) {
        SetupDialog dialog(target,next.mode,this);
        if (dialog.exec()!=QDialog::Accepted) return false;
        next.setMode(dialog.selectedMode());
    }
    next.sdk=target;
    const auto err=next.createProfile();
    if(!err.isEmpty()){refreshSettings();refreshControls();notify(err,true);return false;}
    applyConfig(next);
    notify("Среда Android готова"); return true;
}
void LabWindow::startAndroid(bool cold) {
    if(booting || !session.isEmpty() || !pendingInstall.isEmpty())return;
    if(!cfg.profileError().isEmpty() && !SdkInstaller::missing(cfg.sdk,cfg.mode).isEmpty() && !prepareSdk()) return;
    auto err=cfg.createProfile();
    if(!err.isEmpty()){showPage(3); notify(err,true);return;}
    booting=true;refreshControls();android->startEmulator(cold);
}



QWidget *LabWindow::buildList(bool history) {
    auto *w=new QWidget; auto *l=boxLayout<QVBoxLayout>(w,32,28,14);
    auto *top=new QHBoxLayout;
    top->addWidget(label(history?"История сеансов":"Библиотека APK","title"));
    top->addStretch();
    auto *view=button(history?"Просмотреть":"Открыть файл",history?"history":"open");
    auto *save=button("Экспорт","save");
    auto *table=new QTableWidget;
    table->setObjectName(history?"sessions":"library");
    if (history) sessions=table;
    else library=table;
    const QStringList headers=history ? QStringList{"Приложение","Версия","Устройство","Начало","Длительность"}
                                      : QStringList{"Приложение","Версия","Пакет","Путь к APK"};
    table->setColumnCount(headers.size()); table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true); table->setShowGrid(false);
    table->verticalHeader()->hide(); table->verticalHeader()->setDefaultSectionSize(34);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setColumnWidth(0,200); table->setColumnWidth(1,90); table->setColumnWidth(2,175);
    if(history) table->setColumnWidth(3,175);
    top->addWidget(view);
    if(history) top->addWidget(save); else delete save;
    l->addLayout(top);
    l->addWidget(label(history?"Двойной щелчок открывает сохранённый журнал и отметки.":"Файлы открываются по исходному пути. Чтобы добавить APK, перетащите его в окно.","caption"));
    l->addWidget(table,1);
    auto select=[this,history,table]{
        if (table->currentRow()<0) { notify("Сначала выберите строку."); return; }
        auto item=table->item(table->currentRow(),0)->data(Qt::UserRole).toMap();
        if(history) {
            reviewId=item.value("id").toString();
            if(reviewId==session) log->flush();
            store->loadSession(reviewId);
        } else openApk(item.value("path").toString());
    };
    connect(table,&QTableWidget::cellDoubleClicked,this,select);
    connect(view,&QPushButton::clicked,this,select);
    if(history) connect(save,&QPushButton::clicked,this,[this,table]{
        if(table->currentRow()<0) return notify("Выберите сеанс для экспорта.");
        exportReport(table->item(table->currentRow(),0)->data(Qt::UserRole).toMap().value("id").toString());
    });
    return w;
}

QWidget *LabWindow::buildSettings() {
    auto *w=new QWidget;
    auto *l=boxLayout<QVBoxLayout>(w,36,25,14);
    l->addWidget(label("Режим эмулятора","title"));
    modePicker=SetupDialog::modePicker(cfg.mode);
    modePicker->setMaximumWidth(460);
    l->addWidget(modePicker);
    modeHelp=label({},"caption");modeHelp->setWordWrap(true);l->addWidget(modeHelp);
    l->addWidget(frame("rule"));
    l->addWidget(label("Параметры Android","subtitle"));
    auto *form=new QGridLayout;
    auto directory=[this,form](int row,const QString &text,const QString &value) {
        auto *e=new QLineEdit(QDir::toNativeSeparators(value));
        auto *b=button({},"open");
        connect(b,&QPushButton::clicked,this,[this,e]{
            QString dir=QFileDialog::getExistingDirectory(this,"Выбор папки",e->text());
            if (!dir.isEmpty()) e->setText(QDir::toNativeSeparators(dir));
        });
        form->addWidget(label(text),row,0); form->addWidget(e,row,1); form->addWidget(b,row,2);
        return e;
    };
    sdkPath=directory(0,"Android SDK",cfg.sdk); avdPath=directory(1,"Папка AVD",cfg.avd);
    profile=new QLineEdit(cfg.name);
    profile->setObjectName("profileName");
    form->addWidget(label("Имя AVD"),2,0); form->addWidget(profile,2,1);
    l->addLayout(form);
    envSummary=label({},"caption"); envSummary->setWordWrap(true); l->addWidget(envSummary);
    auto *buttons=new QHBoxLayout;
    auto *save=button("Применить","settings",true);
    auto *probe=button("Проверить WHPX");
    auto *data=button("Открыть данные","open");
    setupBtn=button("Установить Android","save",true);
    connect(setupBtn,&QPushButton::clicked,this,[this]{prepareSdk();});
    buttons->addWidget(setupBtn);buttons->addWidget(save); buttons->addWidget(probe); buttons->addWidget(data); buttons->addStretch();
    l->addLayout(buttons);
    auto *instructions=label("Выбор режима сохраняется сразу. Для изменения путей или имени профиля нажмите «Применить». Если другой эмулятор уже открыт, закройте его окно, чтобы освободить ресурсы.","caption");
    instructions->setWordWrap(true);
    l->addWidget(instructions);
    l->addWidget(frame("rule"));
    updates=new UpdatesPanel([this]{
        return session.isEmpty() && pendingInstall.isEmpty() && !booting && pendingShots.isEmpty();
    },w);
    l->addWidget(updates);
    l->addStretch();
    connect(modePicker,&QComboBox::currentIndexChanged,this,[this]{
        const auto mode=Lab::AndroidMode(modePicker->currentData().toInt());
        if(mode==cfg.mode) return;
        if(!session.isEmpty() || booting || !pendingInstall.isEmpty()) {
            refreshSettings();return notify("Завершите запуск или текущий сеанс перед сменой режима.",true);
        }
        if(profile->text().trimmed()!=cfg.name || QDir::fromNativeSeparators(sdkPath->text().trimmed())!=cfg.sdk ||
            QDir::fromNativeSeparators(avdPath->text().trimmed())!=cfg.avd) {
            refreshSettings();return notify("Примените изменения путей и имени профиля перед сменой режима.",true);
        }
        auto next=cfg;
        next.setMode(mode);
        applyConfig(next);
        notify(modeLabel(mode)+" режим выбран. "+(setupBtn->isHidden()?QString("Откройте вкладку «Запуск»."):QString("Установите недостающие компоненты Android.")));
    });
    connect(save,&QPushButton::clicked,this,[this]{
        if (!session.isEmpty() || booting || !pendingInstall.isEmpty()) return notify("Перед сменой настроек завершите сеанс.",true);
        auto next=cfg;
        next.sdk=QDir::fromNativeSeparators(sdkPath->text().trimmed());
        next.avd=QDir::fromNativeSeparators(avdPath->text().trimmed());
        next.name=profile->text().trimmed();
        if (!QDir::isAbsolutePath(next.sdk) || !QDir::isAbsolutePath(next.avd) || next.name.isEmpty())
            return notify("Нужны полные пути и имя профиля.",true);
        const auto other=next.mode==Lab::AndroidMode::Light?next.compatibleName:next.lightName;
        if(next.name.compare(other,Qt::CaseInsensitive)==0)
            return notify("Укажите отдельное имя AVD для каждого режима.",true);
        if(QFileInfo::exists(next.avd+"/"+next.name+".ini") && !next.profileError().isEmpty())
            return notify(next.profileError(),true);
        applyConfig(next); notify("Настройки сохранены");
    });
    connect(probe,&QPushButton::clicked,android,&AndroidController::checkAcceleration);
    connect(data,&QPushButton::clicked,this,[]{QDesktopServices::openUrl(QUrl::fromLocalFile(Lab::dataRoot()));});
    return w;
}

void LabWindow::applyConfig(const Lab::Config &next) {
    cfg=next;
    cfg.save();
    sdkPath->setText(QDir::toNativeSeparators(cfg.sdk));
    avdPath->setText(QDir::toNativeSeparators(cfg.avd));
    profile->setText(cfg.name);
    selectDevice({});
    {
        QSignalBlocker blocker(devices);
        devices->clear();
        devices->addItem("Нет устройства",QString());
    }
    android->configure(cfg.sdk,cfg.avd,cfg.name);
    refreshSettings();
    refreshControls();
    if(QFileInfo::exists(cfg.sdk+"/platform-tools/adb.exe")) android->refreshDevices();
}

void LabWindow::refreshSettings() {
    QSignalBlocker blocker(modePicker);
    modePicker->setCurrentIndex(modePicker->findData(int(cfg.mode)));
    const bool light=cfg.mode==Lab::AndroidMode::Light;
    modeHelp->setText((light?QString("Android 14 для x86_64. Вход через Google, карты и уведомления некоторых приложений могут не работать."):
        QString("Android 14 для x86_64 и arm64-v8a с сервисами Google. Магазин Google Play не входит в образ."))+
        "\nУ каждого режима свой телефон, свои приложения и данные. История проверок общая.");
    setupBtn->setVisible(!SdkInstaller::missing(cfg.sdk,cfg.mode).isEmpty());
    auto exists=[](bool ok){return ok?QString("есть"):QString("нет");};
    QDir bt(cfg.sdk+"/build-tools"); bool aapt=false;
    for(const auto &d:bt.entryList(QDir::Dirs|QDir::NoDotAndDotDot)) aapt|=QFileInfo::exists(bt.filePath(d+"/aapt2.exe"));
    envSummary->setText(QString("ADB — %1     •     AAPT2 — %2     •     Эмулятор — %3     •     Образ API 34 — %4\nДанные и журналы в %5")
      .arg(exists(QFileInfo::exists(cfg.sdk+"/platform-tools/adb.exe")),exists(aapt),
           exists(QFileInfo::exists(cfg.sdk+"/emulator/emulator.exe")),exists(QFileInfo::exists(cfg.imageDir()+"/system.img")),
           QDir::toNativeSeparators(Lab::dataRoot())));
}

void LabWindow::fillTable(bool history,const QVariantList &items) {
    auto *table=history?sessions:library;
    table->setRowCount(0);table->setRowCount(items.size());
    int r=0;
    for(const auto &v:items) {
        auto row=v.toMap();
        QStringList cells{row.value("label").toString(),row.value("version").toString()};
        if (history) {
            auto start=row.value("start").toLongLong(),end=row.value("end").toLongLong();
            auto dur=qMax(0LL,(end-start)/1000);
            cells<<row.value("device").toString()<<Lab::clockText(start)
                 <<(end?QString("%1 мин %2 с").arg(dur/60).arg(dur%60):row.value("id").toString()==session?"Идёт запись":"Прерван");
        } else cells<<row.value("package").toString()<<QDir::toNativeSeparators(row.value("path").toString());
        int col=0;
        for(const auto &s:cells) {
            auto *item=new QTableWidgetItem(s); item->setToolTip(s.toHtmlEscaped());
            if(!col) item->setData(Qt::UserRole,row);
            table->setItem(r,col++,item);
        }
        ++r;
    }
    if (r) table->selectRow(0);
}

void LabWindow::bind() {
    connect(android,&AndroidController::message,this,&LabWindow::notify);
    connect(store,&SessionStore::message,this,&LabWindow::notify);
    connect(store,&SessionStore::libraryReady,this,[this](const QVariantList &rows){fillTable(false,rows);showRecent(rows);});
    connect(store,&SessionStore::sessionsReady,this,[this](const QVariantList &rows){fillTable(true,rows);});
    connect(store,&SessionStore::sessionReady,this,&LabWindow::review);
    connect(android,&AndroidController::logLine,log,&LogPanel::appendLine);
    connect(android,&AndroidController::metrics,this,&LabWindow::updateMetrics);
    connect(log,&LogPanel::recordsReady,this,[this](const QVariantList &rows){
        if(!session.isEmpty()) store->addLogs(session,rows);
    });
    connect(log,&LogPanel::issueFound,this,[this](const QString &msg){
        status->setStyleSheet("color:#912f1f"); status->setText("Диагностика    "+msg);
        status->setToolTip(msg.toHtmlEscaped());
    });
    connect(android,&AndroidController::deviceInfo,this,[this](const QString &target,int api,const QString &abi){
        if (target!=serial) return;
        deviceApi=api; deviceAbi=abi;
        refreshControls();
    });
    connect(android,&AndroidController::devicesChanged,this,[this](const QStringList &items){
        QSignalBlocker blocker(devices);
        devices->clear();
        devices->addItem(items.isEmpty()?"Нет устройства":"Выберите устройство",QString());
        int match=0;
        for(const auto &id:items) {
            const auto avd=android->deviceAvd(id);
            QString display=avd;
            if(avd=="APK_Lab_34_AOSP") display="AOSP";
            if(avd=="APK_Lab_34") display="Google";
            devices->addItem(display.isEmpty()?id:id+"  ·  "+display,id);
            devices->setItemData(devices->count()-1,avd,Qt::ToolTipRole);
            if(avd==cfg.name && !avd.isEmpty()) match=devices->count()-1;
        }
        int idx=serial.isEmpty()?0:devices->findData(serial);
        // Android may reuse the same serial for a different virtual phone.
        if(idx<0 || (!selectedAvd.isEmpty() && android->deviceAvd(serial)!=selectedAvd)) idx=0;
        if(!idx && serial.isEmpty() && !booting && cfg.profileError().isEmpty()) idx=match;
        devices->setCurrentIndex(idx);
        selectDevice(devices->currentData().toString());
        refreshControls();
    });
    connect(devices,&QComboBox::currentIndexChanged,this,[this]{selectDevice(devices->currentData().toString());});
    connect(emuBtn,&QPushButton::clicked,this,[this]{startAndroid();});
    connect(android,&AndroidController::emulatorFailed,this,[this]{booting=false;refreshControls();});
    connect(android,&AndroidController::emulatorReady,this,[this](const QString &target){
        booting=false;
        if(!target.isEmpty() && devices->findData(target)>0 && session.isEmpty())
            devices->setCurrentIndex(devices->findData(target));
        refreshControls();
    });
    connect(android,&AndroidController::analyzed,this,[this](const QString &path,QVariantMap info){
        if (path!=currentPath) return;
        if (info.isEmpty()) {currentPath.clear(); fileView->setCurrentIndex(0); refreshControls(); return;}
        if (info.value("label").toString().trimmed().isEmpty()) info["label"]=info.value("package");
        apk=info; showAnalysis(info); store->saveApk(path,info);
        refreshControls(); notify("APK открыт. "+QDir::toNativeSeparators(path));
        auto *watch=new QFutureWatcher<QVariantMap>(this);
        connect(watch,&QFutureWatcher<QVariantMap>::finished,this,[watch,this,path]{
            if (path==currentPath && !apk.isEmpty()) apk.insert(watch->result());
            watch->deleteLater();
        });
        watch->setFuture(QtConcurrent::run(Lab::fingerprint,path));
    });
    connect(runBtn,&QPushButton::clicked,this,&LabWindow::installAndRun);
    connect(android,&AndroidController::installed,this,[this](const QString &path,bool ok){
        if(pendingInstall!=path || path!=currentPath) return;
        pendingInstall.clear();
        if(!ok) { endSession();refreshControls();return; }
        android->launch(apk.value("package").toString()); refreshControls();
    });
    connect(restartBtn,&QPushButton::clicked,this,[this]{android->restart(apk.value("package").toString());});
    connect(stopBtn,&QPushButton::clicked,this,[this]{android->stop(apk.value("package").toString());});
    connect(rotateBtn,&QPushButton::clicked,android,&AndroidController::rotate);
    connect(endBtn,&QPushButton::clicked,this,&LabWindow::endSession);
    connect(exportBtn,&QPushButton::clicked,this,[this]{exportReport(session);});
    connect(markBtn,&QPushButton::clicked,this,[this]{mark(true);});
    connect(captureBtn,&QPushButton::clicked,this,[this]{mark(false);});
    connect(android,&AndroidController::screenshotReady,this,[this](const QString &path,bool ok){
        if (pendingShots.value(path).value("editing").toBool()) {
            pendingShots[path]["finished"]=true;
            pendingShots[path]["ok"]=ok;
            return;
        }
        auto entry=pendingShots.take(path);
        if(entry.isEmpty()) return;
        store->addMark(entry.value("id").toString(),entry.value("ts").toLongLong(),entry.value("note").toString(),
                       ok?path:QString(),entry.value("metrics").toMap());
        notify(ok?"Отметка и снимок сохранены.":"Отметка сохранена без снимка.",!ok);
    });
}

void LabWindow::showPage(int index) {
    if(index==1) store->refreshLibrary();
    if(index==2) store->refreshSessions();
    if(index==3) refreshSettings();
    pages->setCurrentIndex(index);
}
void LabWindow::notify(const QString &text,bool error) {
    status->setStyleSheet(error?"color:#a8301a":"color:#6b5b6d");
    status->setText(text.simplified()); status->setToolTip(text.toHtmlEscaped());
    if(!text.startsWith("История DroidPulse.")) log->addEvent(text,error);
}
void LabWindow::refreshControls() {
    bool connected=!serial.isEmpty(), busy=!pendingInstall.isEmpty(),live=!session.isEmpty();
    const bool ready=connected&&!busy&&!booting&&!apk.isEmpty();
    const bool configured=cfg.profileError().isEmpty();
    const bool hasFile=!apk.isEmpty();
    const bool showSetup=!configured&&!SdkInstaller::missing(cfg.sdk,cfg.mode).isEmpty();
    modePicker->setEnabled(!busy && !live && !booting);
    setupBtn->setEnabled(!busy && !live && !booting);
    monitor->setVisible(hasFile);
    illustration->setVisible(!hasFile);
    devices->setEnabled(!busy && !live && !booting);
    reloadBtn->setEnabled(!busy&&!booting);
    dismissBtn->setEnabled(!live&&!busy);
    runBtn->setEnabled(ready&&!live);
    runBtn->setToolTip(!connected?"Сначала запустите эмулятор или выберите устройство":live?"Завершите текущий сеанс для новой установки":"Установить с сохранением данных");
    moreBtn->setEnabled(ready);
    restartBtn->setEnabled(ready&&live);stopBtn->setEnabled(ready&&live);
    rotateBtn->setEnabled(connected&&!busy&&!booting);
    captureBtn->setEnabled(live&&!busy);markBtn->setEnabled(live&&!busy);
    exportBtn->setEnabled(live);endBtn->setEnabled(live&&!busy);
    sessionState->setText(live?"●  Идёт запись":"Запись остановлена");
    sessionState->setStyleSheet(live?"color:#af311a":"color:#756978");
    const auto avd=android->deviceAvd(serial);
    const bool external=connected && (avd.isEmpty() || avd!=cfg.name);
    deviceName->setText(connected&&deviceApi?"Android   /   API "+QString::number(deviceApi):external?"Устройство":"Android 14");
    fit(hardware,external?(avd.isEmpty()?serial:avd):cfg.name,228);
    if(!external) hardware->setToolTip(cfg.name+"\n"+QDir::toNativeSeparators(cfg.avd));
    modeShortcut->setText(external?"Настройки эмулятора   ›":modeLabel(cfg.mode)+"   ›");
    modeShortcut->setToolTip(external?"Настроить эмулятор":cfg.mode==Lab::AndroidMode::Light?
        "AOSP без сервисов Google. Изменить режим":"С сервисами Google. Изменить режим");
    auto *cold=findChild<QPushButton *>("subtle");
    if (cold) cold->setVisible(!booting&&!connected&&!live&&!showSetup);
    emuBtn->setVisible(!connected||booting);
    emuBtn->setEnabled(!booting&&!busy&&!live);
    emuBtn->setText(booting?"Загрузка Android…":showSetup?"Установить Android":"Запустить эмулятор");
    deviceLabel->setText(booting?"Подключение…":connected?"●   Подключено":showSetup?"Требуется установка":"○   Не подключено");
    helpText->setText(booting?"Ожидаем готовности Android. Первый запуск занимает больше времени.":
        connected?"Управляйте приложением в окне телефона.":showSetup?
        "Компоненты загрузятся с серверов Google после принятия лицензии.":
        "Эмулятор откроется в отдельном окне. При повторном запуске доступен Quick Boot.");
    if (!hasFile) return;
    QString msg;
    const auto abi=apk.value("abi").toString().split(QRegularExpression("[,\\s]+"),Qt::SkipEmptyParts);
    const bool suggestCompatible=cfg.mode==Lab::AndroidMode::Light && !external &&
        abi.contains("arm64-v8a") && !abi.contains("x86_64");
    if(!connected && suggestCompatible) msg="Для этого APK с ARM64 выберите «Совместимый» в настройках.";
    else if(!connected) msg="Выберите устройство или запустите эмулятор.";
    else if(deviceApi>0 && apk.value("minSdk").toInt()>deviceApi) msg="Требуется более новая версия Android.";
    else if (!deviceAbi.isEmpty()&&!abi.isEmpty()) {
        bool match=false;
        for (const auto &a:deviceAbi.split(',')) if (abi.contains(a.trimmed())) match=true;
        if(!match) msg=suggestCompatible?"Для этого APK с ARM64 выберите «Совместимый» в настройках.":
            "Архитектура библиотек APK может не поддерживаться.";
    }
    compat->setText(msg.isEmpty()?(deviceApi?QString("Устройство   •   Android API %1").arg(deviceApi):"Устройство выбрано"):msg);
    compat->setStyleSheet(msg.isEmpty()?"color:#6b4c71":"color:#9e3b21");
}
void LabWindow::selectDevice(const QString &id) {
    if (serial==id) return;
    endSession();
    serial=id; selectedAvd=android->deviceAvd(id);
    deviceApi=0; deviceAbi.clear();pendingInstall.clear();
    android->selectDevice(serial);
    refreshControls();
    if (!id.isEmpty()) android->checkDevice();
}
void LabWindow::dragEnterEvent(QDragEnterEvent *e) {
    if (!fileFrom(e->mimeData()).isEmpty()) e->acceptProposedAction();
}
void LabWindow::dropEvent(QDropEvent *e) {
    const auto path=fileFrom(e->mimeData());
    if (!path.isEmpty()) {openApk(path);e->acceptProposedAction();}
}
void LabWindow::pickFile() {
    auto path=QFileDialog::getOpenFileName(this,"Выберите приложение Android",{},"Android (*.apk)");
    if(!path.isEmpty()) openApk(path);
}
void LabWindow::openApk(const QString &path) {
    if(!pendingInstall.isEmpty()) return notify("Дождитесь завершения установки.",true);
    if(!QFileInfo(path).isFile() || !path.endsWith(".apk",Qt::CaseInsensitive))
        return notify("Не найден файл APK. "+path,true);
    if(!session.isEmpty() && QMessageBox::question(this,"Смена APK","Завершить текущий сеанс и открыть другой APK?",
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QDir tools(cfg.sdk+"/build-tools");
    bool parser=false;
    for (const auto &v:tools.entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        parser|=QFileInfo::exists(tools.filePath(v+"/aapt2.exe"));
    endSession();showPage(0);
    if(!parser && !prepareSdk()) return;
    currentPath=QFileInfo(path).absoluteFilePath(); apk.clear();
    fileView->setCurrentIndex(0);
    refreshControls();
    notify("Чтение манифеста "+QFileInfo(path).fileName()+"…");
    android->analyze(currentPath);
}
void LabWindow::showAnalysis(const QVariantMap &info) {
    fileView->setCurrentIndex(1);
    fit(apkName,info.value("label").toString(),285);
    fit(packageLabel,info.value("package").toString(),280);
    QPixmap px; px.loadFromData(info.value("icon").toByteArray());
    if (px.isNull()) px=icon("package","#ad4025").pixmap(46,46);
    fileIcon->setPixmap(px.scaled(46,46,Qt::KeepAspectRatio,Qt::SmoothTransformation));
    auto abi=info.value("abi").toString();
    fileSummary->setText(QString("v%1    •    %2    •    API %3+    •    %4")
        .arg(info.value("version").toString().left(24),Lab::prettySize(info.value("size").toLongLong()),
             info.value("minSdk").toString(),abi.isEmpty()?"Без ограничений по ABI":abi.left(50)));
}
void LabWindow::showDetails() {
    QDialog d(this); d.setWindowTitle("Сведения об APK"); d.resize(710,480);
    auto *l=new QVBoxLayout(&d);
    auto *tabs=new QTabWidget;
    auto add=[tabs](const QString &title,const QString &text){
        auto *box=new QPlainTextEdit; box->setReadOnly(true); box->setPlainText(text.isEmpty()?"Нет данных":text);
        tabs->addTab(box,title);
    };
    QStringList lines={"Файл    "+QDir::toNativeSeparators(currentPath),"Размер    "+Lab::prettySize(apk.value("size").toLongLong())};
    const QList<QPair<QString,QString>> keys={{"Название","label"},{"Пакет","package"},{"Версия","version"},
        {"Номер сборки","versionCode"},{"Минимальный API","minSdk"},{"Целевой API","targetSdk"},
        {"Архитектуры","abi"},{"Точка входа","launcher"},{"SHA-256","sha256"}};
    for (const auto &[title,key]:keys) {
        auto value=apk.value(key).toString();
        lines<<title+"    "+(value.isEmpty()?"—":value);
    }
    add("Сводка",lines.join("\n\n"));
    add("Разрешения",apk.value("permissions").toStringList().join('\n'));
    add("Компоненты",apk.value("components").toStringList().join('\n'));
    add("Библиотеки",apk.value("nativeLibs").toStringList().join('\n'));
    l->addWidget(tabs); d.exec();
}

void LabWindow::installAndRun() {
    if (serial.isEmpty() || apk.isEmpty() || !pendingInstall.isEmpty()) return;
    pendingInstall=currentPath; beginSession(); android->install(currentPath);
}
void LabWindow::beginSession() {
    if(!session.isEmpty()) return;
    auto pkg=apk.value("package").toString();
    log->reset(pkg);
    latest.clear(); samples.clear(); maxRam=-1; plot->updateData({});
    cpu->setText("CPU   —"); ram->setText("PSS   —");peak->setText("Пик PSS   —");
    pids->setText("PID           —");activity->setText("Activity    —");
    timerLabel->setText("00:00:00");elapsed.start();
    session=store->startSession(pkg,apk.value("label").toString(),apk.value("version").toString(),serial);
    refreshControls();
    auto target=serial;
    if(!selectedAvd.isEmpty()) target+="  ·  "+selectedAvd;
    if(selectedAvd==cfg.name && !selectedAvd.isEmpty()) target+="  ·  "+modeLabel(cfg.mode);
    notify("Начат сеанс "+pkg+" на "+target);
    android->beginMonitor(pkg);
}
void LabWindow::endSession() {
    if(session.isEmpty()) return;
    android->endMonitor();
    log->addEvent("Сеанс завершён");
    log->flush();store->finishSession(session);
    session.clear(); refreshControls();
}
void LabWindow::updateMetrics(QVariantMap data) {
    if (session.isEmpty()) return;
    data["ts"]=QDateTime::currentMSecsSinceEpoch();
    const auto ids=data.value("pids").toStringList();
    log->setPids(ids);
    pids->setText("PID           "+(ids.isEmpty()?QString("—"):ids.join(", ").left(24)));
    auto name=data.value("activity").toString();
    fit(activity,"Activity    "+(name.isEmpty()?QString("—"):activityName(name)),232);
    activity->setToolTip(name.toHtmlEscaped());
    auto c=data.value("cpu",-1).toDouble(),r=data.value("ram",-1).toDouble();
    if (r>=0) maxRam=qMax(r,maxRam);
    const bool avg=data.value("cpuAverage").toBool();
    cpu->setText(c<0?"CPU   —":QString(avg?"CPU ср.  %1 %":"CPU  %1 %").arg(c,0,'f',1));
    cpu->setToolTip(avg?"Средняя загрузка с начала работы процессов (ps)":"Загрузка процессора по dumpsys cpuinfo");
    ram->setText(r<0?"PSS   —":QString("PSS  %1 МиБ").arg(qRound(r)));
    peak->setText(maxRam<0?"Пик PSS   —":QString("Пик PSS   %1 МиБ").arg(qRound(maxRam)));
    latest=data;
    samples.append(data); if(samples.size()>60) samples.removeFirst();
    plot->updateData(samples);
    store->addMetrics(session,data);
}
void LabWindow::mark(bool prompt) {
    if(session.isEmpty()) return;
    const auto stamp=QDateTime::currentMSecsSinceEpoch();
    const auto id=session;
    const auto snapshot=latest;
    const auto dir=Lab::dataRoot()+"/screens/"+id;
    const auto path=dir+"/"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
    const bool ready=QDir().mkpath(dir);
    // Capture before the note dialog so the evidence reflects the click, not the end of typing.
    if(ready) {
        pendingShots.insert(path,{{"editing",prompt},{"id",id},{"ts",stamp},{"note",prompt?"Проблема":"Снимок экрана"},{"metrics",snapshot}});
        android->screenshot(path);
    } else if(!prompt) store->addMark(id,stamp,"Снимок недоступен",{},snapshot);
    if(prompt) {
        QString note=QInputDialog::getMultiLineText(this,"Проблема отмечена","Комментарий к отметке (необязательно)");
        note=note.trimmed().isEmpty()?QString("Проблема"):note.trimmed();
        if (!ready) store->addMark(id,stamp,note,{},snapshot);
        else if(pendingShots.value(path).value("finished").toBool()) {
            const bool ok=pendingShots.take(path).value("ok").toBool();
            store->addMark(id,stamp,note,ok?path:QString(),snapshot);
            notify(ok?"Отметка и снимок сохранены.":"Отметка сохранена без снимка.",!ok);
        } else {
            pendingShots[path]["note"]=note;
            pendingShots[path]["editing"]=false;
        }
        log->addEvent("Отметка. "+note);
    }
}
void LabWindow::closeEvent(QCloseEvent *e) {
    if(updates->installing()) {e->ignore();return;}
    if(!pendingShots.isEmpty()) {notify("Дождитесь сохранения снимка.");e->ignore();return;}
    endSession();
    e->accept();
}
void LabWindow::exportReport(const QString &id) {
    if(id.isEmpty()) return;
    QString target=id;
    if(QMessageBox::question(this,"Экспорт сеанса","Отчёт может содержать персональные данные из журналов и снимков экрана. Проверьте его перед передачей другим людям.\n\nСохранить отчёт?",
       QMessageBox::Yes|QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QString filter="Архив (*.zip)";
    auto file=QFileDialog::getSaveFileName(this,"Сохранить отчёт","DroidPulse-"+target.left(8),
        "Архив (*.zip);;Веб-страница (*.html);;Данные (*.json);;Журнал (*.txt)",&filter);
    if(file.isEmpty())return;
    if(QFileInfo(file).suffix().isEmpty()) file+=filter.section('*',1).section(')',0,0);
    if(target==session) log->flush();
    store->exportSession(target,file);
}


void LabWindow::review(const QString &id,const QVariantList &logs,const QVariantList &values,const QVariantList &marks) {
    if(reviewId!=id) return;
    reviewId.clear();
    auto *d=new QDialog(this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle("Просмотр сеанса   /   "+id.left(8));
    d->resize(qMin(width(),1180),qMin(height(),790));
    auto *l=boxLayout<QVBoxLayout>(d,14,12);
    auto *top=new QHBoxLayout;
    auto *summary=label(QString("Записей в выборке   %1     •     Измерений   %2     •     Отметок   %3")
                         .arg(logs.size()).arg(values.size()).arg(marks.size()),"subtitle");
    top->addWidget(summary); top->addStretch();
    auto *save=button("Экспорт","save");
    connect(save,&QPushButton::clicked,this,[this,id]{exportReport(id);});
    top->addWidget(save); l->addLayout(top);
    auto *tabs=new QTabWidget; l->addWidget(tabs,1);
    auto *panel=new LogPanel; panel->loadHistory(logs);
    tabs->addTab(panel,"Журнал");
    auto *metricsPage=new QWidget;
    auto *vl=boxLayout<QVBoxLayout>(metricsPage,4,8);
    auto *chart=new Plot; chart->updateData(values);chart->setMaximumHeight(130);
    vl->addWidget(label("CPU и PSS   /   Последние 60 измерений","caption"));
    vl->addWidget(chart);
    auto *grid=new QTableWidget(values.size(),5);
    grid->setHorizontalHeaderLabels({"Время","CPU, %","PSS, МиБ","PID","Activity"});
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid->setColumnWidth(0,175);grid->horizontalHeader()->setStretchLastSection(true);
    int r=0;
    for(const auto &value:values) {
        auto m=value.toMap(); int c=0;
        for(const auto &field:QStringList{Lab::clockText(m.value("ts").toLongLong()),m.value("cpu","—").toString(),
             m.value("ram","—").toString(),m.value("pids").toStringList().join(", "),m.value("activity").toString()})
            grid->setItem(r,c++,new QTableWidgetItem(field));
        ++r;
    }
    vl->addWidget(grid,1); tabs->addTab(metricsPage,"Ресурсы");
    auto *markPage=new QWidget;
    auto *hl=boxLayout<QHBoxLayout>(markPage,4,8);
    auto *box=new QListWidget;
    box->setMaximumWidth(255);
    auto *context=new QPlainTextEdit; context->setReadOnly(true);
    auto *preview=label({}); preview->setFixedWidth(245);
    auto *side=new QVBoxLayout;side->addWidget(box);
    auto *openShot=button("Открыть снимок","camera"); openShot->setEnabled(false);side->addWidget(openShot);
    hl->addLayout(side);hl->addWidget(context,1);hl->addWidget(preview);
    tabs->addTab(markPage,"Отметки");
    for (const auto &v:marks) {
        auto item=v.toMap();
        box->addItem(Lab::clockText(item.value("ts").toLongLong())+"\n"+item.value("note").toString().simplified().left(28));
    }
    connect(box,&QListWidget::currentRowChanged,d,[marks,logs,preview,context,openShot](int row){
        if(row<0 || row>=marks.size()) return;
        auto mark=marks.at(row).toMap();
        auto ts=mark.value("ts").toLongLong();
        auto m=mark.value("metrics").toMap();
        QString text=mark.value("note").toString()+"\n\n"+m.value("activity").toString()+
            "\nCPU   "+m.value("cpu","—").toString()+" %     PSS   "+m.value("ram","—").toString()+" МиБ\n\nКонтекст за 30 с до отметки и 10 с после\n";
        for(const auto &v:logs) {
            auto line=v.toMap(); auto delta=line.value("ts").toLongLong()-ts;
            if(delta>=-30000 && delta<=10000)
                text+=QString("\n%1 с   %2  %3    %4").arg(delta/1000.,0,'f',2).arg(line.value("level").toString(),
                        line.value("tag").toString(),line.value("text").toString());
        }
        context->setPlainText(text);
        auto file=mark.value("screenshot").toString();
        QPixmap pix;
        if(!file.isEmpty()) pix.load(file,"PNG");
        openShot->setEnabled(!pix.isNull());openShot->setProperty("file",file);
        if(pix.isNull()) preview->setText("Снимок недоступен");
        else preview->setPixmap(pix.scaled(240,420,Qt::KeepAspectRatio,Qt::SmoothTransformation));
    });
    connect(openShot,&QPushButton::clicked,d,[d,openShot]{
        auto *full=new QDialog(d);full->setAttribute(Qt::WA_DeleteOnClose);full->setWindowTitle("Снимок экрана");
        auto *image=label({}); image->setPixmap(QPixmap(openShot->property("file").toString(),"PNG"));
        auto *sc=new QScrollArea;sc->setWidget(image);auto *sl=new QVBoxLayout(full);sl->addWidget(sc);
        full->resize(d->size());full->show();
    });
    if(marks.isEmpty()) context->setPlainText("В этом сеансе нет отметок.");
    else box->setCurrentRow(0);
    if(logs.size()>=20000) l->addWidget(label("На экране до 20 000 последних строк. Для полного журнала выберите экспорт сеанса.","caption"));
    d->show();
}
