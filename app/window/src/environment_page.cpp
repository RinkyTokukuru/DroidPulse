#include "window/inc/environment_page.hpp"
#include "android/inc/environment.hpp"
#include "android/inc/packages.hpp"
#include "window/inc/appearance.hpp"
#include "window/inc/profile_labels.hpp"
#include "ui_environment.h"

#include <QCoreApplication>
#include <QFileDialog>
#include <QEvent>
#include <QFileInfo>
#include <QStyle>
#include <QMessageBox>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTimer>
#include <utility>

using Lab::Profile;
using UiLab::serviceTitle;
namespace Packages = Lab::Android::Packages;

namespace {
QString description(const QString &id)
{
    if (id=="minimal") return EnvironmentPage::tr("Android без сервисов Google. Приложения и данные сохраняются между запусками.");
    if (id=="standard") return EnvironmentPage::tr("Android с Google Play Services.");
    if (id=="isolated") return EnvironmentPage::tr("Отдельный AOSP без записи изменений.");
    if (id=="integration") return EnvironmentPage::tr("Отдельный телефон с Google APIs. Данные сохраняются.");
    if (id=="history") return EnvironmentPage::tr("Условия из истории.");
    if (id=="custom") return EnvironmentPage::tr("Сохранённые условия.");
    return EnvironmentPage::tr("Параметры текущего телефона.");
}

// QTableWidgetItem::setTextAlignment выравнивает только текст. Оставляем штатный
// флажок и клавиатурное управление Qt, смещаем индикатор вместе с областью нажатия.
class CenteredCheck final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter,const QStyleOptionViewItem &option,const QModelIndex &index) const override {
        QStyleOptionViewItem item(option);
        initStyleOption(&item,index);
        if (!item.features.testFlag(QStyleOptionViewItem::HasCheckIndicator))
            return QStyledItemDelegate::paint(painter,option,index);
        auto *style=item.widget->style();
        const auto rect=indicator(item);
        item.features.setFlag(QStyleOptionViewItem::HasCheckIndicator,false);
        style->drawControl(QStyle::CE_ItemViewItem,&item,painter,item.widget);
        item.rect=rect;
        item.state.setFlag(QStyle::State_On,item.checkState==Qt::Checked);
        item.state.setFlag(QStyle::State_Off,item.checkState!=Qt::Checked);
        style->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck,&item,painter,item.widget);
    }
    bool editorEvent(QEvent *event,QAbstractItemModel *model,const QStyleOptionViewItem &option,
                     const QModelIndex &index) override {
        if (event->type()!=QEvent::MouseButtonPress && event->type()!=QEvent::MouseButtonRelease &&
            event->type()!=QEvent::MouseButtonDblClick)
            return QStyledItemDelegate::editorEvent(event,model,option,index);
        QStyleOptionViewItem item(option);
        initStyleOption(&item,index);
        const auto *mouse=static_cast<QMouseEvent *>(event);
        if (mouse->button()!=Qt::LeftButton || !index.flags().testFlag(Qt::ItemIsUserCheckable) ||
            !index.flags().testFlag(Qt::ItemIsEnabled) || !indicator(item).contains(mouse->position().toPoint()))
            return false;
        return event->type()!=QEvent::MouseButtonRelease ||
            model->setData(index,item.checkState==Qt::Checked?Qt::Unchecked:Qt::Checked,Qt::CheckStateRole);
    }
private:
    static QRect indicator(const QStyleOptionViewItem &item) {
        auto rect=item.widget->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator,&item,item.widget);
        rect.moveCenter(item.rect.center());
        return rect;
    }
};

// Цвет берём при отрисовке, чтобы смена темы не сбрасывала несохранённые переключатели.
class SwitchStatus final : public QTableWidgetItem {
public:
    SwitchStatus(const QVariant &value,const QString &missing) : enabled(value.toBool()) {
        setData(Qt::UserRole,value);
        translate(missing);
    }
    void translate(const QString &missing) {
        setText(data(Qt::UserRole).isValid()?(enabled?EnvironmentPage::tr("Вкл."):EnvironmentPage::tr("Выкл.")):missing);
    }
    QVariant data(int role) const override {
        if (role!=Qt::ForegroundRole) return QTableWidgetItem::data(role);
        const bool dark = UiLab::currentTheme()==UiLab::Theme::Dark;
        return QColor(enabled ? (dark ? "#89dabc" : "#286a52") : (dark ? "#c4b5cb" : "#796c77"));
    }
private:
    bool enabled;
};

void addSwitch(QTableWidget *table,const QString &key,const QString &label,
               const QVariant &value,const QVariant &desired,const QString &missing)
{
    const int row=table->rowCount();
    table->insertRow(row);
    auto *title=new QTableWidgetItem(label);
    title->setData(Qt::AccessibleDescriptionRole,key);
    title->setData(Qt::UserRole,key);
    table->setItem(row,0,title);
    table->setItem(row,1,new SwitchStatus(value,missing));
    auto *toggle=new QTableWidgetItem;
    toggle->setTextAlignment(Qt::AlignCenter);
    if (value.isValid()) {
        toggle->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsUserCheckable);
        toggle->setCheckState(desired.toBool()?Qt::Checked:Qt::Unchecked);
        toggle->setData(Qt::AccessibleTextRole,EnvironmentPage::tr("Включить %1").arg(label));
    } else {
        toggle->setFlags(Qt::NoItemFlags);
        toggle->setText("—");
    }
    table->setItem(row,2,toggle);
}

QString selectedPackage(QTableWidget *list)
{
    const int row=list->currentRow();
    return row<0 || list->isRowHidden(row) || !list->item(row,0) ? QString() : list->item(row,0)->text();
}
}

EnvironmentPage::EnvironmentPage(Environment &client,QWidget *parent)
    : QWidget(parent),ui(std::make_unique<Ui::EnvironmentPage>()),service(client)
{
    ui->setupUi(this);
    ui->envStatus->setMinimumWidth(212);
    ui->envStatus->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    UiLab::setButtonIcon(ui->refreshEnvironment,"refresh");
    UiLab::setButtonIcon(ui->installPackage,"package");
    ui->startProfile->setIcon(UiLab::icon("play","#3b2338"));
    for (auto *table:{ui->environmentSwitches,ui->environmentPackages}) {
        table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        table->horizontalHeaderItem(2)->setTextAlignment(Qt::AlignCenter);
        table->setItemDelegateForColumn(2,new CenteredCheck(table));
        table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
        table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Fixed);
        table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Fixed);
        table->setColumnWidth(1,138);
        table->setColumnWidth(2,104);
        table->verticalHeader()->setDefaultSectionSize(40);
        table->setTextElideMode(Qt::ElideMiddle);
        connect(table,&QTableWidget::itemChanged,this,&EnvironmentPage::updateActions);
    }
    translatePermissions();
    connect(ui->environmentProfile,&QComboBox::currentIndexChanged,this,[this](int index){
        if (index<0 || index>=profiles.size()) return;
        const auto item=profiles.at(index);
        if (item.id!="history") emit profileRequested(item.uuid);
        if (index==ui->environmentProfile->currentIndex() && profile.uuid!=item.uuid) selectProfile(index);
    });
    connect(ui->startProfile,&QPushButton::clicked,this,[this]{
        if (profile.available(cfg) && !locked && !service.busy()) emit startRequested(profile);
    });
    connect(ui->profileManagerShortcut,&QPushButton::clicked,this,&EnvironmentPage::profilesRequested);
    connect(ui->captureProfile,&QPushButton::clicked,this,[this]{
        if (!connected() || locked || service.busy() || observed.isEmpty()) return;
        auto copy=profile;
        copy.id="custom";
        copy.uuid.clear();
        copy.avd=cfg.name;
        copy.imageId=cfg.imageId;
        copy.isolated=cfg.isIsolated();
        copy.options=withMissingApps(selection());
        emit draftRequested(copy);
    });
    connect(ui->refreshEnvironment,&QPushButton::clicked,this,[this]{
        if (!observed.isEmpty()) draft=withMissingApps(Profile::changes(Profile::controls(observed,tested),selection()));
        inspect();
    });
    connect(ui->applyEnvironment,&QPushButton::clicked,this,&EnvironmentPage::apply);
    connect(ui->resetEditor,&QPushButton::clicked,this,[this]{draft.clear();problem.clear();render();});
    connect(ui->restoreSwitches,&QPushButton::clicked,this,[this]{draft=withMissingApps(previous);render();});
    connect(ui->environmentTabs,&QTabWidget::currentChanged,this,&EnvironmentPage::updateActions);
    connect(ui->filterPackages,&QLineEdit::textChanged,this,&EnvironmentPage::filter);
    connect(ui->environmentPackages,&QTableWidget::itemSelectionChanged,this,&EnvironmentPage::updateActions);
    const auto bind=[this](QPushButton *button,const QString &key) {
        connect(button,&QPushButton::clicked,this,[this,key]{packageAction(key);});
    };
    bind(ui->installPackage,"install");
    bind(ui->launchPackage,"launch");
    bind(ui->stopPackage,"stop");
    bind(ui->clearPackage,"clear");
    bind(ui->uninstallPackage,"uninstall");
    bind(ui->grantPermission,"grant");
    bind(ui->revokePermission,"revoke");
    connect(&service,&Environment::busyChanged,this,&EnvironmentPage::updateActions);
    connect(&service,&Environment::finished,this,&EnvironmentPage::finished);
}

EnvironmentPage::~EnvironmentPage() = default;

void EnvironmentPage::showBootStep(const QString &step)
{
    stage=step;
    ui->envStatus->setText(stage);
}

void EnvironmentPage::translatePermissions()
{
    const QSignalBlocker blocker(ui->packagePermission);
    const auto selected=ui->packagePermission->currentData();
    ui->packagePermission->clear();
    for (const auto &item : Packages::permissions) {
        if (cfg.image().apiLevel < item.minimumApi) continue;
        ui->packagePermission->addItem(tr(item.title), QString::fromLatin1(Packages::permissionPrefix) + item.name);
    }
    ui->packagePermission->setCurrentIndex(qMax(0,ui->packagePermission->findData(selected)));
    ui->packagePermission->setAccessibleName(tr("Разрешение приложения"));
}

void EnvironmentPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type()!=QEvent::LanguageChange) return;
    const QSignalBlocker names(ui->environmentProfile),switches(ui->environmentSwitches),apps(ui->environmentPackages);
    ui->retranslateUi(this);
    translatePermissions();
    for (int i=0;i<profiles.size();++i) {
        auto &item=profiles[i];
        if (!item.editable()) item.title=Profile::builtinTitle(item.id);
        ui->environmentProfile->setItemText(i,UiLab::profileDisplayName(item,profiles));
    }
    const int selected=ui->environmentProfile->currentIndex();
    if (selected>=0 && selected<profiles.size()) {
        profile.title=profiles.at(selected).title;
        showProfile();
    }
    // В таблицах могут оставаться ещё не применённые флажки, которых нет в draft.
    // Меняем только подписи, без повторного опроса Android или пересборки строк.
    for (auto *table:{ui->environmentSwitches,ui->environmentPackages}) {
        for (int row=0;row<table->rowCount();++row) {
            const auto key=table->item(row,0)->data(Qt::UserRole).toString();
            const auto title=table==ui->environmentSwitches?serviceTitle(key):key;
            table->item(row,0)->setText(title);
            const auto missing=!connected() || observed.isEmpty() ? QStringLiteral("—") :
                               key.contains('.')?tr("Отсутствует"):tr("Недоступно");
            static_cast<SwitchStatus *>(table->item(row,1))->translate(missing);
            auto *flag=table->item(row,2);
            if (flag->flags().testFlag(Qt::ItemIsUserCheckable))
                flag->setData(Qt::AccessibleTextRole,tr("Включить %1").arg(title));
        }
    }
    ui->environmentTabs->setTabText(1,tr("Приложения (%1)").arg(ui->environmentPackages->rowCount()));
    updateActions();
}

bool EnvironmentPage::connected() const
{
    return matchesTarget(profile);
}

bool EnvironmentPage::matchesTarget(const Profile &item) const
{
    return !targetSerial.isEmpty() && item.avd==cfg.name && item.imageId==cfg.imageId && cfg.image().valid() &&
           item.target(cfg).isIsolated()==cfg.isIsolated() && (!actualApi || actualApi==cfg.image().apiLevel);
}

void EnvironmentPage::setContext(const Lab::Config &next,const QString &serial,const QString &avd,
                                 const QString &pkg,bool lock,const QString &step,int deviceApi)
{
    const QString target=!avd.isEmpty() && avd==next.name && serial.startsWith("emulator-") ? serial : QString();
    // Первый ответ getprop нередко приходит во время чтения среды того же AVD.
    // Не отменяем этот запрос, если телефон подтвердил ожидаемую версию.
    const bool apiChanged=actualApi!=deviceApi && (actualApi>0 || deviceApi!=next.image().apiLevel);
    const bool reset=profiles.isEmpty() || cfg.name!=next.name || cfg.sdk!=next.sdk ||
                     cfg.avd!=next.avd || cfg.imageId!=next.imageId ||
                     cfg.isIsolated()!=next.isIsolated() || apiChanged;
    const bool newDevice=reset || target!=targetSerial;
    const bool newApp=tested!=pkg;
    const bool unlocked=locked && !lock;
    cfg=next;
    actualApi=deviceApi;
    if (reset) translatePermissions();
    targetSerial=target;
    tested=pkg;
    stage=step;
    locked=lock;
    if (newDevice) {
        observed.clear();
        previous.clear();
        problem.clear();
        request=Request::None;
    }
    if (profiles.isEmpty()) {
        const auto items=Profile::templates(cfg);
        auto current=items.last();
        for (const auto &item:items)
            if (item.id!="current" && item.avd==cfg.name && item.imageId==cfg.imageId &&
                item.isolated==cfg.isIsolated()) current=item;
        setProfiles(items,current,true);
    } else if (unlocked && !newDevice && !observed.isEmpty()) {
        // После сеанса перечитаем Android при возврате на страницу.
        observed.clear();
        render();
    } else if (newDevice || newApp) render();
    else updateActions();
    if ((newDevice || unlocked) && isVisible() && connected()) QTimer::singleShot(0,this,&EnvironmentPage::refresh);
}

void EnvironmentPage::setProfiles(const QList<Profile> &items,const Profile &selected,bool load)
{
    const QSignalBlocker block(ui->environmentProfile);
    profiles=items;
    const auto target=!load && profile.id=="history" ? profile : selected;
    if (target.id=="history") profiles.append(target);
    ui->environmentProfile->clear();
    for (const auto &item:std::as_const(profiles))
        ui->environmentProfile->addItem(UiLab::profileDisplayName(item,profiles),item.uuid);
    const auto index=ui->environmentProfile->findData(target.uuid);
    ui->environmentProfile->setCurrentIndex(index);
    if (load || profile.uuid!=target.uuid) selectProfile(index);
    else {
        // Смена имени, фильтра или оборудования не должна сбрасывать черновик условий.
        profile=target;
        showProfile();
        updateActions();
    }
}

void EnvironmentPage::selectProfile(int index)
{
    if (index<0 || index>=profiles.size()) return;
    profile=profiles[index];
    draft=profile.options;
    if (profile.target(cfg).isIsolated()) draft.remove("apps");
    problem.clear();
    showProfile();
    render();
    if (isVisible()) refresh();
}

void EnvironmentPage::showProfile()
{
    const bool isolated=profile.target(cfg).isIsolated();
    ui->profileNote->setText(isolated && profile.id!="isolated"
        ? tr("Изолированный запуск без сохранения изменений. Управление дополнительными APK недоступно.")
        : description(profile.id));
    ui->profileTarget->setText(ui->profileTarget->fontMetrics().elidedText(profile.avd,Qt::ElideMiddle,212));
    ui->profileTarget->setAccessibleName(profile.avd);
    ui->profileImage->setText(profile.image().label());
    ui->profileImage->setAccessibleDescription(profile.imageId);
    ui->environmentProfile->setAccessibleDescription(profile.title);
}

void EnvironmentPage::restore(const QVariantMap &snapshot)
{
    auto items=profiles;
    items.removeIf([](const auto &item){return item.id=="history";});
    auto restored=Profile::fromSession(snapshot);
    if (!restored.image().valid()) return;
    restored.uuid="history";
    setProfiles(items,restored,true);
    ui->environmentTabs->setCurrentIndex(0);
}

void EnvironmentPage::refresh()
{
    if (observed.isEmpty() && problem.isEmpty()) inspect();
}

void EnvironmentPage::inspect()
{
    if (!connected() || locked || service.busy()) return;
    request=Request::Inspect;
    problem.clear();
    service.inspect(cfg.name,cfg.image().apiLevel);
}

void EnvironmentPage::finished(const QVariantMap &snapshot,const QString &error)
{
    const auto action=std::exchange(request,Request::None);
    if (action==Request::None) return;
    problem=error;
    // Успех подтверждает только изменения, доступные до команды. В новом
    // снимке уже может появиться APK, к которому их пока не применяли.
    if (error.isEmpty() && action==Request::Apply) draft=withMissingApps({});
    observed=snapshot;
    if (!error.isEmpty()) {
        emit message(error,true);
    } else if (action==Request::Apply) {
        emit message(tr("Условия проверки применены."),false);
    } else if (action==Request::Action) {
        emit message(tr("Команда выполнена. Данные эмулятора обновлены."),false);
    }
    render();
}

void EnvironmentPage::render()
{
    const QSignalBlocker switches(ui->environmentSwitches),apps(ui->environmentPackages);
    const auto available=connected()?observed:QVariantMap();
    const auto services=available.value("services").toMap();
    const auto desired=draft.value("services").toMap();
    const auto selected=selectedPackage(ui->environmentPackages);
    ui->environmentSwitches->setRowCount(0);
    const QString missing=available.isEmpty()?"—":tr("Недоступно");
    for (const auto name:{"wifi","mobile","location"}) {
        const auto value=available.value(name);
        addSwitch(ui->environmentSwitches,name,serviceTitle(name),value,draft.value(name,value),missing);
    }
    for (const auto &name:Packages::services()) {
        if (!services.contains(name) && !desired.contains(name) &&
            name!=Packages::googlePlayServices && name!=Packages::googleFramework) continue;
        const auto value=services.value(name);
        addSwitch(ui->environmentSwitches,name,serviceTitle(name),value,desired.value(name,value),
                  available.isEmpty()?"—":tr("Отсутствует"));
    }
    const auto packages=cfg.isIsolated()?QVariantMap{}:Profile::controls(available,tested).value("apps").toMap();
    const auto wanted=draft.value("apps").toMap();
    ui->environmentPackages->setRowCount(0);
    for (auto it=packages.cbegin();it!=packages.cend();++it) {
        addSwitch(ui->environmentPackages,it.key(),it.key(),it.value(),wanted.value(it.key(),it.value()),{});
        if (it.key()==selected) ui->environmentPackages->selectRow(ui->environmentPackages->rowCount()-1);
    }
    ui->environmentTabs->setTabText(1,tr("Приложения (%1)").arg(packages.size()));
    filter();
}

QVariantMap EnvironmentPage::selection() const
{
    QVariantMap selected,services,apps;
    for (auto *table:{ui->environmentSwitches,ui->environmentPackages}) {
        for (int row=0; row<table->rowCount(); ++row) {
            const auto *flag=table->item(row,2);
            if (!flag || !flag->flags().testFlag(Qt::ItemIsUserCheckable)) continue;
            const auto name=table->item(row,0)->data(Qt::UserRole).toString();
            const bool enabled=flag->checkState()==Qt::Checked;
            if (table==ui->environmentPackages) apps[name]=enabled;
            else if (name.contains('.')) services[name]=enabled;
            else selected[name]=enabled;
        }
    }
    selected["services"]=services;
    if (!cfg.isIsolated()) selected["apps"]=apps;
    return selected;
}

QVariantMap EnvironmentPage::withMissingApps(QVariantMap values) const
{
    if (cfg.isIsolated()) {
        values.remove("apps");
        return values;
    }
    auto missing=draft.value("apps").toMap();
    const auto installed=observed.value("packages").toStringList();
    for (const auto &name:installed) missing.remove(name);
    missing.insert(values.value("apps").toMap());
    missing.remove(tested);
    if (!missing.isEmpty() || values.contains("apps")) values["apps"]=missing;
    return values;
}

void EnvironmentPage::filter()
{
    auto *list=ui->environmentPackages;
    for (int row=0;row<list->rowCount();++row)
        list->setRowHidden(row,!list->item(row,0)->text().contains(ui->filterPackages->text().trimmed(),Qt::CaseInsensitive));
    updateActions();
}

void EnvironmentPage::updateActions()
{
    const bool busy=service.busy();
    const bool available=!locked && !busy;
    const bool readable=available && connected();
    const bool edit=readable && !observed.isEmpty();
    const auto current=Profile::controls(observed,tested);
    const auto diff=Profile::changes(current,selection());
    const bool pending=!diff.isEmpty();
    const bool selected=!selectedPackage(ui->environmentPackages).isEmpty();
    const bool isolated=cfg.isIsolated();
    const bool sameAvd=!targetSerial.isEmpty() && profile.avd==cfg.name;
    const bool wrongImage=sameAvd && profile.imageId!=cfg.imageId;
    const bool wrongApi=sameAvd && actualApi>0 && actualApi!=profile.image().apiLevel;
    ui->environmentProfile->setEnabled(available);
    ui->startProfile->setVisible(!connected());
    ui->startProfile->setEnabled(available && !wrongImage && !wrongApi && profile.available(cfg));
    ui->refreshEnvironment->setEnabled(readable);
    ui->captureProfile->setEnabled(edit);
    ui->environmentSwitches->setEnabled(edit);
    ui->environmentPackages->setEnabled(edit && !isolated);
    ui->installPackage->setEnabled(edit && !isolated);
    for (auto *b : {ui->launchPackage,ui->stopPackage,ui->clearPackage,ui->uninstallPackage,
                    ui->grantPermission,ui->revokePermission})
        b->setEnabled(edit && selected && !isolated);
    ui->packagePermission->setEnabled(edit && selected && !isolated);
    ui->restoreSwitches->setVisible(!previous.isEmpty() && connected());
    ui->restoreSwitches->setEnabled(edit);
    ui->resetEditor->setEnabled(edit && (pending || !draft.isEmpty()));
    ui->applyEnvironment->setEnabled(edit && pending);
    const auto target=tr("Цель изменений — %1 (%2)");
    const auto targetName=ui->envStatus->fontMetrics().elidedText(cfg.name,Qt::ElideMiddle,180);
    ui->envStatus->setText(!stage.isEmpty()?stage:busy?tr("Обмен с Android…"):
                           connected()?target.arg(targetName,targetSerial):tr("Профиль не подключён"));
    const auto targetInfo=connected()?target.arg(cfg.name,targetSerial):QString{};
    ui->envStatus->setAccessibleDescription(targetInfo);
    ui->applyEnvironment->setAccessibleDescription(targetInfo);
    QString note;
    if (wrongImage) note=QCoreApplication::translate("AndroidConfig", "Для другого образа Android выберите отдельный AVD.");
    else if (wrongApi) note=tr("В профиле API %1, на устройстве API %2. Выберите другой AVD.")
                            .arg(profile.image().apiLevel).arg(actualApi);
    else if (!profile.available(cfg)) note=tr("Образ или параметры AVD недоступны.");
    else if (locked) note=tr("Изменения недоступны во время сеанса или установки.");
    else if (!problem.isEmpty()) note=problem+" "+tr("Часть настроек могла измениться. Нажмите «Обновить».");
    else if (edit) {
        const auto missing=withMissingApps({}).value("apps").toMap().keys();
        if (!missing.isEmpty()) note=tr("Отсутствуют APK — %1.").arg(missing.join(", "));
        if (isolated && ui->environmentTabs->currentIndex()==1)
            note=tr("В изолированном профиле дополнительные APK недоступны.");
        else if (pending) {
            if (!note.isEmpty()) note+=' ';
            note+=tr("Изменения ожидают применения на %1.").arg(targetSerial);
        }
    }
    ui->changeNote->setVisible(!note.isEmpty());
    ui->changeNote->setAccessibleDescription(note);
    if (note.size()>210) note=note.left(209)+"…";
    ui->changeNote->setText(note);
    if (ui->changeNote->property("error").toBool()!=!problem.isEmpty()) {
        ui->changeNote->setProperty("error",!problem.isEmpty());
        ui->changeNote->style()->unpolish(ui->changeNote);
        ui->changeNote->style()->polish(ui->changeNote);
    }
}

void EnvironmentPage::apply()
{
    if (!connected() || locked || service.busy() || observed.isEmpty()) return;
    const auto original=Profile::controls(observed,tested);
    const auto selected=selection();
    const auto diff=Profile::changes(original,selected);
    if (diff.isEmpty()) return;
    const QString serial=targetSerial,package=tested;
    const auto question=diff.contains("services") || diff.contains("apps")
        ? tr("Изменить состояние пакетов на %1 (%2)?\nОтключение может прервать работу зависимых приложений. Данные пакетов сохранятся.")
        : tr("Применить изменения сети и геолокации на %1 (%2)?");
    if (QMessageBox::warning(this,tr("Изменение среды"),question.arg(cfg.name,serial),
                             QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    if (!connected() || serial!=targetSerial || package!=tested || locked || service.busy()) return;
    previous=original;
    draft=withMissingApps(selected);
    request=Request::Apply;
    service.apply(cfg.name,diff,cfg.image().apiLevel);
}

void EnvironmentPage::packageAction(const QString &action)
{
    if (!connected() || locked || service.busy() || observed.isEmpty() || cfg.isIsolated()) return;
    const auto serial=targetSerial;
    auto target=selectedPackage(ui->environmentPackages);
    if (action=="install") {
        target=QFileDialog::getOpenFileName(this,tr("Установка дополнительного приложения"),{},"Android (*.apk)");
        if (target.isEmpty()) return;
        if (QMessageBox::question(this,tr("Установка APK"),tr("Установить %1 на %2? Если пакет уже есть, Android попробует его обновить.")
                .arg(QFileInfo(target).fileName(),cfg.name),
                QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    } else if (target.isEmpty() || target==tested) return;
    else if (action=="clear" || action=="uninstall") {
        const auto question=action=="clear" ? tr("Удалить данные приложения %1 на %2? Действие необратимо.")
                                            : tr("Удалить приложение и данные %1 на %2? Действие необратимо.");
        if (QMessageBox::warning(this,tr("Подтверждение"),question.arg(target,cfg.name),
                QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    }
    if (!connected() || serial!=targetSerial || locked || service.busy() || cfg.isIsolated() ||
        (action!="install" && target==tested)) return;
    draft=withMissingApps(selection());
    request=Request::Action;
    const QString permission=(action=="grant" || action=="revoke")?ui->packagePermission->currentData().toString():QString();
    service.packageAction(cfg.name,action,target,permission,cfg.image().apiLevel);
}

QVariantMap EnvironmentPage::forSession(QVariantMap snapshot,const Profile &active) const
{
    const bool captured=!snapshot.isEmpty() && !targetSerial.isEmpty();
    const auto actual=Profile::controls(snapshot,tested);
    auto options=active.options;
    if (cfg.isIsolated()) options.remove("apps");
    bool matched=captured && matchesTarget(active) && Profile::changes(actual,options).isEmpty();
    for (const auto key:{"wifi","mobile","location"})
        if (options.contains(key) && !actual.contains(key)) matched=false;
    // В AOSP нет Google Play Services и части пакетов из других образов.
    // Переключатель отсутствующей системной службы к этому устройству неприменим.
    {
        const auto key="apps";
        const auto expected=options.value(key).toMap();
        const auto available=actual.value(key).toMap();
        for (auto it=expected.cbegin();it!=expected.cend();++it)
            if (it.key()!=tested && !available.contains(it.key())) matched=false;
    }
    snapshot["captured"]=captured;
    snapshot["managed"]=!targetSerial.isEmpty();
    snapshot["package"]=tested;
    if (targetSerial.isEmpty()) return snapshot;
    snapshot["imageId"]=cfg.imageId;
    snapshot["avd"]=cfg.name;
    if (matchesTarget(active)) {
        snapshot["profile"]=active.title;
        snapshot["profileId"]=active.id;
        snapshot["profileUuid"]=active.uuid;
        snapshot["profileMatched"]=matched;
        // Фактические измерения остаются на верхнем уровне снимка.
        QVariantMap settings{{"coldBoot",active.coldBoot},{"logLevels",active.logLevels},
                             {"isolated",cfg.isIsolated()}};
        if (active.ramMiB) settings["ramMiB"]=active.ramMiB;
        if (active.cores) settings["cores"]=active.cores;
        if (active.width) settings["width"]=active.width;
        if (active.height) settings["height"]=active.height;
        if (active.dpi) settings["dpi"]=active.dpi;
        if (!options.isEmpty()) settings["options"]=options;
        snapshot["profileSettings"]=settings;
    }
    for (const auto key:{"packages","disabled"}) {
        auto items=snapshot.value(key).toStringList();
        items.removeAll(tested);
        snapshot[key]=items;
    }
    return snapshot;
}
