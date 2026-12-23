#include "window/inc/screenshot_dialog.hpp"
#include "ui_screenshot_dialog.h"

#include <QEvent>
#include <QPixmap>

ScreenshotDialog::ScreenshotDialog(const QPixmap &screenshot,QWidget *parent)
    : QDialog(parent),form(std::make_unique<Ui::ScreenshotDialog>()) {
    form->setupUi(this);
    setAttribute(Qt::WA_DeleteOnClose);
    form->image->setPixmap(screenshot);
    form->image->resize(screenshot.deviceIndependentSize().toSize());
    if (parent) resize(parent->size());
}

ScreenshotDialog::~ScreenshotDialog() = default;

void ScreenshotDialog::changeEvent(QEvent *event) {
    QDialog::changeEvent(event);
    if (event->type()==QEvent::LanguageChange) form->retranslateUi(this);
}
