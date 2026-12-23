#include "android/inc/emulator.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/android_parsers.hpp"
#include "android/inc/timeouts.hpp"
#include "core/inc/paths.hpp"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QTcpSocket>
#include <algorithm>
#include <utility>

namespace Timeouts = Lab::Android::Timeouts;

namespace {
QString launchRecords()
{
    return Lab::dataRoot() + "/isolated-runs.ini";
}
}

Emulator::Emulator(Adb &adb, QObject *parent, QObject *observer)
    : QObject(parent), m_adb(adb), m_observer(observer), m_bootTimer(this)
{
    connect(&m_console, &QTcpServer::newConnection, this, [this] {
        auto *socket = m_console.nextPendingConnection();
        if (!socket) return;
        m_console.close();
        socket->setReadBufferSize(32);
        connect(socket, &QTcpSocket::disconnected, this, [this, socket, boot=m_bootGeneration] {
            socket->deleteLater();
            if (boot != m_bootGeneration) return;
            const auto response = socket->readAll().trimmed();
            const int port = response.toInt();
            if (response.size() != 4 || port < 1000 || port % 2)
                return failBoot(Adb::launchMismatch());
            m_reportedSerial = QStringLiteral("emulator-%1").arg(port);
        });
        QTimer::singleShot(Timeouts::consoleMs, socket, &QTcpSocket::abort);
    });
    m_bootTimer.setInterval(Timeouts::bootPollMs);
    connect(&m_bootTimer, &QTimer::timeout, this, [this] {
        if (++m_bootAttempts >= Timeouts::bootMs / Timeouts::bootPollMs) {
            failBoot(tr("Android не загрузился за три минуты. Проверьте профиль и журнал %1")
                     .arg(QDir(m_avdHome).filePath("emulator.log")));
            return;
        }
        pollBoot();
    });
}

bool Emulator::setState(State state)
{
    if (m_state == state) return true;
    const auto boot = m_bootGeneration;
    m_state = state;
    emit stateChanged(state);
    return boot == m_bootGeneration;
}

void Emulator::afterState(std::function<void()> resume)
{
    if (!m_observer) return resume();
    // Уведомление об этапе уже поставлено в очередь фасада. Если обработчик сменит
    // профиль, его configure() встанет в очередь AndroidThread раньше продолжения.
    QMetaObject::invokeMethod(m_observer, [this, boot=m_bootGeneration, resume=std::move(resume)] {
        QMetaObject::invokeMethod(this, [this, boot, resume] {
            if (boot == m_bootGeneration) resume();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void Emulator::configure(const QString &executable, const QString &avdHome, const QString &avdName,
                         bool adbChanged, bool isolated)
{
    if (!adbChanged && m_emulator == executable && m_avdHome == avdHome && m_avdName == avdName
        && m_isolated == isolated) return;
    m_emulator = executable;
    m_avdHome = avdHome;
    m_avdName = avdName;
    m_isolated = isolated;
    m_launchMode = m_isolated ? LaunchMode::Isolated : LaunchMode::Quick;
    m_console.close();
    m_reportedSerial.clear();
    m_reportedBoot.clear();
    if (booting()) failBoot(tr("Параметры изменены. Ожидание запуска отменено."));
    else {
        ++m_bootGeneration;
        m_adb.invalidateDiscovery();
        setState(State::Idle);
    }
}

bool Emulator::acceptsDevice(const QString &serial) const
{
    if (!serial.startsWith("emulator-")) return !isolated();
    const auto token = m_adb.launchToken(serial);
    if (!token) return false;
    const QSettings runs(launchRecords(), QSettings::IniFormat);
    const auto saved = runs.value(serial).toStringList();
    if (runs.status() != QSettings::NoError) return false;
    const bool known = saved.size() == 2 && saved.at(1) == *token;
    if (!isolated()) return !known && m_adb.deviceAvd(serial) != Lab::Config::isolatedAvd;
    const auto index = QDir(m_avdHome).absoluteFilePath(m_avdName + ".ini");
    return known && m_adb.deviceAvd(serial) == m_avdName && saved.first() == index;
}

bool Emulator::rememberLaunch(const QString &serial, const QString &bootId)
{
    // Одна запись на порт. Новый процесс на том же порту получает другой boot_id.
    QSettings runs(launchRecords(), QSettings::IniFormat);
    const auto index = QDir(m_avdHome).absoluteFilePath(m_avdName + ".ini");
    runs.setValue(serial, QStringList{index, bootId});
    runs.sync();
    return runs.status() == QSettings::NoError;
}

void Emulator::checkAcceleration()
{
    probeAcceleration([this](bool ok, const QString &description) {
        emit message(description, !ok);
    });
}

void Emulator::probeAcceleration(std::function<void(bool, QString)> done)
{
    if (m_emulator.isEmpty()) {
        done(false, tr("Не найден Android Emulator. Проверьте SDK."));
        return;
    }
    m_runner.run(m_emulator, {"-accel-check"}, [done=std::move(done)](bool ok, QByteArray body, QString error) {
        const auto text = QString::fromUtf8(body).trimmed();
        const auto report = text.isEmpty() ? error : ProcessRunner::brief(text.simplified());
        if (ok && AndroidParsers::accelerationAvailable(text)) {
            done(true, tr("Аппаратное ускорение доступно. %1").arg(report));
        } else {
            done(false, tr("Не удалось подтвердить аппаратное ускорение Android. Проверьте WHPX в компонентах Windows и виртуализацию SVM или VT-x в BIOS/UEFI. %1").arg(report));
        }
    }, Timeouts::accelerationMs, 256 * 1024, true);
}

void Emulator::failBoot(const QString &reason)
{
    const auto failed = ++m_bootGeneration;
    m_console.close();
    m_adb.invalidateDiscovery();
    m_bootTimer.stop();
    m_bootBusy = false;
    if (!setState(State::Failed)) return;
    emit message(reason, true);
    if (failed == m_bootGeneration) emit emulatorFailed();
}

void Emulator::startEmulator(bool cold, bool isolated, const Lab::Config &profile)
{
    if (booting()) {
        emit message(tr("Ожидание запуска эмулятора…"), false);
        return;
    }
    if (m_adb.executable().isEmpty()) {
        failBoot(tr("Не найден adb.exe. Проверьте путь к Android SDK."));
        return;
    }
    if (m_emulator.isEmpty()) {
        failBoot(tr("Android Emulator не установлен. Проверьте путь к SDK."));
        return;
    }
    if (m_avdName.isEmpty() || !QFileInfo(QDir(m_avdHome).filePath(m_avdName + ".ini")).isFile()) {
        failBoot(tr("Не найден профиль %1 в %2. Настройте AVD.").arg(m_avdName, m_avdHome));
        return;
    }
    ++m_bootGeneration;
    m_adb.invalidateDiscovery();
    m_reportedSerial.clear();
    m_reportedBoot.clear();
    m_bootAttempts = 0;
    m_launchProfile = profile;
    m_launchMode = (m_isolated || isolated || profile.isIsolated()) ? LaunchMode::Isolated :
        ((cold || profile.coldBoot) ? LaunchMode::Cold : LaunchMode::Quick);
    m_bootTimer.start();
    if (setState(State::Searching)) pollBoot();
}

void Emulator::pollBoot()
{
    if (m_bootBusy) return;
    m_bootBusy = true;
    m_adb.scan([this, boot = m_bootGeneration](const QStringList &devices, bool, const QString &error) {
        if (boot != m_bootGeneration) return;
        if (!error.isEmpty()) {
            if (m_state == State::Searching) failBoot(error);
            else m_bootBusy = false;
            return;
        }
        findAvd(devices);
    });
}

void Emulator::findAvd(const QStringList &devices)
{
    // Never route an APK to the first phone or to an unrelated emulator.
    const auto boot = m_bootGeneration;
    if (isolated() && m_state != State::Searching && !m_reportedSerial.isEmpty()) {
        const auto token = m_adb.launchToken(m_reportedSerial);
        if (!token || m_adb.deviceAvd(m_reportedSerial) != m_avdName) {
            m_bootBusy = false;
            return;
        }
        if (m_reportedBoot.isEmpty()) {
            if (!rememberLaunch(m_reportedSerial, *token)) return failBoot(Adb::launchMismatch());
            m_reportedBoot = *token;
        } else if (m_reportedBoot != *token) {
            return failBoot(Adb::launchMismatch());
        }
    } else if (m_state == State::WaitingForDevice && isolated()) {
        m_bootBusy = false;
        return;
    }
    const auto named = [this](const QString &serial) { return m_adb.deviceAvd(serial) == m_avdName; };
    const auto match = std::find_if(devices.cbegin(), devices.cend(), [&](const QString &serial) {
        return (m_reportedSerial.isEmpty() || serial == m_reportedSerial) && named(serial) && acceptsDevice(serial);
    });
    if (match == devices.cend()) {
        const auto conflict = std::find_if(devices.cbegin(), devices.cend(), named);
        if (conflict != devices.cend()) {
            if (m_state == State::Searching) return failBoot(Adb::launchMismatch());
            // Во время загрузки adbd может появиться раньше системных свойств.
            m_adb.checkBoot(*conflict, [this, boot](bool ready) {
                if (boot != m_bootGeneration) return;
                if (ready) failBoot(Adb::launchMismatch());
                else m_bootBusy = false;
            });
            return;
        }
        if (m_state != State::Searching) {
            m_bootBusy = false;
            return;
        }
        if (!setState(State::CheckingAcceleration)) return;
        afterState([this, boot] {
            emit message(tr("Проверяю аппаратное ускорение…"), false);
            if (boot != m_bootGeneration) return;
            probeAcceleration([this, boot](bool usable, const QString &description) {
                if (boot != m_bootGeneration) return;
                if (!usable) failBoot(description);
                else if (setState(State::Launching)) afterState([this] { launchEmulator(); });
            });
        });
        return;
    }
    const auto serial = *match;
    if (m_state != State::Booting) {
        const bool alreadyOpen = m_state == State::Searching;
        if (!setState(State::Booting)) return;
        if (alreadyOpen && m_launchMode == LaunchMode::Cold)
            emit message(tr("Профиль уже открыт. Для холодного запуска закройте окно эмулятора."), false);
        else if (alreadyOpen && m_launchMode == LaunchMode::Isolated)
            emit message(tr("Изолированный профиль уже открыт. Для новой проверки закройте окно этого эмулятора и запустите профиль заново."), false);
        else
            emit message(tr("Найден %1. Ожидаю завершения загрузки Android…").arg(serial), false);
        if (boot != m_bootGeneration) return;
        afterState([this, devices, serial] { checkBoot(devices, serial); });
        return;
    }
    checkBoot(devices, serial);
}

void Emulator::checkBoot(const QStringList &devices, const QString &serial)
{
    m_adb.checkBoot(serial, [this, devices, serial, boot=m_bootGeneration](bool ready) {
        if (boot != m_bootGeneration) return;
        m_bootBusy = false;
        if (!ready) return;
        m_bootTimer.stop();
        const auto completed = ++m_bootGeneration;
        if (!setState(State::Ready)) return;
        emit message(tr("Android готов. Устройство %1").arg(serial), false);
        if (completed != m_bootGeneration) return;
        emit devicesChanged(devices);
        if (completed == m_bootGeneration) emit emulatorReady(serial);
    });
}

void Emulator::launchEmulator()
{
    // Уже запущенный AVD найден в findAvd() и сюда не попадает.
    const auto &profile=m_launchProfile;
    if (profile.ramMiB || profile.cores || profile.width || profile.height || profile.dpi) {
        if (profile.name!=m_avdName || QDir(profile.avd)!=QDir(m_avdHome))
            return failBoot(tr("Устройство не совпадает с выбранным профилем."));
        bool changed=false;
        const auto error=profile.prepareLaunch(&changed);
        if (!error.isEmpty()) return failBoot(error);
        if (changed && m_launchMode==LaunchMode::Quick) m_launchMode=LaunchMode::Cold;
    }
    QProcess emulator;
    auto env = QProcessEnvironment::systemEnvironment();
    auto sdk = QFileInfo(m_emulator).absoluteDir();
    sdk.cdUp();
    env.insert("ANDROID_HOME", sdk.absolutePath());
    env.insert("ANDROID_SDK_ROOT", sdk.absolutePath());
    env.insert("ANDROID_AVD_HOME", QFileInfo(m_avdHome).absoluteFilePath());
    emulator.setProcessEnvironment(env);
    emulator.setProgram(m_emulator);
    QStringList args{"-avd", m_avdName};
    if (m_launchMode == LaunchMode::Isolated) {
        if (!listenForConsole()) return failBoot(Adb::launchMismatch());
        args << "-read-only" << "-no-snapshot" << "-report-console"
             << QStringLiteral("tcp:%1").arg(m_console.serverPort());
    }
    else if (m_launchMode == LaunchMode::Cold) args << "-no-snapshot-load";
    emulator.setArguments(args);
    emulator.setStandardOutputFile(QDir(m_avdHome).filePath("emulator.log"));
    emulator.setProcessChannelMode(QProcess::MergedChannels);
    emulator.setStandardInputFile(QProcess::nullDevice());
    if (!emulator.startDetached()) {
        failBoot(tr("Не удалось запустить эмулятор. %1").arg(emulator.errorString()));
        return;
    }
    if (!setState(State::WaitingForDevice)) return;
    m_bootBusy = false;
    const auto launch = m_launchMode == LaunchMode::Isolated ? tr("Изолированный запуск %1.")
                      : m_launchMode == LaunchMode::Cold ? tr("Холодный запуск %1.") : tr("Запускается %1.");
    emit message(launch.arg(m_avdName) + " " + tr("Журнал эмулятора сохранён в каталоге AVD."), false);
}

bool Emulator::listenForConsole()
{
    return m_console.listen(QHostAddress::LocalHost, 0);
}
