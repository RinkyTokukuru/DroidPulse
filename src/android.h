#pragma once

#include <QObject>
#include <QElapsedTimer>
#include <QHash>
#include <QTimer>
#include <QVariantMap>
#include <functional>

class QProcess;

class AndroidController final : public QObject
{
    Q_OBJECT
public:
    explicit AndroidController(QObject *parent = nullptr);
    ~AndroidController() override;

    void configure(const QString &sdkRoot, const QString &avdHome, const QString &avdName);
    void refreshDevices();
    QString deviceAvd(const QString &serial) const;
    void selectDevice(const QString &serial);
    void startEmulator(bool cold = false);
    void checkAcceleration();
    void checkDevice();
    void analyze(const QString &path);
    void install(const QString &path);
    void launch(const QString &packageName);
    void stop(const QString &packageName);
    void restart(const QString &packageName);
    void clearData(const QString &packageName);
    void rotate();
    void screenshot(const QString &outputFile);
    void beginMonitor(const QString &packageName);
    void endMonitor();

signals:
    void devicesChanged(QStringList serials);
    void emulatorReady(QString serial);
    void emulatorFailed();
    void deviceInfo(QString serial,int api,QString abi);
    void analyzed(QString path, QVariantMap info);
    void installed(QString path, bool success);
    void logLine(QString line);
    void metrics(QVariantMap data);
    void screenshotReady(QString path, bool ok);
    void message(QString text, bool error);

private:
    using Completion = std::function<void(bool, QByteArray, QString)>;
    void run(const QString &exe, const QStringList &args, Completion done,
             int timeoutMs = 15000, int maxBytes = 16 * 1024 * 1024, bool mergeChannels = false);
    void adb(const QStringList &args, Completion done, int timeoutMs = 15000);
    void probeAcceleration(std::function<void(bool, QString)> done);
    void invalidateDiscovery();
    void resolveAvds(const QStringList &devices, std::function<void()> done);
    void pollBoot();
    void findAvd(const QStringList &devices);
    void launchEmulator();
    void failBoot(const QString &reason);
    bool checkPackage(const QString &packageName);
    void forceStop(const QString &packageName, bool relaunch);
    void startLogcat();
    void consumeLogcat();
    void sample();
    void analyzeArchive(const QString &path, QVariantMap info, const QString &iconPath);

    QString m_adb, m_aapt, m_emulator, m_avdHome, m_avdName;
    QString m_serial, m_package;
    QHash<QString, QString> m_deviceAvds;
    bool m_refreshing = false;
    bool m_bootBusy = false;
    bool m_coldBoot = false;
    bool m_launched = false;
    bool m_bootAnnounced = false;
    bool m_sampling = false;
    bool m_logError = false;
    int m_bootAttempts = 0;
    quint64 m_bootGeneration = 0;
    quint64 m_deviceGeneration = 0;
    quint64 m_session = 0;
    QTimer m_bootTimer, m_sampleTimer;
    QElapsedTimer m_detailAge;
    QProcess *m_logcat = nullptr;
    QByteArray m_pending;
    QVariantMap m_lastMetrics;
};
