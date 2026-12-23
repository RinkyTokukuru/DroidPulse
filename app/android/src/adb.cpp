#include "android/inc/adb.hpp"
#include "android/inc/android_parsers.hpp"

#include <QSaveFile>
#include <QUuid>
#include <memory>
#include <utility>

namespace Timeouts = Lab::Android::Timeouts;

void Adb::configure(const QString &executable)
{
    if (m_adb == executable) return;
    ++m_deviceGeneration;
    m_adb = executable;
    invalidateDiscovery();
}

void Adb::command(const QStringList &args, ProcessRunner::Completion done, int timeoutMs, Check check)
{
    if (m_adb.isEmpty() || m_serial.isEmpty()) {
        done(false, {}, m_adb.isEmpty() ? tr("Не найден adb.exe. Проверьте путь к Android SDK.")
                                        : tr("Выберите устройство Android."));
        return;
    }
    const auto generation = m_deviceGeneration;
    auto complete = [this, generation, done = std::move(done)](bool ok, QByteArray out, QString error) {
        if (generation != m_deviceGeneration)
            done(false, {}, tr("Выбрано другое устройство."));
        else
            done(ok, out, error);
    };
    const auto command = QStringList{"-s", m_serial} + args;
    if (!m_selectedToken || check == Check::SnapshotRead) {
        m_runner.run(m_adb, command, std::move(complete), timeoutMs);
        return;
    }
    // Между выбором устройства и установкой APK тот же порт может занять другой процесс.
    readLaunchToken(m_serial, [this, generation, command, timeoutMs, complete=std::move(complete)]
                    (bool ok, QByteArray out, QString) {
        if (generation != m_deviceGeneration || !ok || !m_selectedToken || *m_selectedToken != QString::fromUtf8(out.trimmed())) {
            if (generation == m_deviceGeneration) emit launchChanged();
            complete(false, {}, launchMismatch());
            return;
        }
        m_runner.run(m_adb, command, complete, timeoutMs);
    });
}

void Adb::readLaunchToken(const QString &serial, ProcessRunner::Completion done)
{
    m_runner.run(m_adb, {"-s", serial, "shell", "cat", "/proc/sys/kernel/random/boot_id"},
                 std::move(done), Timeouts::probeMs, 4096);
}

std::optional<QString> Adb::launchToken(const QString &serial) const
{
    const auto token = m_launchTokens.constFind(serial);
    if (token == m_launchTokens.cend()) return std::nullopt;
    return *token;
}

QString Adb::launchMismatch()
{
    return tr("Режим запуска AVD не подтверждён. Закройте окно этого эмулятора и запустите профиль заново.");
}

QString Adb::deviceAvd(const QString &serial) const
{
    return m_deviceAvds.value(serial);
}

void Adb::invalidateDiscovery()
{
    // Both refresh and boot can publish devices. Invalidate in-flight requests
    // before allowing another configuration to reuse the same emulator port.
    ++m_discovery;
    m_refreshing = false;
    m_deviceAvds.clear();
    m_launchTokens.clear();
    emit discoveryCleared();
}

void Adb::resolveAvds(const QStringList &devices, std::function<void()> done)
{
    // Probe in parallel, then publish the whole snapshot in adb devices order.
    // An emulator with an unavailable console remains available for manual use.
    struct Batch {
        qsizetype remaining{};
        QHash<QString, QString> names, tokens;
    };
    auto batch = std::make_shared<Batch>();
    for (const auto &serial : devices)
        if (serial.startsWith("emulator-")) batch->remaining += 2;
    if (!batch->remaining) {
        m_deviceAvds.clear();
        m_launchTokens.clear();
        done();
        return;
    }

    const auto generation = m_discovery;
    const auto received = [this, batch, done] {
        if (--batch->remaining) return;
        m_deviceAvds = std::move(batch->names);
        m_launchTokens = std::move(batch->tokens);
        done();
    };
    for (const auto &serial : devices) {
        if (!serial.startsWith("emulator-")) continue;
        m_runner.run(m_adb, {"-s", serial, "emu", "avd", "name"},
            [this, batch, received, serial, generation](bool ok, QByteArray out, QString) {
                if (generation != m_discovery) return;
                if (ok) {
                    const auto name = AndroidParsers::avdName(QString::fromUtf8(out));
                    if (!name.isEmpty()) batch->names.insert(serial, name);
                }
                received();
            }, Timeouts::probeMs, 4096);
        readLaunchToken(serial, [this, batch, received, serial, generation](bool ok, QByteArray out, QString) {
            if (generation != m_discovery) return;
            const auto token = QString::fromUtf8(out.trimmed());
            if (ok && !QUuid(token).isNull()) batch->tokens.insert(serial, token);
            received();
        });
    }
}

void Adb::scan(Scan done)
{
    m_runner.run(m_adb, {"devices"}, [this, generation=m_discovery, done=std::move(done)]
                 (bool ok, QByteArray out, QString error) {
        if (generation != m_discovery) return;
        if (!ok) {
            done({}, false, tr("Не удалось получить список устройств. %1").arg(error));
            return;
        }
        const auto text = QString::fromUtf8(out);
        const auto devices = AndroidParsers::onlineDevices(text);
        resolveAvds(devices, [done, devices, unauthorized=text.contains("\tunauthorized")] {
            done(devices, unauthorized, {});
        });
    }, Timeouts::commandMs);
}

void Adb::refreshDevices()
{
    if (m_refreshing) return;
    if (m_adb.isEmpty()) {
        m_deviceAvds.clear();
        m_launchTokens.clear();
        emit message(tr("Не найден Android SDK Platform-Tools (adb.exe)."), true);
        emit devicesChanged({});
        return;
    }
    m_refreshing = true;
    scan([this, generation=m_discovery](const QStringList &devices, bool unauthorized, const QString &error) {
        m_refreshing = false;
        if (!error.isEmpty()) {
            m_deviceAvds.clear();
            m_launchTokens.clear();
            emit discoveryCleared();
            emit message(error, true);
            return;
        }
        if (unauthorized) emit message(tr("Подтвердите отладку по USB на устройстве Android."), true);
        if (generation == m_discovery) emit devicesChanged(devices);
    });
}

void Adb::checkBoot(const QString &serial, std::function<void(bool)> done)
{
    m_runner.run(m_adb, {"-s", serial, "shell", "getprop", "sys.boot_completed"},
                 [done=std::move(done)](bool ok, QByteArray state, QString) {
                     done(ok && state.trimmed() == "1");
                 }, Timeouts::probeMs);
}

void Adb::selectDevice(const QString &serial, std::optional<QString> launchToken, bool isolated)
{
    if (serial == m_serial && launchToken == m_selectedToken && isolated == m_isolated) return;
    ++m_deviceGeneration;
    m_serial = serial;
    m_selectedToken = std::move(launchToken);
    m_isolated = isolated;
}

void Adb::checkDevice()
{
    command({"shell","getprop ro.build.version.sdk; getprop ro.product.cpu.abilist"},
        [this, serial=m_serial](bool ok, QByteArray body, QString) {
            const auto props=body.split('\n');
            if (ok && props.value(0).trimmed().toInt()>0)
                emit deviceInfo(serial,props.at(0).trimmed().toInt(),QString::fromUtf8(props.value(1).trimmed()));
        }, Timeouts::deviceInfoMs);
}

void Adb::rotate()
{
    command({"shell", "wm", "user-rotation"}, [this](bool ok, QByteArray out, QString error) {
        if (!ok) {
            emit message(tr("Не удалось проверить поворот экрана. %1").arg(error), true);
            return;
        }
        // Unlock again on the second click, so auto-rotation isn't disabled permanently.
        const bool unlock = AndroidParsers::landscapeLocked(QString::fromUtf8(out));
        QStringList args{"shell", "wm", "user-rotation"};
        if (unlock) args << "free";
        else args << "lock" << "1";
        command(args, [this, unlock](bool ok, QByteArray out, QString error) {
            if (!ok || out.contains("Error") || out.contains("Exception"))
                emit message(tr("Ошибка поворота экрана. %1").arg(error.isEmpty() ? ProcessRunner::brief(QString::fromUtf8(out)) : error), true);
            else
                emit message(unlock ? tr("Включён автоповорот.") : tr("Включена альбомная ориентация."), false);
        });
    });
}

void Adb::screenshot(const QString &outputFile)
{
    command({"exec-out", "screencap", "-p"}, [this, outputFile](bool ok, QByteArray png, QString error) {
        if (ok && png.startsWith("\x89PNG\r\n\x1a\n") && png.endsWith("IEND\xae\x42\x60\x82")) {
            QSaveFile file(outputFile);
            if (file.open(QIODevice::WriteOnly) && file.write(png) == png.size() && file.commit()) {
                emit screenshotReady(outputFile, true);
                return;
            }
            error = file.errorString();
        }
        emit message(tr("Снимок экрана недоступен. %1").arg(error), true);
        emit screenshotReady(outputFile, false);
    });
}
