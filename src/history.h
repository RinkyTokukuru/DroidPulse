#pragma once

#include <QObject>
#include <QThread>
#include <QVariant>

// Used by both the session exporter and the filtered log viewer.
QString maskSecrets(QString text);

class SessionStore final : public QObject
{
    Q_OBJECT
public:
    explicit SessionStore(const QString &dataDir, QObject *parent = nullptr);
    ~SessionStore() override;

    void saveApk(const QString &path, const QVariantMap &info);
    void refreshLibrary();
    void refreshSessions();
    QString startSession(const QString &packageName, const QString &label,
                         const QString &version, const QString &device);
    void finishSession(const QString &id);
    void addLogs(const QString &id, const QVariantList &logs);
    void addMetrics(const QString &id, const QVariantMap &metrics);
    void addMark(const QString &id, qint64 ts, const QString &note,
                 const QString &screenshot, const QVariantMap &metrics);
    void loadSession(const QString &id);
    void exportSession(const QString &id, const QString &filePath);

signals:
    void libraryReady(QVariantList items);
    void sessionsReady(QVariantList sessions);
    void sessionReady(QString id, QVariantList logs, QVariantList metrics, QVariantList marks);
    void message(QString text, bool error);

private:
    struct Worker;
    Worker *worker;
    QThread thread;
};
