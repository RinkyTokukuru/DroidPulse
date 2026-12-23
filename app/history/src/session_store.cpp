#include "history/inc/session_store.hpp"
#include "history/inc/database.hpp"
#include "history/inc/report_exporter.hpp"
#include "history/inc/repository.hpp"
#include "core/inc/localization.hpp"
#include "core/inc/paths.hpp"
#include "diagnostics/inc/log_model.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QThreadPool>
#include <QUuid>
#include <memory>

// Keep Doxygen links pointed at the original names in the History namespace.
/** @cond */
using History::ItemKind;
using History::Repository;
/** @endcond */

struct SessionStore::Worker : QObject {
    SessionStore *owner;
    const QString databasePath;
    std::unique_ptr<History::Database> database;
    QThreadPool exporters{this};

    Worker(SessionStore *store, const QString &dir)
        : owner(store), databasePath(Lab::historyPath(dir))
    {
        exporters.setMaxThreadCount(1);
    }

    void close()
    {
        exporters.waitForDone();
        database.reset();
    }

    template<typename F>
    void queue(F job)
    {
        QMetaObject::invokeMethod(this, [this, job] {
            try {
                // Both construction and destruction of the connection run on this worker.
                if (!database)
                    database = std::make_unique<History::Database>(databasePath);
                Repository repository(*database);
                job(repository);
            } catch (const QString &error) {
                emit owner->storageError(SessionStore::tr("История DroidPulse. %1").arg(error));
            }
        }, Qt::QueuedConnection);
    }
};

SessionStore::SessionStore(const QString &dataDir, QObject *parent)
    : QObject(parent), worker(new Worker(this, dataDir))
{
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    thread.setObjectName("StorageThread");
    thread.start();
}

SessionStore::~SessionStore()
{
    // Drain queued batches before dropping the SQLite connection.
    QMetaObject::invokeMethod(worker, &Worker::close, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

void SessionStore::saveApk(const QString &path, const QVariantMap &info)
{
    worker->queue([path, info](Repository &repo) { repo.saveApk(path, info); });
    refreshLibrary();
}

void SessionStore::removeApk(const QString &path)
{
    worker->queue([path](Repository &repo) { repo.removeApk(path); });
    refreshLibrary();
}

void SessionStore::refreshLibrary()
{
    worker->queue([this](Repository &repo) { emit libraryReady(repo.library()); });
}

void SessionStore::refreshSessions()
{
    worker->queue([this](Repository &repo) { emit sessionsReady(repo.sessions()); });
}

QString SessionStore::startSession(const QString &packageName, const QString &label,
                                   const QString &version, const QString &device, const QVariantMap &environment)
{
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto now = QDateTime::currentMSecsSinceEpoch();
    worker->queue([id, packageName, label, version, device, now, environment](Repository &repo) {
        repo.startSession(id, packageName, label, version, device, now, environment);
    });
    refreshSessions();
    return id;
}

void SessionStore::finishSession(const QString &id)
{
    const auto now = QDateTime::currentMSecsSinceEpoch();
    worker->queue([id, now](Repository &repo) { repo.finishSession(id, now); });
    refreshSessions();
}

void SessionStore::addLogs(const QString &id, const QVariantList &logs)
{
    if (!logs.isEmpty())
        worker->queue([id, logs](Repository &repo) { repo.insertRecords(id, ItemKind::Log, logs); });
}

void SessionStore::addMetrics(const QString &id, const QVariantMap &metrics)
{
    worker->queue([id, metrics](Repository &repo) { repo.insertRecords(id, ItemKind::Metric, {metrics}); });
}

void SessionStore::addMark(const QString &id, qint64 ts, const QString &note,
                           const QString &screenshot, const QVariantMap &metrics)
{
    const QVariantMap mark{{"ts", ts}, {"note", note}, {"screenshot", screenshot}, {"metrics", metrics}};
    worker->queue([id, mark](Repository &repo) { repo.insertRecords(id, ItemKind::Mark, {mark}); });
}

void SessionStore::loadSession(const QString &id)
{
    worker->queue([this, id](Repository &repo) {
        const auto view = repo.loadSession(id);
        // Для контекста отметок читаем больше строк, чем вмещает сама таблица.
        if (view.logs.size() > Diagnostics::LogModel::capacity)
            emit message(tr("В таблице последние %1 строк. Экспорт содержит весь журнал.")
                             .arg(QLocale(Lab::languageCode()).toString(Diagnostics::LogModel::capacity)), false);
        emit sessionReady(id, view.logs, view.metrics, view.marks, view.environment, view.truncated);
    });
}

void SessionStore::exportSession(const QString &id, const QString &filePath)
{
    worker->queue([this, id, filePath, language = Lab::languageCode()](Repository &) {
        worker->exporters.start([this, id, filePath, language, path = worker->databasePath] {
            try {
                const Lab::LanguageScope scope(language);
                History::exportReport(path, id, filePath);
            } catch (const QString &error) {
                emit message(QCoreApplication::translate("SessionStore", "Не удалось сохранить отчёт. %1").arg(error), true);
                return;
            }
            emit message(QCoreApplication::translate("SessionStore", "Отчёт сохранён в %1").arg(QDir::toNativeSeparators(filePath)), false);
        });
    });
}
