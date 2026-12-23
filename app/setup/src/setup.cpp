#include "core/inc/formatting.hpp"
#include "core/inc/paths.hpp"
#include "core/inc/settings_keys.hpp"
#include "setup/inc/setup.hpp"
#include "setup/inc/installer.hpp"
#include "setup/inc/system_images_dialog.hpp"
#include "android/inc/platform.hpp"
#include "ui_setup.h"

#include <QCoreApplication>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDir>
#include <QDateTime>
#include <QEvent>
#include <QFile>
#include <QSettings>
#include <QStorageInfo>
#include <QStyle>

namespace {
void setHintError(QLabel *hint, bool error) {
    if (hint->property("setupError").toBool() == error) return;
    hint->setProperty("setupError",error);
    hint->style()->unpolish(hint);
    hint->style()->polish(hint);
    hint->update();
}
}

QString SetupDialog::managedSdk() { return Lab::defaultSdkPath(); }

void SetupDialog::manageImages(const Lab::Config &config, QWidget *parent)
{
    SystemImagesDialog dialog(config, parent);
    dialog.exec();
}

SetupDialog::SetupDialog(const QString &sdkRoot, const QString &imageId, QWidget *parent)
    : QDialog(parent), ui(std::make_unique<Ui::SetupDialog>()), sdk(sdkRoot),
      image(Lab::ImageCatalog::get(imageId)), installer(new SdkInstaller(this)) {
    ui->setupUi(this);
    QFile license(":/android-sdk-license.txt");
    if(license.open(QIODevice::ReadOnly)) terms=license.readAll();
    ui->terms->setPlainText(QString::fromUtf8(terms));
    connect(ui->cancel,&QPushButton::clicked,this,&SetupDialog::reject);
    connect(ui->licenseConsent,&QCheckBox::toggled,this,[this](bool on) {
        ui->primary->setEnabled(on && !terms.isEmpty() && !running && image.valid());
    });
    updatePackages();
    connect(ui->primary,&QPushButton::clicked,this,[this]{
        if (running || !image.valid()) return;
        if (SdkInstaller::missing(sdk,image.id,replacement.has_value()).isEmpty()) {accept();return;}
        if (!ui->licenseConsent->isChecked() || terms.isEmpty()) return;
        QSettings prefs(Lab::settingsPath(),QSettings::IniFormat);
        prefs.setValue(Lab::SettingsKeys::licenseSha256,QCryptographicHash::hash(terms,QCryptographicHash::Sha256).toHex());
        prefs.setValue(Lab::SettingsKeys::acceptedUtc,QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        prefs.sync();
        saveFailed=prefs.status()!=QSettings::NoError;
        if (saveFailed) {updatePackages();return;}
        running=true; cancelling=false;
        component.clear();
        failure.clear();
        ui->licenseConsent->setEnabled(false);
        ui->progress->setValue(0);
        ui->progress->show();
        updatePackages();
        if (replacement) installer->updateImage(*replacement);
        else installer->start(sdk,image.id);
    });
    connect(installer,&SdkInstaller::progress,this,[this](const QString &name,qint64 done,qint64 all,bool unpacking){
        if(!running) return;
        component=name;
        extracting=unpacking;
        doneBytes=done;
        totalBytes=all;
        updateProgress();
        ui->progress->setValue(all>0?qBound(0,int(done*1000/all),1000):0);
    });
    connect(installer,&SdkInstaller::finished,this,[this](bool ok,const QString &text){
        running=false;
        if(ok){ accept();return; }
        if(cancelling){ QDialog::reject();return; }
        failure=text;
        ui->licenseConsent->setEnabled(true);
        ui->licenseConsent->setChecked(false);
        ui->progress->hide();
        updatePackages();
    });
}

SetupDialog::~SetupDialog() = default;

void SetupDialog::changeEvent(QEvent *event) {
    QDialog::changeEvent(event);
    if (event->type()!=QEvent::LanguageChange) return;
    updatePackages();
}

void SetupDialog::updatePackages() {
    ui->retranslateUi(this);
    ui->platform->setText(image.label());
    const auto missing=SdkInstaller::missing(sdk,image.id,replacement.has_value());
    const auto total=SdkInstaller::downloadSize(sdk,image.id,replacement.has_value());
    const QStorageInfo disk(QDir(sdk).exists() ? sdk : Lab::dataRoot());
    const bool ready=missing.isEmpty();
    ui->subtitle->setText(ready ? QCoreApplication::translate("SetupDialog", "Все компоненты уже установлены") : missing.join("   ·   "));
    ui->caption->setText(QCoreApplication::translate("SetupDialog", "Загрузка   %1      /      Свободно   %2\n%3").arg(
        Lab::prettySize(total),disk.isValid()?Lab::prettySize(disk.bytesAvailable()):QString("—"),QDir::toNativeSeparators(sdk)));
    ui->terms->setVisible(!ready);
    ui->licenseConsent->setVisible(!ready);
    ui->primary->setEnabled(!running && image.valid() &&
                            (ready || (ui->licenseConsent->isChecked() && !terms.isEmpty())));
    if (replacement) {
        ui->title->setText(QCoreApplication::translate("SetupDialog", "Обновление образа Android"));
        ui->primary->setText(QCoreApplication::translate("SetupDialog", "Скачать и обновить"));
    }
    setHintError(ui->hint,saveFailed || !failure.isEmpty());
    if (running) {
        ui->cancel->setText(QCoreApplication::translate("SetupDialog", "Отменить"));
        updateProgress();
        return;
    }
    if (!failure.isEmpty()) {
        ui->primary->setText(QCoreApplication::translate("SetupDialog", "Повторить"));
        ui->cancel->setText(QCoreApplication::translate("SetupDialog", "Закрыть"));
    } else if (ready) {
        ui->primary->setText(QCoreApplication::translate("SetupDialog", "Использовать"));
    }
    if (saveFailed)
        ui->hint->setText(QCoreApplication::translate("SetupDialog", "Не удалось сохранить выбор. Проверьте доступ к папке данных."));
    else if (!failure.isEmpty())
        ui->hint->setText(failure);
    else
        ui->hint->setText(ready?QCoreApplication::translate("SetupDialog", "Дополнительная загрузка не требуется."):terms.isEmpty()?
            QCoreApplication::translate("SetupDialog", "Файл лицензии недоступен. Проверьте комплект программы."):
            QCoreApplication::translate("SetupDialog", "Компоненты будут загружены с серверов Google. Понадобится место для распаковки образа и данных телефона."));
}

void SetupDialog::updateProgress() {
    if (cancelling) ui->hint->setText(QCoreApplication::translate("SetupDialog", "Отмена…"));
    else if (component.isEmpty()) ui->hint->setText(QCoreApplication::translate("SetupDialog", "Подготовка загрузки…"));
    else {
        const auto stage=extracting ? QCoreApplication::translate("SdkInstaller", "Распаковка · %1")
                                    : QCoreApplication::translate("SdkInstaller", "Загрузка · %1");
        ui->hint->setText(stage.arg(component)+QString("    %1 / %2").arg(Lab::prettySize(doneBytes),Lab::prettySize(totalBytes)));
    }
}

void SetupDialog::reject(){
    if(!running){ QDialog::reject();return; }
    if(!cancelling){ cancelling=true;updateProgress();installer->cancel(); }
}
void SetupDialog::closeEvent(QCloseEvent *event) {
    if(running) {event->ignore();reject();return;}
    QDialog::closeEvent(event);
}
