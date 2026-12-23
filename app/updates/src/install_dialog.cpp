#include "updates/inc/install_dialog.hpp"
#include "ui_installdialog.h"

#include <QEvent>

InstallDialog::InstallDialog(QWidget *parent)
    : QDialog(parent), ui(std::make_unique<Ui::InstallDialog>())
{
    ui->setupUi(this);
    connect(ui->cancel, &QPushButton::clicked, this, &InstallDialog::reject);
}

InstallDialog::~InstallDialog() = default;

void InstallDialog::setProgress(qint64 done, qint64 total)
{
    if (stage == Stage::Downloading && total > 0)
        ui->bar->setValue(int(100.0 * qBound<qint64>(0, done, total) / total));
}

void InstallDialog::reject()
{
    if (stage != Stage::Downloading) return;
    stage = Stage::Cancelling;
    updateStage();
    emit cancelRequested();
}

bool InstallDialog::beginPreparation()
{
    if (stage != Stage::Downloading) return false;
    stage = Stage::Preparing;
    ui->bar->setRange(0, 0);
    updateStage();
    return true;
}

void InstallDialog::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if (event->type() != QEvent::LanguageChange) return;
    ui->retranslateUi(this);
    updateStage();
}

void InstallDialog::updateStage()
{
    ui->cancel->setEnabled(stage == Stage::Downloading);
    if (stage == Stage::Preparing)
        ui->text->setText(tr("Проверяем комплект и готовим перезапуск…"));
    else if (stage == Stage::Cancelling)
        ui->text->setText(tr("Отменяем загрузку…"));
}
