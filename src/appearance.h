#pragma once
#include <QIcon>
#include <QWidget>
#include <QVariantMap>
class QApplication;
namespace UiLab {
void applyTheme(QApplication &app);
QIcon icon(const QString &key, const QString &color="#563c59");
QIcon brand();
class DeviceArt final : public QWidget {
public:
    explicit DeviceArt(QWidget *parent=nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
};
class Plot : public QWidget {
public:
    explicit Plot(QWidget *parent=nullptr);
    void updateData(const QVariantList &samples);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QVariantList data;
};
}
