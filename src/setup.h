#pragma once
#include <QDialog>
#include <QString>
#include "platform.h"
class SdkInstaller;
class QCloseEvent;
class QComboBox;

class SetupDialog final : public QDialog {
public:
    explicit SetupDialog(const QString &sdk, Lab::AndroidMode mode, QWidget *parent=nullptr);
    void reject() override;
    static QString managedSdk();
    static QComboBox *modePicker(Lab::AndroidMode mode);
    Lab::AndroidMode selectedMode() const;
protected:
    void closeEvent(QCloseEvent *event) override;
private:
    SdkInstaller *installer;
    QComboBox *picker;
    bool running=false;
    bool cancelling=false;
};
