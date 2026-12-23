#include "window/inc/settings_page.hpp"
#include "window/inc/appearance.hpp"
#include "core/inc/localization.hpp"
#include "core/inc/paths.hpp"
#include "setup/inc/installer.hpp"
#include "ui_settings.h"

#include <QDesktopServices>
#include <QEvent>
#include <QFileDialog>
#include <QSignalBlocker>

using namespace UiLab;

SettingsPage::SettingsPage(const Lab::Config &initial,QWidget *parent)
    : QWidget(parent),ui(std::make_unique<Ui::Settings>()),cfg(initial) {
    ui->setupUi(this);
    ui->themePicker->setCurrentIndex(currentTheme()==Theme::Dark ? 1 : 0);
    connect(ui->themePicker,&QComboBox::currentIndexChanged,this,[this](int index){
        if (!setTheme(index==1 ? Theme::Dark : Theme::Light))
            emit message(tr("Тема изменена только до закрытия DroidPulse. Не удалось сохранить настройки."),true);
    });
    // Названия языков читаются на родном языке даже при ошибочном выборе.
    ui->languagePicker->addItem(QStringLiteral("Русский"),"ru");
    ui->languagePicker->addItem(QStringLiteral("English"),"en");
    ui->languagePicker->setCurrentIndex(ui->languagePicker->findData(Lab::languageCode()));
    connect(ui->languagePicker,&QComboBox::currentIndexChanged,this,[this] {
        const auto choice=ui->languagePicker->currentData().toString();
        if (!Lab::setLanguage(choice)) {
            const QSignalBlocker blocker(ui->languagePicker);
            ui->languagePicker->setCurrentIndex(ui->languagePicker->findData(Lab::languageCode()));
            emit message(tr("Не удалось сохранить выбранный язык."),true);
        }
    });
    for (auto *title:{ui->pathsTitle,ui->componentsTitle,ui->dataTitle}) setRole(title,"subtitle");
    for (auto *rule:{ui->pathsRule,ui->toolsRule,ui->languageRule}) setRole(rule,"rule");
    setButtonIcon(ui->setupBtn,"save");
    setButtonIcon(ui->applyBtn,"settings");
    setButtonIcon(ui->dataBtn,"open");
    setRole(ui->dataPath,"caption");
    ui->dataPath->setText(QDir::toNativeSeparators(Lab::dataRoot()));

    auto directory=[this](QLineEdit *edit,QPushButton *choose) {
        setButtonIcon(choose,"open");
        connect(choose,&QPushButton::clicked,this,[this,edit]{
            QString dir=QFileDialog::getExistingDirectory(this,tr("Выбор папки"),edit->text());
            if (!dir.isEmpty()) edit->setText(QDir::toNativeSeparators(dir));
        });
    };
    directory(ui->sdkPath,ui->chooseSdk);
    directory(ui->avdPath,ui->chooseAvd);
    setConfig(initial);
    connect(ui->sdkPath,&QLineEdit::textChanged,this,&SettingsPage::updateActions);
    connect(ui->avdPath,&QLineEdit::textChanged,this,&SettingsPage::updateActions);
    connect(ui->setupBtn,&QPushButton::clicked,this,&SettingsPage::setupRequested);
    connect(ui->imagesBtn,&QPushButton::clicked,this,&SettingsPage::imagesRequested);
    connect(ui->applyBtn,&QPushButton::clicked,this,&SettingsPage::apply);
    connect(ui->probeBtn,&QPushButton::clicked,this,&SettingsPage::checkRequested);
    connect(ui->dataBtn,&QPushButton::clicked,this,[]{QDesktopServices::openUrl(QUrl::fromLocalFile(Lab::dataRoot()));});
}

SettingsPage::~SettingsPage() = default;

void SettingsPage::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type()!=QEvent::LanguageChange) return;
    const QSignalBlocker language(ui->languagePicker),theme(ui->themePicker);
    ui->retranslateUi(this);
    ui->languagePicker->setCurrentIndex(ui->languagePicker->findData(Lab::languageCode()));
    refresh();
}

bool SettingsPage::dirty() const {
    return QDir::fromNativeSeparators(ui->sdkPath->text().trimmed())!=QDir::fromNativeSeparators(cfg.sdk) ||
           QDir::fromNativeSeparators(ui->avdPath->text().trimmed())!=QDir::fromNativeSeparators(cfg.avd);
}

void SettingsPage::setLocked(bool value) {
    if (locked==value) return;
    locked=value;
    updateActions();
}

void SettingsPage::updateActions() {
    const bool pending=dirty();
    ui->applyBtn->setEnabled(!locked && pending);
    ui->setupBtn->setEnabled(!locked && !pending);
    ui->imagesBtn->setEnabled(!locked && !pending);
    ui->probeBtn->setEnabled(!locked && !pending);
    ui->chooseSdk->setEnabled(!locked);
    ui->chooseAvd->setEnabled(!locked);
    ui->sdkPath->setReadOnly(locked);
    ui->avdPath->setReadOnly(locked);
}

void SettingsPage::setConfig(const Lab::Config &next) {
    cfg=next;
    ui->sdkPath->setText(QDir::toNativeSeparators(cfg.sdk));
    ui->avdPath->setText(QDir::toNativeSeparators(cfg.avd));
    refresh();
}

void SettingsPage::setLaunchTarget(const Lab::Config &target) {
    if (cfg==target) return;
    cfg=target;
    refresh();
}

void SettingsPage::apply() {
    if (locked) return emit message(tr("Перед сменой настроек завершите сеанс."),true);
    auto next=cfg;
    next.sdk=QDir::fromNativeSeparators(ui->sdkPath->text().trimmed());
    next.avd=QDir::fromNativeSeparators(ui->avdPath->text().trimmed());
    if (!QDir::isAbsolutePath(next.sdk) || !QDir::isAbsolutePath(next.avd))
        return emit message(tr("Укажите полные пути к Android SDK и папке AVD."),true);
    for (const auto &path:{next.sdk,next.avd})
        if (QFileInfo::exists(path) && !QFileInfo(path).isDir())
            return emit message(tr("Выберите папку вместо файла %1.").arg(QDir::toNativeSeparators(path)),true);
    next.sdk=QDir::cleanPath(next.sdk);
    next.avd=QDir::cleanPath(next.avd);
    emit configChanged(next);
}

void SettingsPage::refresh() {
    const auto state=[](QLabel *label,bool installed){
        label->setText(installed?tr("●  Установлен"):tr("○  Отсутствует"));
        setTone(label,installed?"ready":"missing");
    };
    QDir tools(cfg.sdk+'/'+Lab::SdkTools::buildTools);
    bool aapt=false;
    for (const auto &d:tools.entryList(QDir::Dirs|QDir::NoDotAndDotDot))
        if (QFileInfo(tools.filePath(d+'/'+Lab::SdkTools::aapt2)).isFile()) {aapt=true;break;}
    const bool adb=QFileInfo(Lab::adbPath(cfg.sdk)).isFile();
    const bool emulator=QFileInfo(Lab::emulatorPath(cfg.sdk)).isFile();
    const bool image=cfg.imageInstalled();
    state(ui->adbState,adb);
    state(ui->aaptState,aapt);
    state(ui->emulatorState,emulator);
    state(ui->imageState,image);
    const auto target=cfg.image().label();
    ui->imageTitle->setText(target);
    ui->imageState->setAccessibleDescription(target);
    ui->setupBtn->setVisible((!image || !adb || !emulator || !aapt) &&
                             !SdkInstaller::missing(cfg.sdk,cfg.imageId).isEmpty());
    updateActions();
}
