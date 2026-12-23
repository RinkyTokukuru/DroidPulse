#include "core/inc/process_runner.hpp"

#include <QCoreApplication>
#include <QProcess>
#include <QTimer>
#include <memory>
#include <utility>

QString ProcessRunner::brief(const QString &text)
{
    return text.trimmed().right(900);
}

ProcessRunner::~ProcessRunner()
{
    for (auto *process : findChildren<QProcess *>(Qt::FindDirectChildrenOnly)) {
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
}

void ProcessRunner::run(const QString &exe, const QStringList &args, Completion done,
                            int timeoutMs, int maxBytes, bool mergeChannels)
{
    auto *proc = new QProcess(this);
    if (mergeChannels) proc->setProcessChannelMode(QProcess::MergedChannels);
    auto *timeout = new QTimer(proc);
    timeout->setSingleShot(true);
    struct Output {
        QByteArray out, err;
        QString error;
    };
    auto data = std::make_shared<Output>();
    auto read = [proc, data, maxBytes, mergeChannels] {
        data->out += proc->readAllStandardOutput();
        if (!mergeChannels) data->err += proc->readAllStandardError();
        if (data->out.size() + data->err.size() > maxBytes) {
            data->error = QCoreApplication::translate("ProcessRunner", "Превышен допустимый размер ответа.");
            proc->kill();
        }
    };
    auto finish = [this, proc, data, timeout, read, done = std::move(done)](bool ok) {
        proc->disconnect(this);
        timeout->stop();
        read();
        if (!ok && data->error.isEmpty()) {
            data->error = brief(QString::fromUtf8(data->err));
            if (data->error.isEmpty()) data->error = brief(QString::fromUtf8(data->out));
            if (data->error.isEmpty()) data->error = proc->errorString();
        }
        proc->deleteLater();
        done(ok && data->error.isEmpty(), data->out, data->error);
    };
    connect(proc, &QProcess::readyReadStandardOutput, this, read);
    connect(proc, &QProcess::readyReadStandardError, this, read);
    connect(proc, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finish(false);
    });
    connect(proc, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(code == 0 && status == QProcess::NormalExit);
    });
    connect(timeout, &QTimer::timeout, this, [data, proc] {
        data->error = QCoreApplication::translate("ProcessRunner", "Превышено время ожидания команды.");
        proc->kill();
    });
    timeout->start(timeoutMs);
    proc->start(exe, args, QIODevice::ReadOnly);
}
