#include "setup/inc/system_images_dialog.hpp"
#include "setup/inc/installer.hpp"
#include "setup/inc/setup.hpp"
#include "core/inc/formatting.hpp"
#include "core/inc/paths.hpp"
#include "ui_systemimages.h"

#include <QDir>
#include <QEvent>
#include <QHeaderView>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QStorageInfo>
#include <algorithm>

namespace {
using Lab::SystemImageManager;

enum Column { Name, Android, Api, Abi, Revision, Status, Size };

// Сравниваем ревизии и размеры по числам, независимо от подписей и единиц измерения.
class NumberItem final : public QTableWidgetItem {
public:
    NumberItem(const QString &label, qint64 value) : QTableWidgetItem(label)
    {
        setData(Qt::UserRole + 1, value);
    }

    bool operator<(const QTableWidgetItem &other) const override
    {
        return data(Qt::UserRole + 1).toLongLong() < other.data(Qt::UserRole + 1).toLongLong();
    }
};
}

SystemImagesDialog::SystemImagesDialog(const Lab::Config &config, QWidget *parent)
    : QDialog(parent), ui(std::make_unique<Ui::SystemImagesDialog>()), base(config), selectedId(config.imageId)
{
    ui->setupUi(this);
    auto *header = ui->imageTable->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(Name, QHeaderView::Stretch);
    header->setSectionResizeMode(Size, QHeaderView::Stretch);
    header->setSortIndicator(Name, Qt::AscendingOrder);
    ui->imageTable->verticalHeader()->setDefaultSectionSize(34);
    ui->sdkPath->setText(QDir::toNativeSeparators(base.sdk));
    ui->sdkPath->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    connect(ui->imageTable, &QTableWidget::itemSelectionChanged, this, [this] {
        selectedId = selected().imageId;
        details();
    });
    connect(ui->imageFilter, &QLineEdit::textChanged, this, &SystemImagesDialog::filter);
    connect(ui->closeButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui->primary, &QPushButton::clicked, this, &SystemImagesDialog::install);
    connect(ui->removeImage, &QPushButton::clicked, this, &SystemImagesDialog::remove);
    connect(ui->refreshImages, &QPushButton::clicked, this, &SystemImagesDialog::refresh);
    refresh();
}

SystemImagesDialog::~SystemImagesDialog() = default;

void SystemImagesDialog::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if (event->type() != QEvent::LanguageChange) return;
    ui->retranslateUi(this);
    refresh();
}

void SystemImagesDialog::refresh()
{
    auto cfg = base;
    for (const auto &image : Lab::ImageCatalog::all()) {
        cfg.imageId = image.id;
        states.insert(image.id, SystemImageManager::inspect(cfg));
    }
    const QStorageInfo disk(QDir(base.sdk).exists() ? base.sdk : Lab::dataRoot());
    ui->freeSpace->setText(disk.isValid() ? tr("Свободно %1").arg(Lab::prettySize(disk.bytesAvailable())) : QString{});
    filter();
}

void SystemImagesDialog::filter()
{
    auto *table = ui->imageTable;
    const QSignalBlocker block(table);
    table->setSortingEnabled(false);
    table->setRowCount(0);
    const auto terms = ui->imageFilter->text().simplified().split(' ', Qt::SkipEmptyParts);
    for (const auto &image : Lab::ImageCatalog::all()) {
        const auto label = image.label();
        if (std::any_of(terms.cbegin(), terms.cend(), [&](const QString &term) {
            return !label.contains(term, Qt::CaseInsensitive);
        })) continue;
        const auto info = states.value(image.id);
        const auto status = info.installed ?
            (info.revision && info.revision < image.revision ? tr("Есть обновление") : tr("Установлен")) :
            (info.present ? tr("Неполный образ") : tr("Не установлен"));
        const auto revision = info.installed ? info.revision : image.revision;
        const auto bytes = info.installed ? info.bytes : image.bytes;
        const auto size = (info.installed ? tr("На диске %1") : tr("Загрузка %1")).arg(Lab::prettySize(bytes));
        const int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, Name, new QTableWidgetItem(image.name));
        table->setItem(row, Android, new NumberItem(image.androidLabel, image.apiLevel));
        table->setItem(row, Api, new NumberItem(QString::number(image.apiLevel), image.apiLevel));
        table->setItem(row, Abi, new QTableWidgetItem(image.abi));
        table->setItem(row, Revision, new NumberItem(revision ? QStringLiteral("r%1").arg(revision) : QStringLiteral("—"), revision));
        table->setItem(row, Status, new QTableWidgetItem(status));
        table->setItem(row, Size, new NumberItem(size, bytes));
        for (int col = 0; col < table->columnCount(); ++col) {
            auto *cell = table->item(row, col);
            cell->setData(Qt::UserRole, image.id);
            cell->setTextAlignment(Qt::AlignCenter);
        }
    }
    table->setSortingEnabled(true);
    for (int row = 0; row < table->rowCount(); ++row) {
        if (table->item(row, Name)->data(Qt::UserRole).toString() != selectedId) continue;
        table->setCurrentCell(row, Name, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        break;
    }
    details();
}

Lab::Config SystemImagesDialog::selected() const
{
    auto cfg = base;
    const auto rows = ui->imageTable->selectionModel()->selectedRows(Name);
    cfg.imageId = rows.size() == 1 ? rows.first().data(Qt::UserRole).toString() : QString();
    return cfg;
}

void SystemImagesDialog::details()
{
    const auto cfg = selected();
    const auto &image = cfg.image();
    if (!image.valid()) {
        ui->primary->setText(tr("Установить"));
        ui->primary->setEnabled(false);
        ui->removeImage->setEnabled(false);
        ui->imageDetails->clear();
        ui->imageHint->setText(ui->imageTable->rowCount() ? QString() : tr("Образы не найдены."));
        ui->imageHint->setVisible(!ui->imageHint->text().isEmpty());
        return;
    }
    const auto info = states.value(image.id);
    const bool newer = info.installed && info.revision > 0 && info.revision < image.revision;
    const auto download = SdkInstaller::downloadSize(cfg.sdk, image.id, newer);
    ui->imageDetails->setText(tr("%1   ·   В каталоге r%2   ·   Всего к загрузке %3")
        .arg(image.label()).arg(image.revision).arg(Lab::prettySize(download)));
    QString warning = info.block;
    if (warning.isEmpty() && !info.device.isEmpty())
        warning = tr("Образ нужен устройству %1. Удаление недоступно.").arg(info.device);
    ui->imageHint->setText(warning);
    ui->imageHint->setVisible(!warning.isEmpty());
    ui->primary->setText(newer ? tr("Обновить образ") : tr("Установить"));
    ui->primary->setEnabled(info.block.isEmpty() && (!info.present || (newer && info.managed) ||
                           (info.installed && !newer && download > 0)));
    ui->removeImage->setEnabled(info.managed && info.block.isEmpty() && info.device.isEmpty());
}

void SystemImagesDialog::install()
{
    const auto cfg = selected();
    if (!cfg.image().valid()) return;
    const auto info = SystemImageManager::inspect(cfg);
    if (!info.block.isEmpty()) { refresh(); return; }
    SetupDialog dialog(cfg.sdk, cfg.imageId, this);
    if (info.managed && info.revision < cfg.image().revision) {
        dialog.replacement = cfg;
        dialog.updatePackages();
    }
    dialog.exec();
    refresh();
}

void SystemImagesDialog::remove()
{
    const auto cfg = selected();
    const auto &image = cfg.image();
    if (!image.valid()) return;
    const auto info = SystemImageManager::inspect(cfg);
    if (!info.managed || !info.block.isEmpty() || !info.device.isEmpty()) { refresh(); return; }
    const auto text = tr("Удалить %1 и освободить %2? Профили и данные устройств сохранятся.")
        .arg(image.label(), Lab::prettySize(info.bytes));
    if (QMessageBox::question(this, tr("Удаление образа"), text, QMessageBox::Yes | QMessageBox::Cancel,
                               QMessageBox::Cancel) != QMessageBox::Yes) return;
    const auto error = SystemImageManager::remove(cfg);
    refresh();
    if (!error.isEmpty()) QMessageBox::warning(this, tr("Удаление образа"), error);
}
