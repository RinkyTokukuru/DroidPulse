#pragma once
#include <QString>
#include <QVariantMap>
#include <QSettings>
namespace Lab {
QString dataRoot();
enum class AndroidMode { Light, Compatible };
struct Config {
    QString sdk, avd, name;
    AndroidMode mode = AndroidMode::Compatible;
    QString lightName = "APK_Lab_34_AOSP";
    QString compatibleName = "APK_Lab_34";
    static Config read();
    void setMode(AndroidMode mode);
    void save() const;
    QString profileError() const;
    QString createProfile() const;
    QString imageDir() const;
};
QVariantMap fingerprint(const QString &path);
QString clockText(qint64 timestamp);
QString prettySize(qint64 bytes);
}
