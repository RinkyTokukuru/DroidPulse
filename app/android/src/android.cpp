#include "android/inc/android.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/apk_analyzer.hpp"
#include "android/inc/app_manager.hpp"
#include "android/inc/emulator.hpp"
#include "android/inc/android_parsers.hpp"
#include "diagnostics/inc/diagnostics_stream.hpp"
#include "android/inc/environment.hpp"
#include "core/inc/paths.hpp"

#include <QDir>
#include <QFileInfo>
#include <QMetaMethod>
#include <QVersionNumber>
#include <algorithm>
#include <utility>

namespace {
QString findTool(const QString &sdkRoot, const QString &tool)
{
    for (const QString &root : QStringList{sdkRoot, qEnvironmentVariable("ANDROID_HOME"),
                                           qEnvironmentVariable("ANDROID_SDK_ROOT")}) {
        if (root.isEmpty()) continue;
        QDir dir(root);
        if (tool == Lab::SdkTools::aapt2) {
            if (!dir.cd(Lab::SdkTools::buildTools)) continue;
            auto versions = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            std::sort(versions.begin(), versions.end(), [](const auto &a, const auto &b) {
                return QVersionNumber::fromString(a) > QVersionNumber::fromString(b);
            });
            for (const auto &version : std::as_const(versions)) {
                const auto path = dir.filePath(version + '/' + tool);
                if (QFileInfo(path).isFile()) return path;
            }
        } else if (QFileInfo(dir.filePath(tool)).isFile()) {
            return dir.filePath(tool);
        }
    }
    return {};
}
}

struct AndroidController::Worker : QObject
{
    AndroidController *const owner;
    Adb adb{this};
    Emulator emulator{adb, this, owner};
    ApkAnalyzer analyzer{this};
    AppManager apps{adb, this};
    Environment environment{adb, this};
    quint64 config = 0;
    quint64 device = 0;
    quint64 session = 0;

    // Поколение проверяется уже в потоке окна. К моменту доставки сообщения
    // пользователь мог успеть переключить AVD или снова выбрать тот же порт.
    template<typename F>
    void publish(F result)
    {
        QMetaObject::invokeMethod(owner, [ui=owner, epoch=config, result=std::move(result)] {
            if (epoch == ui->m_config) result(*ui);
        }, Qt::QueuedConnection);
    }

    explicit Worker(AndroidController *controller) : owner(controller)
    {
        auto devices = [this](const QStringList &serials) {
            QStringList available, blocked;
            QHash<QString, QString> names, tokens;
            for (const auto &serial : serials) {
                const auto name = adb.deviceAvd(serial);
                if (!emulator.acceptsDevice(serial)) {
                    if (!name.isEmpty()) blocked.append(name);
                    continue;
                }
                available.append(serial);
                names.insert(serial, name);
                if (const auto token = adb.launchToken(serial)) tokens.insert(serial, *token);
            }
            publish([names, tokens, available, blocked, isolated=emulator.isolated()](AndroidController &ui) {
                ui.m_isolated = isolated;
                ui.m_deviceAvds = names;
                ui.m_launchTokens = tokens;
                if (!ui.m_serial.isEmpty() && (!names.contains(ui.m_serial)
                    || ui.m_selectedToken != tokens.value(ui.m_serial)))
                    ui.selectDevice({});
                const auto avd = ui.m_profile.value(3);
                if (blocked.contains(avd) && !names.values().contains(avd))
                    emit ui.message(Adb::launchMismatch(), true);
                emit ui.devicesChanged(available);
            });
        };
        connect(&adb, &Adb::devicesChanged, this, devices);
        connect(&emulator, &Emulator::devicesChanged, this, devices);
        connect(&adb, &Adb::launchChanged, this, [this] {
            publish([target=device](AndroidController &ui) {
                if (target == ui.m_device) ui.invalidateLaunch();
            });
        });
        connect(&adb, &Adb::discoveryCleared, this, [this] {
            publish([](AndroidController &ui) {
                ui.m_deviceAvds.clear();
                ui.m_launchTokens.clear();
            });
        });
        connect(&adb, &Adb::deviceInfo, this, [this](QString serial, int api, QString abi) {
            publish([serial, api, abi, target=device](AndroidController &ui) {
                if (target == ui.m_device) emit ui.deviceInfo(serial, api, abi);
            });
        });
        connect(&emulator, &Emulator::stateChanged, this, [this](Emulator::State state) {
            publish([state](AndroidController &ui) {
                ui.m_state = state;
                emit ui.emulatorStateChanged(state);
            });
        });
        connect(&emulator, &Emulator::emulatorReady, this, [this](QString serial) {
            publish([serial](AndroidController &ui) { emit ui.emulatorReady(serial); });
        });
        connect(&emulator, &Emulator::emulatorFailed, this, [this] {
            publish([](AndroidController &ui) { emit ui.emulatorFailed(); });
        });
        // Анализ локального файла продолжается при смене телефона. Окно сверяет путь и номер запроса.
        connect(&analyzer, &ApkAnalyzer::analyzed, owner, &AndroidController::analyzed, Qt::QueuedConnection);
        connect(&analyzer, &ApkAnalyzer::message, owner, &AndroidController::message, Qt::QueuedConnection);
        connect(&apps, &AppManager::installedVersionReady, this, [this](quint64 request, QString version) {
            publish([request, version, target=device](AndroidController &ui) {
                if (target == ui.m_device) emit ui.installedVersionReady(request, version);
            });
        });
        connect(&apps, &AppManager::packageChanged, this, [this](QString name) {
            publish([name, id=session](AndroidController &ui) {
                if (id == ui.m_session) ui.m_diagnostics->refresh(name);
            });
        });

        // Путь снимка уникален. Окно ждёт подтверждения для отметки даже при смене устройства.
        connect(&adb, &Adb::screenshotReady, this, [this](QString path, bool ok) {
            QMetaObject::invokeMethod(owner, [ui=owner, target=device, path, ok] {
                emit ui->screenshotReady(path, ok && target == ui->m_device);
            }, Qt::QueuedConnection);
        });
        connect(&apps, &AppManager::installed, this, [this](QString path, bool ok) {
            publish([id=session, path, ok](AndroidController &ui) {
                if (id == ui.m_session) emit ui.installed(path, ok);
            });
        });
        auto report = [this](QString text, bool error) {
            publish([text, error](AndroidController &ui) { emit ui.message(text, error); });
        };
        connect(&emulator, &Emulator::message, this, report);
        connect(&adb, &Adb::message, this, [this](QString text, bool error) {
            publish([text, error, target=device](AndroidController &ui) {
                if (target == ui.m_device) emit ui.message(text, error);
            });
        });
        connect(&apps, &AppManager::message, this, [this](QString text, bool error) {
            publish([text, error, id=session](AndroidController &ui) {
                if (id == ui.m_session) emit ui.message(text, error);
            });
        });
    }
};

AndroidController::AndroidController(QObject *parent)
    : QObject(parent), m_worker(new Worker(this)),
      m_environment(new Environment(&m_worker->environment, this)),
      m_diagnostics(new DiagnosticsStream(this))
{
    connect(m_diagnostics, &DiagnosticsStream::message, this, &AndroidController::message);
    connect(m_diagnostics, &DiagnosticsStream::launchChanged, this, &AndroidController::invalidateLaunch);
    connect(m_diagnostics, &DiagnosticsStream::metrics, this, &AndroidController::metrics);
    connect(m_diagnostics, &DiagnosticsStream::rawLines, this, [this](const QStringList &lines) {
        if (!isSignalConnected(QMetaMethod::fromSignal(&AndroidController::logLine))) return;
        for (const auto &line : lines) emit logLine(line);
    });

    m_thread.setObjectName("AndroidThread");
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.start();
}

AndroidController::~AndroidController()
{
    m_thread.quit();
    m_thread.wait();
}

template<typename F>
void AndroidController::post(F command)
{
    QMetaObject::invokeMethod(m_worker, [worker=m_worker, command=std::move(command)] {
        command(*worker);
    }, Qt::QueuedConnection);
}

void AndroidController::configure(const QString &sdkRoot, const QString &avdHome, const QString &avdName, bool isolated)
{
    isolated = isolated || avdName == Lab::Config::isolatedAvd;
    const auto adb = findTool(sdkRoot, Lab::SdkTools::adb);
    const auto emulator = findTool(sdkRoot, Lab::SdkTools::emulator);
    const auto aapt = findTool(sdkRoot, Lab::SdkTools::aapt2);
    const QStringList profile{adb, emulator, avdHome, avdName, aapt};
    if (m_profile == profile && m_isolated == isolated) return;
    if (m_serial.isEmpty()) emit targetChanging();
    else selectDevice({});
    m_isolated = isolated;
    m_package.clear();
    m_diagnostics->configure(adb);
    m_profile = profile;
    m_environment->invalidateTarget();
    m_deviceAvds.clear();
    m_launchTokens.clear();
    cancelLaunch();
    post([adb, emulator, aapt, avdHome, avdName, isolated, epoch=++m_config, target=++m_device](Worker &w) {
        w.config = epoch;
        w.device = target;
        if (w.adb.executable() == adb) w.adb.invalidateCommands();
        else w.adb.configure(adb);
        w.analyzer.configure(aapt);
        w.emulator.configure(emulator, avdHome, avdName, true, isolated);
    });
}

void AndroidController::refreshDevices()
{
    post([](Worker &w) { if (!w.emulator.booting()) w.adb.refreshDevices(); });
}

void AndroidController::selectDevice(const QString &serial)
{
    if (m_serial == serial) return;
    // Без каталога AVD клиент может использоваться отдельно для адресной команды ADB.
    if (!serial.isEmpty() && (m_isolated || !m_profile.value(2).isEmpty()) && !m_deviceAvds.contains(serial)) {
        emit message(Adb::launchMismatch(), true);
        return;
    }
    std::optional<QString> token;
    if (m_launchTokens.contains(serial)) token = m_launchTokens.value(serial);
    emit targetChanging();
    m_diagnostics->selectDevice(serial, token);
    m_environment->invalidateTarget();
    m_serial = serial;
    m_selectedToken = token.value_or(QString{});
    m_package.clear();
    cancelLaunch();
    post([serial, token, isolated=selectedIsolated(), target=++m_device](Worker &w) {
        w.device = target;
        w.adb.selectDevice(serial, token, isolated);
    });
}

void AndroidController::invalidateLaunch()
{
    if (m_serial.isEmpty()) return;
    // Успеть сохранить причину в журнале завершаемого сеанса.
    const auto target = m_device;
    emit message(Adb::launchMismatch(), true);
    if (target != m_device) return;
    selectDevice({});
    m_deviceAvds.clear();
    m_launchTokens.clear();
    emit devicesChanged({});
    refreshDevices();
}

QString AndroidController::deviceAvd(const QString &serial) const { return m_deviceAvds.value(serial); }
Emulator::State AndroidController::emulatorState() const { return m_state; }

void AndroidController::startEmulator(bool cold, bool isolated, const Lab::Config &profile)
{
    post([cold, isolated, profile](Worker &w) { w.emulator.startEmulator(cold, isolated, profile); });
}

void AndroidController::checkAcceleration() { post([](Worker &w) { w.emulator.checkAcceleration(); }); }
void AndroidController::checkDevice() { post([](Worker &w) { w.adb.checkDevice(); }); }
void AndroidController::rotate() { post([](Worker &w) { w.adb.rotate(); }); }
void AndroidController::screenshot(const QString &path) { post([path](Worker &w) { w.adb.screenshot(path); }); }
quint64 AndroidController::analyze(const QString &path)
{
    const auto request = ++m_request;
    post([path, request](Worker &w) { w.analyzer.analyze(path, request); });
    return request;
}

quint64 AndroidController::readInstalledVersion(const QString &packageName)
{
    const auto request = ++m_request;
    post([packageName, request](Worker &w) { w.apps.readInstalledVersion(packageName, request); });
    return request;
}

void AndroidController::install(const QString &path) { post([path](Worker &w) { w.apps.install(path); }); }
void AndroidController::launch(const QString &name) { post([name](Worker &w) { w.apps.launch(name); }); }
void AndroidController::stop(const QString &name) { post([name](Worker &w) { w.apps.stop(name); }); }
void AndroidController::restart(const QString &name) { post([name](Worker &w) { w.apps.restart(name); }); }
void AndroidController::clearData(const QString &name) { post([name](Worker &w) { w.apps.clearData(name); }); }

void AndroidController::cancelLaunch()
{
    post([id=++m_session](Worker &w) {
        w.session = id;
        w.apps.cancelPendingLaunch();
    });
}

void AndroidController::beginMonitor(const QString &packageName)
{
    if (m_package != packageName && !m_serial.isEmpty() && !m_profile.value(0).isEmpty()
        && AndroidParsers::validPackage(packageName)) {
        cancelLaunch();
        m_package = packageName;
    }
    m_diagnostics->beginMonitor(packageName);
}

void AndroidController::endMonitor()
{
    cancelLaunch();
    m_package.clear();
    m_diagnostics->endMonitor();
}
