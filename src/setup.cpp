#include "setup.h"
#include "installer.h"
#include "platform.h"
#include "appearance.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <QStorageInfo>

QString SetupDialog::managedSdk() { return Lab::dataRoot()+"/sdk"; }

QComboBox *SetupDialog::modePicker(Lab::AndroidMode mode) {
    auto *combo=new QComboBox;
    combo->setObjectName("androidMode");
    combo->setAccessibleName("Режим эмулятора");
    combo->addItem("Облегчённый   ·   AOSP без сервисов Google",int(Lab::AndroidMode::Light));
    combo->addItem("Совместимый   ·   Google Play Services",int(Lab::AndroidMode::Compatible));
    combo->setCurrentIndex(combo->findData(int(mode)));
    return combo;
}

Lab::AndroidMode SetupDialog::selectedMode() const {
    return Lab::AndroidMode(picker->currentData().toInt());
}

SetupDialog::SetupDialog(const QString &sdk, Lab::AndroidMode mode, QWidget *parent)
    : QDialog(parent), installer(new SdkInstaller(this)), picker(modePicker(mode)) {
    setWindowTitle("Установка Android  ·  DroidPulse");
    resize(670,620);
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(26,22,26,22);
    layout->setSpacing(12);
    auto *title=new QLabel("Подготовка Android");
    title->setObjectName("title");
    layout->addWidget(title);
    layout->addWidget(picker);
    auto *summary=new QLabel("Для каждого режима создаётся отдельный телефон. Приложения и их данные хранятся отдельно, история проверок общая.");
    summary->setWordWrap(true);
    layout->addWidget(summary);
    auto *list=new QLabel;
    list->setTextFormat(Qt::PlainText); list->setObjectName("subtitle");list->setWordWrap(true);
    layout->addWidget(list);
    auto *storage=new QLabel;
    storage->setWordWrap(true); storage->setObjectName("caption");storage->setTextFormat(Qt::PlainText);
    layout->addWidget(storage);
    QFile license(":/android-sdk-license.txt");
    QByteArray terms;
    if(license.open(QIODevice::ReadOnly)) terms=license.readAll();
    auto *box=new QPlainTextEdit(QString::fromUtf8(terms));
    box->setReadOnly(true); box->setObjectName("terms"); box->setMinimumHeight(98);
    box->setAccessibleName("Условия использования Android SDK");
    layout->addWidget(box,1);
    auto *agree=new QCheckBox("Я принимаю условия лицензии Android SDK");
    agree->setObjectName("licenseConsent");
    layout->addWidget(agree);
    auto *progress=new QProgressBar;
    progress->setRange(0,1000);progress->setValue(0); progress->setTextVisible(false); progress->hide();
    layout->addWidget(progress);
    auto *hint=new QLabel;
    hint->setWordWrap(true);hint->setObjectName("caption");hint->setTextFormat(Qt::PlainText);
    layout->addWidget(hint);
    auto *buttons=new QHBoxLayout;
    auto *cancel=new QPushButton("Позже");
    auto *go=new QPushButton("Скачать и установить");
    go->setObjectName("primary"); go->setEnabled(false);
    buttons->addWidget(cancel); buttons->addStretch(); buttons->addWidget(go);
    layout->addLayout(buttons);
    connect(cancel,&QPushButton::clicked,this,&SetupDialog::reject);
    auto updatePackages=[=,this]{
        const auto missing=SdkInstaller::missing(sdk,selectedMode());
        const auto total=SdkInstaller::downloadSize(sdk,selectedMode());
        const QStorageInfo disk(Lab::dataRoot());
        const bool ready=missing.isEmpty();
        list->setText(ready ? "Все компоненты уже установлены" : missing.join("   ·   "));
        storage->setText(QString("Загрузка   %1      /      Свободно   %2\n%3").arg(
            Lab::prettySize(total),disk.isValid()?Lab::prettySize(disk.bytesAvailable()):QString("—"),QDir::toNativeSeparators(sdk)));
        box->setVisible(!ready);
        agree->setVisible(!ready);
        agree->setChecked(false);
        hint->setStyleSheet({});
        hint->setText(ready?"Можно использовать выбранный режим без загрузки.":terms.isEmpty()?
            "Файл лицензии недоступен. Проверьте комплект программы.":
            "Компоненты будут загружены с серверов Google. Понадобится место для распаковки образа и данных телефона.");
        go->setText(ready?"Использовать":"Скачать и установить");
        go->setEnabled(ready);
    };
    connect(picker,&QComboBox::currentIndexChanged,this,updatePackages);
    connect(agree,&QCheckBox::toggled,this,[=](bool on){go->setEnabled(on && !terms.isEmpty());});
    updatePackages();
    connect(go,&QPushButton::clicked,this,[=,this]{
        if (running) return;
        if (SdkInstaller::missing(sdk,selectedMode()).isEmpty()) {accept();return;}
        if (!agree->isChecked() || terms.isEmpty()) return;
        QSettings prefs(Lab::dataRoot()+"/settings.ini",QSettings::IniFormat);
        prefs.setValue("android/licenseSha256",QCryptographicHash::hash(terms,QCryptographicHash::Sha256).toHex());
        prefs.setValue("android/acceptedUtc",QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        prefs.sync();
        if (prefs.status()!=QSettings::NoError) {hint->setText("Не удалось сохранить выбор. Проверьте доступ к папке данных.");return;}
        running=true; cancelling=false;
        picker->setEnabled(false);
        go->setEnabled(false);agree->setEnabled(false);cancel->setText("Отменить");
        hint->setStyleSheet({});hint->setText("Подготовка загрузки…");
        progress->setValue(0); progress->show();
        installer->start(sdk,selectedMode());
    });
    connect(installer,&SdkInstaller::progress,this,[=,this](const QString &text,qint64 done,qint64 all){
        if(!running) return;
        hint->setText(cancelling?"Отмена…":text+QString("    %1 / %2").arg(Lab::prettySize(done),Lab::prettySize(all)));
        progress->setValue(all>0?qBound(0,int(done*1000/all),1000):0);
    });
    connect(installer,&SdkInstaller::finished,this,[=,this](bool ok,const QString &text){
        running=false;
        if(ok){ accept();return; }
        if(cancelling){ QDialog::reject();return; }
        picker->setEnabled(true);
        updatePackages();
        progress->hide();hint->setStyleSheet("color:#a12718");hint->setText(text);
        go->setText("Повторить");cancel->setText("Закрыть");agree->setEnabled(true);
    });
}
void SetupDialog::reject(){
    if(!running){ QDialog::reject();return; }
    if(!cancelling){ cancelling=true;installer->cancel(); }
}
void SetupDialog::closeEvent(QCloseEvent *event) {
    if(running) {event->ignore();reject();return;}
    QDialog::closeEvent(event);
}
