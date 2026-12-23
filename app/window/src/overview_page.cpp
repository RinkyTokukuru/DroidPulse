#include "window/inc/overview_page.hpp"
#include "window/inc/appearance.hpp"
#include "window/inc/profile_labels.hpp"
#include "android/inc/platform.hpp"
#include "profiles/inc/profile.hpp"
#include "core/inc/formatting.hpp"
#include "setup/inc/installer.hpp"
#include "ui_overview.h"

#include <QDir>
#include <QEvent>
#include <QMenu>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QTimer>

using namespace UiLab;
namespace {
void fit(QLabel *w,const QString &value,int width) {
    w->setText(w->fontMetrics().elidedText(value,Qt::ElideMiddle,width));
    w->setAccessibleName(value);
}
QString activityName(const QString &name) {return name.section('/',-1).section('.',-1);}
bool profileDevice(const QString &serial,const QString &avd,const Lab::Config &cfg) {
    return serial.startsWith("emulator-") && !avd.isEmpty() && avd==cfg.name;
}
}

OverviewPage::OverviewPage(QWidget *parent)
    : QWidget(parent),ui(std::make_unique<Ui::Overview>()) {
    ui->setupUi(this);
    for (auto *caption:{ui->packageLabel,ui->fileSummary,ui->compat,ui->sessionState,
                        ui->hardware,ui->deviceImage,ui->helpText,ui->peak,ui->activity,ui->pids})
        setRole(caption,"caption");
    for (auto *rule:{ui->recentRule,ui->sessionRule,ui->monitorRule}) setRole(rule,"rule");
    setRole(ui->metricsHeader,"railOverline");
    for (auto *button:{ui->reloadBtn,ui->manageProfiles,ui->restartBtn,ui->stopBtn,
                       ui->rotateBtn,ui->captureBtn,ui->dismissBtn})
        setRole(button,"iconButton");
    setRole(ui->moreBtn,"iconButton");
    setButtonIcon(ui->browseBtn,"open");
    setButtonIcon(ui->infoBtn,"list");
    setButtonIcon(ui->runBtn,"play");
    setButtonIcon(ui->restartBtn,"refresh");
    setButtonIcon(ui->stopBtn,"stop");
    setButtonIcon(ui->rotateBtn,"rotate");
    setButtonIcon(ui->captureBtn,"camera");
    setButtonIcon(ui->markBtn,"mark");
    setButtonIcon(ui->exportBtn,"save");
    setButtonIcon(ui->moreBtn,"menu");
    ui->reloadBtn->setIcon(icon("refresh","#ffefe2"));
    setButtonIcon(ui->light,"play");
    ui->devices->addItem(tr("Нет устройства"),QString());
    ui->restoreBtn->hide();
    ui->helpText->hide();

    connect(ui->browseBtn,&QPushButton::clicked,this,&OverviewPage::browseRequested);
    connect(ui->textButton,&QPushButton::clicked,this,&OverviewPage::libraryRequested);
    connect(ui->infoBtn,&QPushButton::clicked,this,&OverviewPage::detailsRequested);
    connect(ui->dismissBtn,&QPushButton::clicked,this,&OverviewPage::dismissRequested);
    connect(ui->manageProfiles,&QPushButton::clicked,this,&OverviewPage::profilesRequested);
    connect(ui->launchProfile,&QComboBox::currentIndexChanged,this,[this]{
        emit profileRequested(ui->launchProfile->currentData().toString());
    });
    connect(ui->reloadBtn,&QPushButton::clicked,this,&OverviewPage::reloadRequested);
    connect(ui->runBtn,&QPushButton::clicked,this,&OverviewPage::installRequested);
    connect(ui->restartBtn,&QPushButton::clicked,this,&OverviewPage::restartRequested);
    connect(ui->stopBtn,&QPushButton::clicked,this,&OverviewPage::stopRequested);
    connect(ui->rotateBtn,&QPushButton::clicked,this,&OverviewPage::rotateRequested);
    connect(ui->endBtn,&QPushButton::clicked,this,&OverviewPage::endRequested);
    connect(ui->exportBtn,&QPushButton::clicked,this,&OverviewPage::exportRequested);
    connect(ui->restoreBtn,&QPushButton::clicked,this,&OverviewPage::restoreLogRequested);
    connect(ui->devices,&QComboBox::currentIndexChanged,this,[this]{
        emit deviceSelected(ui->devices->currentData().toString());
    });
    connect(ui->light,&QPushButton::clicked,this,[this]{emit startRequested(false);});
    connect(ui->subtle,&QPushButton::clicked,this,[this]{emit startRequested(true);});
    connect(ui->markBtn,&QPushButton::clicked,this,[this]{emit markRequested(true);});
    connect(ui->captureBtn,&QPushButton::clicked,this,[this]{emit markRequested(false);});

    auto *menu=new QMenu(ui->moreBtn);
    menu->addAction(tr("Запустить уже установленное приложение"),this,&OverviewPage::launchRequested);
    menu->addAction(tr("Очистить данные приложения…"),this,&OverviewPage::clearDataRequested);
    ui->moreBtn->setMenu(menu);

    auto *tick=new QTimer(this);
    connect(tick,&QTimer::timeout,this,[this]{
        if(!elapsed.isValid()) return;
        const auto sec=elapsed.elapsed()/1000;
        ui->clock->setText(QString("%1:%2:%3").arg(sec/3600,2,10,QChar('0'))
            .arg(sec/60%60,2,10,QChar('0')).arg(sec%60,2,10,QChar('0')));
    });
    tick->start(1000);
}

OverviewPage::~OverviewPage() = default;

void OverviewPage::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type()!=QEvent::LanguageChange) return;
    const auto clock=ui->clock->text();
    ui->retranslateUi(this);
    ui->clock->setText(clock);
    const QSignalBlocker devices(ui->devices);
    ui->devices->setItemText(0,ui->devices->count()>1?tr("Выберите устройство"):tr("Нет устройства"));
    const auto actions=ui->moreBtn->menu()->actions();
    actions.at(0)->setText(tr("Запустить уже установленное приложение"));
    actions.at(1)->setText(tr("Очистить данные приложения…"));
    if (auto *first=ui->recents->itemAt(0))
        if (auto *empty=qobject_cast<QLabel *>(first->widget()))
            empty->setText(tr("Нет недавних приложений."));
    if (!analysis.isEmpty()) showFileSummary();
    if (!samples.isEmpty()) showMetrics(samples.last().toMap());
    ui->plot->update();
    emit labelsRequested();
}

void OverviewPage::dockLog(QWidget *panel) {
    ui->restoreBtn->hide();
    ui->logLayout->insertWidget(0,panel,1);
    panel->show();
}

void OverviewPage::logDetached() {
    ui->restoreBtn->show();
}

void OverviewPage::showRecent(const QVariantList &items){
    while(auto *child=ui->recents->takeAt(0)){
        if(child->widget()) child->widget()->deleteLater();
        delete child;
    }
    if(items.isEmpty()){
        auto *intro=label(tr("Нет недавних приложений."),"caption");
        ui->recents->addWidget(intro);ui->recents->addStretch();return;
    }
    for(const auto &v:items.mid(0,4)){
        auto item=v.toMap();auto file=item.value("path").toString();
        QString name=item.value("label").toString();
        const auto info=item.value("package").toString();
        auto *b=new QPushButton;
        b->setCursor(Qt::PointingHandCursor);
        b->setAutoDefault(false);
        b->setObjectName("recent");b->setMinimumHeight(53);
        b->setAccessibleName(name);
        b->setAccessibleDescription(QDir::toNativeSeparators(file));
        auto *line=new QHBoxLayout(b);
        line->setContentsMargins(4,0,4,0);
        line->setSpacing(13);
        auto *symbol=label({});setPackageIcon(symbol,25);
        line->addWidget(symbol);
        auto *title=label({},"subtitle");fit(title,name,190);line->addWidget(title);
        auto *version=label("v"+item.value("version").toString().left(14),"caption");line->addWidget(version);
        line->addStretch();
        auto *pkg=label({},"caption");fit(pkg,info,195);line->addWidget(pkg);
        line->addWidget(label("  →","subtitle"));
        for(auto *w:b->findChildren<QLabel *>()) w->setAttribute(Qt::WA_TransparentForMouseEvents);
        connect(b,&QPushButton::clicked,this,[this,file]{emit apkRequested(file);});
        ui->recents->addWidget(b);
    }
    ui->recents->addStretch();
}

void OverviewPage::setDevices(const QList<QPair<QString,QString>> &items,const QString &selected) {
    auto *devices=ui->devices;
    QSignalBlocker blocker(devices);
    devices->clear();
    devices->addItem(items.isEmpty()?tr("Нет устройства"):tr("Выберите устройство"),QString());
    for(const auto &[id,avd]:items)
        devices->addItem(avd.isEmpty()?id:id+"  ·  "+avd,id);
    devices->setCurrentIndex(qMax(0,devices->findData(selected)));
}

void OverviewPage::activateDevice(const QString &id) {
    const auto index=ui->devices->findData(id);
    if(index>0) ui->devices->setCurrentIndex(index);
}

void OverviewPage::setProfiles(const QList<Lab::Profile> &profiles,const QString &selected,const QString &preferred) {
    const QSignalBlocker blocker(ui->launchProfile);
    ui->launchProfile->clear();
    for (const auto &profile:profiles) {
        const auto title=profileDisplayName(profile,profiles);
        const auto description=profile.uuid==preferred?tr("%1  ·  по умолчанию").arg(title):title;
        ui->launchProfile->addItem(profile.uuid==preferred?"★ "+title:title,profile.uuid);
        ui->launchProfile->setItemData(ui->launchProfile->count()-1,description,Qt::AccessibleTextRole);
        ui->launchProfile->setItemData(ui->launchProfile->count()-1,
            description+"\n"+profile.image().label()+"  ·  "+profile.avd,Qt::AccessibleDescriptionRole);
    }
    ui->launchProfile->setCurrentIndex(ui->launchProfile->findData(selected));
    ui->launchProfile->setAccessibleDescription(ui->launchProfile->currentData(Qt::AccessibleTextRole).toString());
}

void OverviewPage::refresh(const Lab::Config &cfg,const QVariantMap &apk,const State &state) {
    const auto &[serial,avd,deviceAbi,deviceApi,booting,busy,live,bootStep]=state;
    const bool connected=!serial.isEmpty();
    const bool mismatch=profileDevice(serial,avd,cfg) && deviceApi>0 && deviceApi!=cfg.image().apiLevel;
    const bool ready=connected&&!busy&&!booting&&!apk.isEmpty()&&!mismatch;
    const bool configured=cfg.profileError().isEmpty();
    const bool hasFile=!apk.isEmpty();
    if (!hasFile) analysis.clear();
    showSetup=!configured&&!SdkInstaller::missing(cfg.sdk,cfg.imageId).isEmpty();
    if (!live) elapsed.invalidate();
    ui->fileView->setCurrentIndex(hasFile?1:0);
    ui->monitor->setVisible(hasFile);
    ui->illustration->setVisible(!hasFile);
    ui->devices->setEnabled(!busy && !live && !booting);
    ui->launchProfile->setEnabled(!busy && !live && !booting);
    ui->reloadBtn->setEnabled(!busy&&!booting);
    ui->dismissBtn->setEnabled(!live&&!busy);
    ui->runBtn->setEnabled(ready&&!live);
    ui->moreBtn->setEnabled(ready);
    ui->restartBtn->setEnabled(ready&&live);ui->stopBtn->setEnabled(ready&&live);
    ui->rotateBtn->setEnabled(connected&&!busy&&!booting);
    ui->captureBtn->setEnabled(live&&!busy);ui->markBtn->setEnabled(live&&!busy);
    ui->exportBtn->setEnabled(live);ui->endBtn->setEnabled(live&&!busy);
    ui->subtle->setVisible(!booting&&!connected&&!live&&!showSetup&&!cfg.coldBoot&&!cfg.isIsolated());
    ui->light->setVisible(!connected||booting);
    ui->light->setEnabled(!booting&&!busy&&!live);
    const bool startFirst=!connected && (showSetup || hasFile);
    setRole(ui->light,startFirst?"primary":"");
    setRole(ui->browseBtn,!hasFile&&!startFirst?"primary":"");
    setRole(ui->runBtn,ready&&!live?"primary":"");
    showLabels(cfg,apk,state);
}

void OverviewPage::showLabels(const Lab::Config &cfg,const QVariantMap &apk,const State &state) {
    const auto &[serial,avd,deviceAbi,deviceApi,booting,busy,live,bootStep]=state;
    const bool connected=!serial.isEmpty();
    ui->sessionState->setText(live?tr("●  Идёт запись"):tr("Запись остановлена"));
    setTone(ui->sessionState,live?"recording":"idle");
    const auto &image=cfg.image();
    const bool external=connected && !profileDevice(serial,avd,cfg);
    const auto api=connected?deviceApi:image.apiLevel;
    const bool mismatch=connected && !external && deviceApi>0 && deviceApi!=image.apiLevel;
    const auto apiText=QStringLiteral("API %1").arg(api);
    const auto version=connected?Lab::ImageCatalog::androidLabel(api):image.androidLabel;
    const auto system=api<=0?tr("Устройство"):version==apiText?version:version+"  ·  "+apiText;
    ui->railTitle->setText(external || !image.valid()?system:image.name);
    const auto conflict=tr("В профиле API %1, на устройстве API %2. Выберите другой AVD.").arg(image.apiLevel).arg(deviceApi);
    const auto deviceName=avd.isEmpty()?serial:avd;
    const auto actualAbi=deviceAbi.section(',',0,0).trimmed();
    fit(ui->hardware,external && !actualAbi.isEmpty()?deviceName+"  ·  "+actualAbi:external?deviceName:cfg.name,228);
    ui->hardware->setAccessibleDescription(external?QString():QDir::toNativeSeparators(cfg.avd));
    ui->deviceImage->setVisible(!external && image.valid());
    ui->deviceImage->setText(external?QString():system+"  ·  "+image.abi);
    ui->light->setText(booting?tr("Загрузка Android…"):showSetup?tr("Установить Android"):tr("Запустить эмулятор"));
    ui->railStatus->setText(booting?bootStep:connected?tr("●   Подключено"):showSetup?tr("Требуется установка"):tr("○   Не подключено"));
    QString warning;
    if (mismatch) warning=conflict;
    else if (!external && cfg.isIsolated())
        warning=tr("Изменения данных не сохраняются после закрытия эмулятора.");
    ui->helpText->setText(warning);
    ui->helpText->setVisible(!warning.isEmpty());
    if (apk.isEmpty()) return;
    QString msg;
    const auto abi=apk.value("abi").toString().split(QRegularExpression("[,\\s]+"),Qt::SkipEmptyParts);
    const auto minimum=apk.value("minSdk").toInt();
    if(mismatch) msg=conflict;
    else if(api>0 && minimum>api) msg=tr("APK требует API %1 или выше. Выбран API %2.").arg(minimum).arg(api);
    else if(!connected && !abi.isEmpty() && !abi.contains(image.abi)) msg=tr("Архитектура библиотек APK может не поддерживаться.");
    else if(!connected) msg=tr("Нет устройства");
    else if (!deviceAbi.isEmpty()&&!abi.isEmpty()) {
        bool match=false;
        for (const auto &a:deviceAbi.split(',')) if (abi.contains(a.trimmed())) match=true;
        if(!match) msg=tr("Архитектура библиотек APK может не поддерживаться.");
    }
    ui->compat->setText(msg.isEmpty()?(deviceApi?tr("Устройство   •   Android API %1").arg(deviceApi):tr("Устройство выбрано")):msg);
    setTone(ui->compat,msg.isEmpty()?"compatible":"incompatible");
}

void OverviewPage::showAnalysis(const QVariantMap &info) {
    fit(ui->title,info.value("label").toString(),285);
    fit(ui->packageLabel,info.value("package").toString(),280);
    QPixmap px; px.loadFromData(info.value("icon").toByteArray());
    setPackageIcon(ui->fileIcon,px.isNull() ? 46 : 0);
    if (!px.isNull()) ui->fileIcon->setPixmap(px.scaled(46,46,Qt::KeepAspectRatio,Qt::SmoothTransformation));
    analysis=info;
    showFileSummary();
}

void OverviewPage::showFileSummary() {
    const auto abi=analysis.value("abi").toString();
    ui->fileSummary->setText(QString("v%1    •    %2    •    API %3+    •    %4")
        .arg(analysis.value("version").toString().left(24),Lab::prettySize(analysis.value("size").toLongLong()),
             analysis.value("minSdk").toString(),abi.isEmpty()?tr("Без ограничений по ABI"):abi.left(50)));
}

void OverviewPage::resetMetrics() {
    samples.clear();
    maxRam=-1;
    ui->plot->updateData({});
    ui->metricCpu->setText("CPU   —"); ui->metricRam->setText("PSS   —");ui->peak->setText(tr("Пик PSS   —"));
    ui->activity->setAccessibleDescription({});
    ui->activity->setAccessibleName({});
    ui->pids->setText("PID           —");ui->activity->setText("Activity    —");
    ui->clock->setText("00:00:00");elapsed.start();
}

void OverviewPage::updateMetrics(const QVariantMap &data) {
    maxRam=qMax(maxRam,data.value("ram",-1).toDouble());
    samples.append(data); if(samples.size()>60) samples.removeFirst();
    ui->plot->updateData(samples);
    showMetrics(data);
}

void OverviewPage::showMetrics(const QVariantMap &data) {
    const auto ids=data.value("pids").toStringList();
    ui->pids->setText("PID           "+(ids.isEmpty()?QString("—"):ids.join(", ").left(24)));
    auto name=data.value("activity").toString();
    fit(ui->activity,"Activity    "+(name.isEmpty()?QString("—"):activityName(name)),232);
    ui->activity->setAccessibleDescription(name);
    auto c=data.value("cpu",-1).toDouble(),r=data.value("ram",-1).toDouble();
    const bool avg=data.value("cpuAverage").toBool();
    ui->metricCpu->setText(c<0?"CPU   —":(avg?tr("CPU ср.  %1 %"):QString("CPU  %1 %")).arg(c,0,'f',1));
    ui->metricRam->setText(r<0?"PSS   —":tr("PSS  %1 МиБ").arg(qRound(r)));
    ui->peak->setText(maxRam<0?tr("Пик PSS   —"):tr("Пик PSS   %1 МиБ").arg(qRound(maxRam)));
}
