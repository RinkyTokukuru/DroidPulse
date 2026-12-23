#include "android/inc/monitor.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/android_parsers.hpp"
#include "android/inc/timeouts.hpp"

#include <QProcess>
#include <utility>

namespace Timeouts = Lab::Android::Timeouts;

Monitor::Monitor(Adb &adb, QObject *parent) : QObject(parent), m_adb(adb)
{
    m_sampleTimer.setInterval(Timeouts::sampleIntervalMs);
    connect(&m_sampleTimer, &QTimer::timeout, this, &Monitor::sample);
}

Monitor::~Monitor()
{
    for (auto *process : findChildren<QProcess *>(Qt::FindDirectChildrenOnly)) {
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(Timeouts::logStopMs);
        }
    }
}

void Monitor::refresh(const QString &packageName)
{
    if (m_package != packageName) return;
    m_detailAge.invalidate();
    sample();
}

QString Monitor::validationError(const QString &packageName, const QString &adbPath, const QString &serial)
{
    if (!AndroidParsers::validPackage(packageName))
        return tr("Имя пакета Android не задано или содержит недопустимые символы.");
    if (serial.isEmpty() || adbPath.isEmpty())
        return tr("Для мониторинга нужны ADB и выбранное устройство.");
    return {};
}

void Monitor::beginMonitor(const QString &packageName)
{
    const auto error = validationError(packageName, m_adb.executable(), m_adb.serial());
    if (!error.isEmpty()) {
        emit message(error, true);
        return;
    }
    if (m_package == packageName && m_sampleTimer.isActive()) return;
    endMonitor();
    const auto &token = m_adb.selectedToken();
    m_emulator = token.has_value() || m_adb.serial().startsWith("emulator-");
    m_bootId = token ? QUuid(*token) : QUuid{};
    if (token && m_bootId.isNull()) return emit launchChanged();
    m_package = packageName;
    m_startPending = true;
    m_sampleTimer.start();
    startLogcat();
}

void Monitor::endMonitor()
{
    ++m_session;
    m_startPending = false;
    m_waitingForBootId = false;
    m_sampleTimer.stop();
    m_detailAge.invalidate();
    m_sampling = false;
    m_package.clear();
    m_lastMetrics.clear();
    m_logError = false;
    m_pending.clear();
    if (auto *proc = std::exchange(m_logcat, nullptr)) {
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            connect(proc, &QProcess::finished, proc, &QObject::deleteLater);
            proc->kill();
        } else {
            proc->deleteLater();
        }
    }
}

QString Monitor::launchGuard() const
{
    if (!m_emulator) return {};
    // Отдельный вызов adb оставил бы окно для смены устройства до открытия потока.
    // В команду попадает только UUID, заново представленный в стандартном формате.
    QString guard = "boot=$(cat /proc/sys/kernel/random/boot_id) || exit 1; echo \"$boot\"; ";
    if (!m_bootId.isNull())
        guard += "[ \"$boot\" = '" + m_bootId.toString(QUuid::WithoutBraces) + "' ] || exit 1; ";
    return guard;
}

bool Monitor::acceptLaunch(const QByteArray &line)
{
    const QUuid bootId(QString::fromUtf8(line.trimmed()));
    if (bootId.isNull()) return false;
    // При ручном выборе без предварительного поиска запоминаем первую загрузку.
    if (m_bootId.isNull()) m_bootId = bootId;
    if (m_bootId == bootId) return true;
    endMonitor();
    emit launchChanged();
    return false;
}

void Monitor::startLogcat()
{
    if (m_logcat || m_adb.serial().isEmpty() || m_package.isEmpty()) return;
    auto *proc = new QProcess(this);
    m_logcat = proc;
    m_waitingForBootId = m_emulator;
    if (!m_emulator) connect(proc, &QProcess::started, this, &Monitor::logcatReady);
    auto lost = [this, proc] {
        proc->disconnect(this);
        proc->deleteLater();
        m_logcat = nullptr;
        m_pending.clear();
        if (!m_logError) {
            m_logError = true;
            QString reason = ProcessRunner::brief(QString::fromUtf8(proc->readAllStandardError()));
            if (reason.isEmpty()) reason = proc->errorString();
            if (std::exchange(m_startPending, false)) {
                endMonitor();
                emit message(tr("Не удалось запустить Logcat. %1").arg(reason), true);
                emit monitorStarted(false);
                return;
            }
            emit message(tr("Поток Logcat прерван. Повторное подключение через 3 с. %1").arg(reason), true);
        }
    };
    connect(proc, &QProcess::errorOccurred, this, [lost](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) lost();
    });
    connect(proc, &QProcess::finished, this, lost);
    connect(proc, &QProcess::readyReadStandardOutput, this, &Monitor::consumeLogcat);
    const QStringList command{"logcat", "-v", "threadtime", "-b", "main", "-b", "system", "-b", "crash", "-T", "1"};
    QStringList args{"-s", m_adb.serial()};
    if (m_emulator) {
        args << "shell" << launchGuard() + "exec " + command.join(' ');
        QTimer::singleShot(Timeouts::probeMs, proc, [this, proc] {
            if (proc == m_logcat && m_waitingForBootId) proc->kill();
        });
    } else {
        args << command;
    }
    proc->start(m_adb.executable(), args, QIODevice::ReadOnly);
}

void Monitor::logcatReady()
{
    m_waitingForBootId = false;
    const auto session = m_session;
    if (std::exchange(m_startPending, false)) emit monitorStarted(true);
    if (session == m_session) sample();
}

void Monitor::drain()
{
    if (m_logcat && m_logcat->bytesAvailable() > 0) consumeLogcat();
}

void Monitor::consumeLogcat()
{
    if (!m_logcat) return;
    const auto session = m_session;
    m_pending += m_logcat->readAllStandardOutput();
    if (m_waitingForBootId) {
        const auto end = m_pending.indexOf('\n');
        if (end < 0) return;
        if (!acceptLaunch(m_pending.left(end))) {
            if (session == m_session) m_logcat->kill();
            return;
        }
        m_pending.remove(0, end + 1);
        logcatReady();
        if (session != m_session) return;
    }
    if (m_logError) {
        m_logError = false;
        emit message(tr("Соединение с Logcat восстановлено."), false);
    }
    qsizetype start = 0;
    while (session == m_session) {
        const auto end = m_pending.indexOf('\n', start);
        if (end < 0) break;
        auto line = QString::fromUtf8(m_pending.constData() + start, end - start);
        start = end + 1;
        if (line.endsWith('\r')) line.chop(1);
        if (line.isEmpty() || line.startsWith("--------- ")) continue;
        const auto pid = AndroidParsers::announcedPid(line, m_package);
        if (!pid.isEmpty()) {
            auto pids = m_lastMetrics.value("pids").toStringList();
            if (!pids.contains(pid)) {
                pids.append(pid);
                m_detailAge.invalidate();
                m_lastMetrics.remove("cpu");
                m_lastMetrics.remove("ram");
                m_lastMetrics.insert("pids", pids);
                emit metrics(m_lastMetrics);
            }
        }
        if (session == m_session) emit logLine(line);
    }
    if (session == m_session) m_pending.remove(0, start);
}

void Monitor::sample()
{
    if (m_package.isEmpty()) return;
    if (!m_logcat) return startLogcat();
    if (m_sampling || m_waitingForBootId || m_startPending) return;
    m_sampling = true;
    // Sample PIDs every 3 s. Run heavyweight reports every other tick, or after a
    // process change. Do not write duplicate CPU/PSS values on the light ticks.
    const bool detailed = !m_detailAge.isValid() || m_detailAge.elapsed() >= Timeouts::detailIntervalMs;
    QString command = "targets=$({ ps -A -o PID,NAME,%CPU 2>/dev/null || ps -A -o PID,NAME; } "
                      "| grep -F ' " + m_package + "'); echo \"$targets\"";
    if (detailed) {
        m_detailAge.start();
        if (!m_lastMetrics.contains("api") || !m_lastMetrics.contains("abi")) {
            command += "; echo APK_ABI=$(getprop ro.product.cpu.abilist); "
                       "echo APK_API=$(getprop ro.build.version.sdk)";
        }
        command += "; dumpsys activity activities | grep -E 'ResumedActivity|mFocusedActivity'; "
                   "if [ -n \"$targets\" ]; then dumpsys cpuinfo | grep -F '/" + m_package + "'; "
                   "dumpsys meminfo -s --package " + m_package + "; fi; true";
    }
    // Встроенная проверка относится именно к полученной порции, включая облегчённый опрос.
    m_adb.command({"shell", launchGuard() + command}, [this, session = m_session, detailed](bool ok, QByteArray out, QString) {
        if (session != m_session) return;
        m_sampling = false;
        if (m_emulator) {
            const auto end = out.indexOf('\n');
            if (end < 0 || !acceptLaunch(out.left(end))) {
                m_detailAge.invalidate();
                return;
            }
            out.remove(0, end + 1);
        }
        auto current = AndroidParsers::measurements(ok ? QString::fromUtf8(out) : QString(), m_package);
        if (ok && !detailed) {
            if (current.value("pids") != m_lastMetrics.value("pids") || !m_detailAge.isValid()) {
                m_detailAge.invalidate();
                sample();
            }
            return;
        }
        if (!ok) m_detailAge.invalidate();
        for (const auto &key : {"api", "abi"}) {
            if (!current.contains(key) && m_lastMetrics.contains(key))
                current.insert(key, m_lastMetrics.value(key));
        }
        m_lastMetrics = std::move(current);
        emit metrics(m_lastMetrics);
    }, Timeouts::sampleMs, Adb::Check::SnapshotRead);
}
