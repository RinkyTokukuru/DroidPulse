#include "session/inc/session_controller.hpp"

#include "android/inc/android.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/environment.hpp"
#include "android/inc/platform.hpp"
#include "diagnostics/inc/diagnostics_stream.hpp"
#include "history/inc/session_store.hpp"

#include <QDateTime>
#include <utility>

SessionController::SessionController(AndroidController &android, SessionStore &store, QObject *parent)
    : QObject(parent), m_android(android), m_store(store)
{
    connect(&android, &AndroidController::targetChanging, this, &SessionController::finish);
    connect(&android, &AndroidController::message, this, &SessionController::report);
    connect(&android, &AndroidController::installed, this, &SessionController::installed);
    connect(android.diagnostics(), &DiagnosticsStream::monitorStarted, this, &SessionController::monitorStarted);
    connect(android.diagnostics(), &DiagnosticsStream::batchReady, this,
            [this](const Diagnostics::Analyzer::Batch &, const QVariantList &records) {
                if (!m_id.isEmpty()) m_store.addLogs(m_id, records);
            });
    connect(&android, &AndroidController::metrics, this, [this](QVariantMap sample) {
        if (m_id.isEmpty()) return;
        sample["ts"] = QDateTime::currentMSecsSinceEpoch();
        m_latest = sample;
        m_store.addMetrics(m_id, sample);
        emit metrics(std::move(sample));
    });
}

SessionController::~SessionController()
{
    finish();
}

void SessionController::setState(State next)
{
    m_state = next;
    emit stateChanged(next);
}

void SessionController::report(const QString &text, bool error)
{
    m_android.diagnostics()->addEvent(text, error);
    emit message(text, error);
}

void SessionController::start(Request request)
{
    auto *client = m_android.environment();
    if (!idle() || client->busy() || request.serial.isEmpty() ||
        request.serial != m_android.selectedDevice() || request.apk.value("package").toString().isEmpty()) return;

    const bool managed = !request.avd.isEmpty() && request.avd == request.configuredAvd
        && request.serial.startsWith("emulator-");
    const bool isolated = request.isolated || request.configuredAvd == Lab::Config::isolatedAvd
        || request.avd == Lab::Config::isolatedAvd;
    if (isolated != m_android.selectedIsolated()
        || (isolated && (!managed || m_android.deviceAvd(request.serial) != request.avd)))
        return report(Adb::launchMismatch(), true);

    const auto attempt = ++m_attempt;
    setState(State::Preparing);
    if (attempt != m_attempt) return;
    if (!managed) {
        resolveVersion(request, {});
        return;
    }

    if (request.api > 0 && request.configuredApi > 0 && request.api != request.configuredApi) {
        finish();
        return report(tr("В профиле API %1, на устройстве API %2. Выберите другой AVD.")
                      .arg(request.configuredApi).arg(request.api), true);
    }
    report(tr("Проверяю условия запуска на %1…").arg(request.serial));
    if (attempt != m_attempt) return;
    m_inspection = connect(client, &Environment::finished, this,
        [this, attempt, request, isolated](QVariantMap snapshot, const QString &error) {
            if (attempt != m_attempt || m_state != State::Preparing) return;
            if (!error.isEmpty()) {
                finish();
                return report(tr("Не удалось проверить среду. %1").arg(error), true);
            }
            if (isolated) {
                auto packages = snapshot.value("packages").toStringList();
                packages.removeAll(request.apk.value("package").toString());
                if (!snapshot.contains("packages") || !packages.isEmpty()) {
                    finish();
                    return report(tr("Остались другие APK. Закройте изолированный эмулятор и запустите профиль заново."), true);
                }
            }
            resolveVersion(request, std::move(snapshot));
        }, Qt::SingleShotConnection);
    client->inspect(request.avd, request.configuredApi);
}

void SessionController::resolveVersion(const Request &request, QVariantMap snapshot)
{
    if (!request.installPath.isEmpty())
        return begin(request, std::move(snapshot), request.apk.value("version").toString());

    // Установленное приложение может отличаться от открытого APK. Даже при ошибке ADB
    // не берём версию из файла. Отмена и новый запрос на том же устройстве независимы.
    const auto query = m_android.readInstalledVersion(request.apk.value("package").toString());
    m_inspection = connect(&m_android, &AndroidController::installedVersionReady, this,
        [this, query, attempt=m_attempt, request, snapshot=std::move(snapshot)]
        (quint64 reply, const QString &version) mutable {
            if (reply != query || attempt != m_attempt || m_state != State::Preparing) return;
            disconnect(m_inspection);
            if (request.serial != m_android.selectedDevice()) return finish();
            begin(request, std::move(snapshot), version);
        });
}

void SessionController::begin(const Request &request, QVariantMap snapshot, const QString &version)
{
    const auto attempt = m_attempt;
    // Предыдущие события программы не должны попасть в новую запись, даже без панели журнала.
    m_android.diagnostics()->flush();
    if (attempt != m_attempt) return;
    if (request.describeEnvironment) {
        snapshot = request.describeEnvironment(std::move(snapshot));
    } else {
        snapshot["captured"] = !snapshot.isEmpty();
        snapshot["managed"] = snapshot.value("captured");
        if (snapshot.value("managed").toBool()) snapshot["avd"] = request.avd;
    }
    if (attempt != m_attempt) return;
    if (!snapshot.contains("api")) snapshot["api"] = request.api;
    if (!snapshot.contains("abi")) snapshot["abi"] = request.abi;
    m_package = request.apk.value("package").toString();
    m_installPath = request.installPath;
    m_id = m_store.startSession(m_package, request.apk.value("label").toString(), version, request.serial, snapshot);
    emit recordingStarted(m_package);
    if (attempt != m_attempt) return;
    setState(State::StartingMonitor);
    if (attempt != m_attempt) return;
    // Ошибка проверки параметров может завершить сеанс синхронно внутри beginMonitor().
    m_android.beginMonitor(m_package);
    if (attempt != m_attempt) return;
    auto target = request.serial;
    const int api = snapshot.value("api").toInt();
    const bool showImage = !request.avd.isEmpty() && request.avd == request.configuredAvd && !request.imageLabel.isEmpty();
    if (api > 0 && (!showImage || api != request.configuredApi)) target += "  ·  API " + QString::number(api);
    if (!request.avd.isEmpty()) target += "  ·  " + request.avd;
    if (showImage) target += "  ·  " + request.imageLabel;
    report(tr("Начат сеанс %1 на %2").arg(m_package, target));
}

void SessionController::monitorStarted(bool success)
{
    if (m_state != State::StartingMonitor) return;
    if (!success) return finish();
    if (m_installPath.isEmpty()) {
        m_android.launch(m_package);
        setState(State::Recording);
    } else {
        m_android.install(m_installPath);
        setState(State::Installing);
    }
}

void SessionController::installed(const QString &path, bool success)
{
    if (m_state != State::Installing || path != m_installPath) return;
    if (!success) return finish();
    m_android.launch(m_package);
    setState(State::Recording);
}

void SessionController::launch()
{
    if (m_state == State::Recording) m_android.launch(m_package);
}

void SessionController::flush()
{
    if (!m_id.isEmpty()) m_android.diagnostics()->flush();
}

void SessionController::finish()
{
    if (idle() || m_state == State::Finishing) return;
    ++m_attempt;
    disconnect(m_inspection);
    if (!m_id.isEmpty()) {
        setState(State::Finishing);
        // Пока передаются последние строки и измерения, они всё ещё относятся к m_id.
        m_android.endMonitor();
        m_android.diagnostics()->addEvent(tr("Сеанс завершён"));
        flush();
        m_store.finishSession(m_id);
        m_id.clear();
    }
    m_installPath.clear();
    m_package.clear();
    m_latest.clear();
    setState(State::Idle);
}
