#pragma once

#include "platform.h"
#include <QObject>
#include <QStringList>
#include <atomic>

class QThread;

class SdkInstaller final : public QObject
{
    Q_OBJECT
public:
    explicit SdkInstaller(QObject *parent = nullptr);
    ~SdkInstaller() override;

    static QStringList missing(const QString &sdkRoot, Lab::AndroidMode mode);
    static qint64 downloadSize(const QString &sdkRoot, Lab::AndroidMode mode);
    void start(const QString &sdkRoot, Lab::AndroidMode mode);
    void cancel();

signals:
    void progress(QString text, qint64 doneBytes, qint64 totalBytes);
    void finished(bool success, QString text);

private:
    friend class InstallerTest;
    static bool verified(int index, qint64 size, const QByteArray &sha1Hex);
    void install(const QString &sdkRoot, Lab::AndroidMode mode);
    QThread *job = nullptr;
    std::atomic_bool canceled{false};
};
