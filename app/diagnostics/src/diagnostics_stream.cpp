#include "diagnostics/inc/diagnostics_stream.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/monitor.hpp"

#include <QElapsedTimer>
#include <QMutex>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <deque>
#include <utility>
#include <variant>

using Diagnostics::Analyzer;

struct DiagnosticsStream::Mailbox {
    struct Logs {
        Analyzer::Batch batch;
        QVariantList records;
        QStringList raw;
    };
    struct Notice { QString text; bool error; };
    struct Start { quint64 attempt; bool success; };
    struct LaunchChanged { quint64 attempt; };
    using Result = std::variant<Logs, QStringList, QVariantMap, Notice, Start, LaunchChanged>;

    explicit Mailbox(DiagnosticsStream *stream) : owner(stream) {}

    DiagnosticsStream *const owner;
    QMutex mutex;
    std::deque<Result> pending;
    bool posted = false;
    // Только поток окна. Повторный вызов flush() из обработчика сигнала видит этот же остаток.
    std::deque<Result> ready;

    void wake()
    {
        QMetaObject::invokeMethod(owner, [this] { deliver(false); }, Qt::QueuedConnection);
    }

    void enqueue(Result result)
    {
        QMutexLocker lock(&mutex);
        // Пока окно занято отрисовкой, объединяем соседние порции без пересортировки событий.
        auto *next = std::get_if<Logs>(&result);
        auto *last = pending.empty() ? nullptr : std::get_if<Logs>(&pending.back());
        if (next && last && last->records.size() + next->records.size() <= 2048) {
            last->batch.entries.append(std::move(next->batch.entries));
            last->batch.alertKeys.append(std::move(next->batch.alertKeys));
            last->records.append(std::move(next->records));
            last->raw.append(std::move(next->raw));
        } else {
            pending.push_back(std::move(result));
        }
        if (!posted) {
            posted = true;
            wake();
        }
    }

    void deliver(bool synchronous)
    {
        {
            QMutexLocker lock(&mutex);
            if (ready.empty()) {
                ready.swap(pending);
            } else if (synchronous) {
                // Синхронно отдаём ровно накопленное к этому моменту. Новые данные не задержат flush().
                while (!pending.empty()) {
                    ready.push_back(std::move(pending.front()));
                    pending.pop_front();
                }
            }
        }
        QPointer<DiagnosticsStream> guard(owner);
        QElapsedTimer elapsed;
        elapsed.start();
        while (!ready.empty()) {
            auto result = std::move(ready.front());
            ready.pop_front();
            if (auto *logs = std::get_if<Logs>(&result)) {
                if (!logs->raw.isEmpty()) ready.emplace_front(std::move(logs->raw));
                emit owner->batchReady(std::move(logs->batch), std::move(logs->records));
            } else if (auto *lines = std::get_if<QStringList>(&result)) {
                emit owner->rawLines(std::move(*lines));
            } else if (auto *data = std::get_if<QVariantMap>(&result)) {
                emit owner->metrics(std::move(*data));
            } else if (auto *start = std::get_if<Start>(&result)) {
                if (start->attempt == owner->m_attempt) {
                    if (!start->success) owner->m_package.clear();
                    emit owner->monitorStarted(start->success);
                }
            } else if (auto *changed = std::get_if<LaunchChanged>(&result)) {
                if (changed->attempt == owner->m_attempt) {
                    owner->m_package.clear();
                    emit owner->launchChanged();
                }
            } else {
                auto &notice = std::get<Notice>(result);
                emit owner->message(std::move(notice.text), notice.error);
            }
            if (!guard) return;
            // Дать обработчикам ввода и отрисовке возможность поработать между порциями.
            if (!synchronous && elapsed.elapsed() >= 6) break;
        }
        if (!synchronous) {
            QMutexLocker lock(&mutex);
            if (ready.empty() && pending.empty()) posted = false;
            else wake();
        }
    }
};

struct DiagnosticsStream::Worker final : QObject {
    explicit Worker(Mailbox &output) : mailbox(output) {}

    Mailbox &mailbox;
    Adb *adb = nullptr;
    Monitor *monitor = nullptr;
    QTimer *timer = nullptr;
    Analyzer analyzer;
    QStringList raw;
    quint64 attempt = 0;

    void initialize()
    {
        adb = new Adb(this);
        monitor = new Monitor(*adb, this);
        timer = new QTimer(this);
        timer->setInterval(120);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, this, [this] {
            if (analyzer.waitingForProcess()) timer->start();
            else publish();
        });
        connect(monitor, &Monitor::monitorStarted, this, [this](bool success) {
            mailbox.enqueue(Mailbox::Start{attempt, success});
        });
        connect(monitor, &Monitor::launchChanged, this, [this] {
            publish();
            mailbox.enqueue(Mailbox::LaunchChanged{attempt});
        });
        connect(monitor, &Monitor::metrics, this, [this](QVariantMap data) {
            analyzer.setPids(data.value("pids").toStringList());
            mailbox.enqueue(std::move(data));
        });
        connect(monitor, &Monitor::message, this, [this](QString text, bool error) {
            mailbox.enqueue(Mailbox::Notice{std::move(text), error});
        });
        connect(monitor, &Monitor::logLine, this, [this](const QString &line) {
            raw.append(line);
            schedule(analyzer.appendLine(line));
        });
    }

    void schedule(bool full)
    {
        if (full) publish();
        else if (!timer->isActive()) timer->start();
    }

    void publish()
    {
        timer->stop();
        auto batch = analyzer.takeBatch();
        if (batch.entries.isEmpty()) return;
        QVariantList records;
        records.reserve(batch.entries.size());
        for (const auto &entry : std::as_const(batch.entries)) records.append(entry.toMap());
        mailbox.enqueue(Mailbox::Logs{std::move(batch), std::move(records), std::exchange(raw, {})});
    }
};

DiagnosticsStream::DiagnosticsStream(QObject *parent)
    : QObject(parent), m_mailbox(std::make_unique<Mailbox>(this)),
      m_thread(new QThread(this)), m_worker(new Worker(*m_mailbox))
{
    m_thread->setObjectName("DiagnosticsThread");
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::started, m_worker, &Worker::initialize);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread->start();
}

DiagnosticsStream::~DiagnosticsStream()
{
    m_thread->quit();
    m_thread->wait();
}

void DiagnosticsStream::configure(const QString &adbPath)
{
    if (m_adbPath == adbPath) return;
    if (!m_package.isEmpty()) endMonitor();
    m_adbPath = adbPath;
}

void DiagnosticsStream::selectDevice(const QString &serial, std::optional<QString> launchToken)
{
    if (m_serial == serial && m_launchToken == launchToken) return;
    if (!m_package.isEmpty()) endMonitor();
    m_serial = serial;
    m_launchToken = std::move(launchToken);
}

void DiagnosticsStream::beginMonitor(const QString &packageName)
{
    const auto error = Monitor::validationError(packageName, m_adbPath, m_serial);
    if (!error.isEmpty()) {
        emit message(error, true);
        emit monitorStarted(false);
        return;
    }
    if (m_package == packageName) return;
    if (!m_package.isEmpty()) endMonitor();
    m_package = packageName;
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, path = m_adbPath, serial = m_serial,
                                      token = m_launchToken, packageName, attempt = ++m_attempt] {
        worker->attempt = attempt;
        worker->publish();
        worker->analyzer.reset(packageName);
        worker->adb->configure(path);
        worker->adb->selectDevice(serial, token);
        worker->monitor->beginMonitor(packageName);
    }, Qt::QueuedConnection);
}

void DiagnosticsStream::refresh(const QString &packageName)
{
    if (m_package.isEmpty() || m_package != packageName) return;
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, packageName] {
        worker->monitor->refresh(packageName);
    }, Qt::QueuedConnection);
}

void DiagnosticsStream::addEvent(const QString &text, bool error)
{
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, text, error] {
        worker->schedule(worker->analyzer.addEvent(text, error));
    }, Qt::QueuedConnection);
}

void DiagnosticsStream::synchronize(bool stop)
{
    // Только окно ждёт работника. Работник передаёт результаты через очередь без ожидания окна.
    QMetaObject::invokeMethod(m_worker, [worker = m_worker, stop] {
        worker->monitor->drain();
        if (stop) worker->monitor->endMonitor();
        worker->publish();
    }, Qt::BlockingQueuedConnection);
    m_mailbox->deliver(true);
}

void DiagnosticsStream::endMonitor()
{
    ++m_attempt;
    m_package.clear();
    synchronize(true);
}

void DiagnosticsStream::flush()
{
    synchronize(false);
}
