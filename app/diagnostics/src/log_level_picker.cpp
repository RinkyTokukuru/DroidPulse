#include "diagnostics/inc/log_level_picker.hpp"
#include "ui_loglevelpicker.h"

#include <QEvent>
#include <QSignalBlocker>

namespace Diagnostics {
LogLevelPicker::LogLevelPicker(QWidget *parent)
    : QWidget(parent), ui(std::make_unique<Ui::LogLevelPicker>())
{
    ui->setupUi(this);
    boxes = {ui->levelVerbose, ui->levelDebug, ui->levelInfo, ui->levelWarn, ui->levelError, ui->levelFatal};
    setFocusProxy(ui->allLevels);
    for (size_t i = 0; i < boxes.size(); ++i) {
        connect(boxes[i], &QCheckBox::toggled, this, [this, bit = 1 << i](bool on) {
            setLevels(on ? selected | bit : selected & ~bit);
        });
    }
    connect(ui->allLevels, &QPushButton::clicked, this, [this]{ setLevels(Lab::LogLevels::all); });
    connect(ui->warningLevels, &QPushButton::clicked, this, [this]{ setLevels(8 | 16 | 32); });
    connect(ui->errorLevels, &QPushButton::clicked, this, [this]{ setLevels(16 | 32); });
}

LogLevelPicker::~LogLevelPicker() = default;

void LogLevelPicker::setLevels(int mask)
{
    if (!Lab::LogLevels::valid(mask)) mask = Lab::LogLevels::all;
    if (mask == selected) return;
    selected = mask;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const QSignalBlocker blocker(boxes[i]);
        const int bit = 1 << i;
        boxes[i]->setChecked(selected & bit);
        // Сначала нужно выбрать другой уровень, затем можно снять последний флажок.
        boxes[i]->setEnabled(selected != bit);
    }
    emit levelsChanged(selected);
}

QStringList LogLevelPicker::checkedNames() const
{
    QStringList names;
    for (auto *box : boxes) if (box->isChecked()) names.append(box->text());
    return names;
}

void LogLevelPicker::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);
        emit labelsChanged();
    }
}
} // namespace Diagnostics
