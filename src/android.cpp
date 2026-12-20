#include "android.h"
#include "android_parsers.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QVersionNumber>
#include <algorithm>
#include <memory>
#include <utility>

namespace {
QString capture(const QString &text, const QString &pattern)
{
    return QRegularExpression(pattern, QRegularExpression::MultilineOption)
        .match(text).captured(1);
}

QString iconTool()
{
    // Windows 10 ships bsdtar. Stream only the selected entry to stdout.
    return QDir(qEnvironmentVariable("SystemRoot", "C:/Windows")).filePath("System32/tar.exe");
}

QString findTool(const QString &sdkRoot, const QString &tool)
{
    for (const QString &root : QStringList{sdkRoot, qEnvironmentVariable("ANDROID_HOME"),
                                           qEnvironmentVariable("ANDROID_SDK_ROOT")}) {
        if (root.isEmpty()) continue;
        QDir dir(root);
        if (tool == "aapt2.exe") {
            if (!dir.cd("build-tools")) continue;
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

bool processMatches(QStringView process, const QString &name)
{
    return process == name || (process.startsWith(name) && process.size() > name.size()
                               && process[name.size()] == u':');
}

QString brief(const QString &text)
{
    return text.trimmed().right(900);
}
}

namespace AndroidParsers {
bool validPackage(const QString &name)
{
    // Android adb shell joins arguments before handing them to the remote shell.
    static const QRegularExpression allowed(R"(\A[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)*\z)");
    return allowed.match(name).hasMatch();
}

QStringList onlineDevices(const QString &output)
{
    QStringList result;
    for (const auto &line : output.split('\n')) {
        const auto fields = line.simplified().split(' ');
        if (fields.size() >= 2 && fields.at(1) == "device") result.append(fields.at(0));
    }
    result.removeDuplicates();
    return result;
}

QVariantMap manifest(const QString &badging, QString *iconPath)
{
    const QString name = capture(badging, R"(^package: name='([^']+)')");
    if (!validPackage(name)) return {};
    QString label = capture(badging, R"(^application-label-ru:'(.*)'\r?$)");
    if (label.isEmpty()) label = capture(badging, R"(^application-label:'(.*)'\r?$)");
    if (label.isEmpty()) label = capture(badging, R"(^application: label='([^']*)')");
    if (label.isEmpty()) label = name;
    QStringList permissions;
    const QRegularExpression permission(R"(^uses-permission(?:-sdk-\d+)?(?:-sdk-m)?: name='([^']+)')",
                                        QRegularExpression::MultilineOption);
    for (auto it = permission.globalMatch(badging); it.hasNext();)
        permissions.append(it.next().captured(1));
    permissions.removeDuplicates();
    QString abi = capture(badging, R"(^native-code: (.+)$)").remove('\'').simplified();
    abi.replace(" ", ", ");
    if (iconPath) {
        const QRegularExpression raster(R"(^application-icon-\d+:'(res/[a-zA-Z0-9_.\-/]+\.(?:png|webp|jpg))')",
                                        QRegularExpression::MultilineOption);
        iconPath->clear();
        for (auto it = raster.globalMatch(badging); it.hasNext();)
            *iconPath = it.next().captured(1);
        if (iconPath->contains("..")) iconPath->clear();
    }
    return {{"package", name}, {"label", label}, {"abi", abi}, {"permissions", permissions},
            {"version", capture(badging, R"(^package: [^\n]*versionName='([^']*)')")},
            {"versionCode", capture(badging, R"(^package: [^\n]*versionCode='([^']*)')")},
            {"minSdk", capture(badging, R"(^(?:minSdkVersion|sdkVersion):'([^']+)')")},
            {"targetSdk", capture(badging, R"(^targetSdkVersion:'([^']+)')")},
            {"launcher", capture(badging, R"(^launchable-activity: name='([^']+)')")}};
}

QStringList components(const QString &xmlTree)
{
    static const QRegularExpression elem(R"(^E: (activity|activity-alias|service|receiver|provider)\b(?:\s|$))");
    static const QRegularExpression name(R"x(^A: (?:\S+:)?name(?:\([^)]*\))?="([^"]+)")x");
    QString type;
    QStringList result;
    for (const auto &line : xmlTree.split('\n')) {
        const auto attr = line.trimmed();
        if (attr.startsWith("E: ")) type = elem.match(attr).captured(1);
        else if (!type.isEmpty()) {
            auto match = name.match(attr);
            if (match.hasMatch()) {
                result << type + "   " + match.captured(1);
                type.clear();
            }
        }
    }
    return result;
}

QVariantMap measurements(const QString &output, const QString &packageName)
{
    static const QRegularExpression ps(R"(^(\d+)\s+(\S+)(?:\s+([\d.]+))?$)");
    static const QRegularExpression cpu(R"(^[+-]?([\d.]+)%\s+\d+/(\S+):)");
    static const QRegularExpression mem(R"(^TOTAL(?:\s+PSS:)?\s+([\d,]+)\b)");
    static const QRegularExpression memByProcess(R"(^([\d,]+)K:\s+(\S+)\s+\(pid\s+(\d+))");
    static const QRegularExpression activity(R"(\s([\w.]+/[.\w$]+)(?=\s|}))");
    QStringList pids;
    QString currentActivity;
    double cpuSum = 0, psCpu = 0, pss = 0, byProcess = 0;
    bool hasCpu = false, hasPsCpu = false, hasPss = false;
    QSet<QString> countedPids;
    for (const auto &raw : output.split('\n')) {
        const auto line = raw.trimmed();
        if (line.contains("ResumedActivity") || line.contains("mFocusedActivity")) {
            auto match = activity.match(line);
            if (match.hasMatch() && currentActivity.isEmpty())
                currentActivity = match.captured(1);
        } else if (auto match = ps.match(line); match.hasMatch()) {
            if (processMatches(match.capturedView(2), packageName)) {
                pids.append(match.captured(1));
                if (match.hasCaptured(3)) {
                    psCpu += match.captured(3).toDouble();
                    hasPsCpu = true;
                }
            }
        } else if (auto match = cpu.match(line); match.hasMatch()) {
            if (processMatches(match.capturedView(2), packageName)) {
                cpuSum += match.captured(1).toDouble();
                hasCpu = true;
            }
        } else if (auto match = mem.match(line); match.hasMatch()) {
            pss = match.captured(1).remove(',').toDouble();
            hasPss = true;
        } else if (auto match = memByProcess.match(line); match.hasMatch()) {
            if (processMatches(match.capturedView(2), packageName)
                && !countedPids.contains(match.captured(3))) {
                countedPids.insert(match.captured(3));
                byProcess += match.captured(1).remove(',').toDouble();
            }
        }
    }
    QVariantMap result{{"pids", pids}, {"activity", currentActivity}};
    const auto abi = capture(output, R"(^APK_ABI=([^\r\n]+))").trimmed();
    const auto api = capture(output, R"(^APK_API=(\d+))").toInt();
    if (!abi.isEmpty()) result.insert("abi", abi);
    if (api > 0) result.insert("api", api);
    if (!pids.isEmpty() && hasCpu) result.insert("cpu", cpuSum);
    else if (!pids.isEmpty() && hasPsCpu) {
        result.insert("cpu", psCpu);
        result.insert("cpuAverage", true);
    }
    if (!pids.isEmpty() && (hasPss || !countedPids.isEmpty()))
        result.insert("ram", (countedPids.isEmpty() ? pss : byProcess) / 1024.0);
    return result;
}
} // namespace AndroidParsers

AndroidController::AndroidController(QObject *parent) : QObject(parent)
{
    m_sampleTimer.setInterval(3000);
    connect(&m_sampleTimer, &QTimer::timeout, this, &AndroidController::sample);
    m_bootTimer.setInterval(3000);
    connect(&m_bootTimer, &QTimer::timeout, this, [this] {
        if (++m_bootAttempts >= 60) {
            failBoot("Android не загрузился за три минуты. Проверьте профиль и журнал "
                     + QDir(m_avdHome).filePath("emulator.log"));
            return;
        }
        pollBoot();
    });
}

AndroidController::~AndroidController()
{
    for (auto *process : findChildren<QProcess *>(Qt::FindDirectChildrenOnly)) {
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
}

void AndroidController::configure(const QString &sdkRoot, const QString &avdHome, const QString &avdName)
{
    const auto previousEmulator = m_emulator;
    const auto previousAdb = m_adb;
    m_adb = findTool(sdkRoot, "platform-tools/adb.exe");
    m_aapt = findTool(sdkRoot, "aapt2.exe");
    m_emulator = findTool(sdkRoot, "emulator/emulator.exe");
    const bool changed = previousEmulator != m_emulator || previousAdb != m_adb
        || m_avdHome != avdHome || m_avdName != avdName;
    m_avdHome = avdHome;
    m_avdName = avdName;
    if (changed) {
        if (m_bootTimer.isActive()) failBoot("Параметры изменены. Ожидание запуска отменено.");
        else invalidateDiscovery();
    }
}

void AndroidController::run(const QString &exe, const QStringList &args, Completion done,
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
            data->error = "Превышен допустимый размер ответа.";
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
        data->error = "Превышено время ожидания команды.";
        proc->kill();
    });
    timeout->start(timeoutMs);
    proc->start(exe, args, QIODevice::ReadOnly);
}

void AndroidController::adb(const QStringList &args, Completion done, int timeoutMs)
{
    if (m_adb.isEmpty() || m_serial.isEmpty()) {
        done(false, {}, m_adb.isEmpty() ? "Не найден adb.exe. Проверьте путь к Android SDK."
                                        : "Выберите устройство Android.");
        return;
    }
    run(m_adb, QStringList{"-s", m_serial} + args,
        [this, generation = m_deviceGeneration, done = std::move(done)]
        (bool ok, QByteArray out, QString error) {
            if (generation != m_deviceGeneration)
                done(false, {}, "Выбрано другое устройство.");
            else
                done(ok, out, error);
        }, timeoutMs);
}

QString AndroidController::deviceAvd(const QString &serial) const
{
    return m_deviceAvds.value(serial);
}

void AndroidController::invalidateDiscovery()
{
    // Both refresh and boot can publish devices. Invalidate in-flight requests
    // before allowing another configuration to reuse the same emulator port.
    ++m_bootGeneration;
    m_refreshing = false;
    m_deviceAvds.clear();
}

void AndroidController::resolveAvds(const QStringList &devices, std::function<void()> done)
{
    // Probe in parallel, then publish the whole snapshot in adb devices order.
    // An emulator with an unavailable console remains available for manual use.
    struct Batch {
        qsizetype remaining{};
        QHash<QString, QString> names;
    };
    auto batch = std::make_shared<Batch>();
    for (const auto &serial : devices)
        if (serial.startsWith("emulator-")) ++batch->remaining;
    if (!batch->remaining) {
        m_deviceAvds.clear();
        done();
        return;
    }

    const auto generation = m_bootGeneration;
    for (const auto &serial : devices) {
        if (!serial.startsWith("emulator-")) continue;
        run(m_adb, {"-s", serial, "emu", "avd", "name"},
            [this, batch, done, serial, generation](bool ok, QByteArray out, QString) {
                if (generation != m_bootGeneration) return;
                if (ok) {
                    // Console errors ("KO: ...") may still return exit code 0.
                    static const QRegularExpression reply(
                        R"(\A([a-zA-Z0-9_.-]+)(\r*\nOK)?\z)");
                    const auto match = reply.match(QString::fromUtf8(out).trimmed());
                    const auto name = match.captured(1);
                    if (match.hasMatch() && (match.hasCaptured(2) || (name != "KO" && name != "OK")))
                        batch->names.insert(serial, name);
                }
                if (--batch->remaining) return;
                m_deviceAvds = std::move(batch->names);
                done();
            }, 5000, 4096);
    }
}

void AndroidController::refreshDevices()
{
    if (m_refreshing || m_bootTimer.isActive()) return;
    if (m_adb.isEmpty()) {
        m_deviceAvds.clear();
        emit message("Не найден Android SDK Platform-Tools (adb.exe).", true);
        emit devicesChanged({});
        return;
    }
    m_refreshing = true;
    run(m_adb, {"devices"}, [this, boot=m_bootGeneration](bool ok, QByteArray out, QString error) {
        if (boot != m_bootGeneration) return;
        if (!ok) {
            m_refreshing = false;
            m_deviceAvds.clear();
            emit message("Не удалось получить список устройств. " + error, true);
            return;
        }
        const auto text = QString::fromUtf8(out);
        const auto devices = AndroidParsers::onlineDevices(text);
        resolveAvds(devices, [this, boot, devices, unauthorized = text.contains("\tunauthorized")] {
            m_refreshing = false;
            if (unauthorized) emit message("Подтвердите отладку по USB на устройстве Android.", true);
            if (boot == m_bootGeneration) emit devicesChanged(devices);
        });
    });
}

void AndroidController::selectDevice(const QString &serial)
{
    if (serial == m_serial) return;
    endMonitor();
    ++m_deviceGeneration;
    m_serial = serial;
}

void AndroidController::checkDevice()
{
    adb({"shell","getprop ro.build.version.sdk; getprop ro.product.cpu.abilist"},
        [this, serial=m_serial](bool ok, QByteArray body, QString) {
            const auto props=body.trimmed().split('\n');
            if (ok && props.size()>=2)
                emit deviceInfo(serial,props.at(0).trimmed().toInt(),QString::fromUtf8(props.at(1).trimmed()));
        },10000);
}

void AndroidController::checkAcceleration()
{
    probeAcceleration([this](bool ok, const QString &description) {
        emit message(description, !ok);
    });
}

void AndroidController::probeAcceleration(std::function<void(bool, QString)> done)
{
    if (m_emulator.isEmpty()) {
        done(false, "Не найден Android Emulator. Проверьте SDK.");
        return;
    }
    run(m_emulator, {"-accel-check"}, [done=std::move(done)](bool ok, QByteArray body, QString error) {
        const auto text = QString::fromUtf8(body).trimmed();
        const auto code = capture(text, R"((?i)^\s*accel:\s*(\d+)\b)");
        const auto report = text.isEmpty() ? error : brief(text.simplified());
        static const QRegularExpression rejected(
            R"((?i)\b(?:not\s+(?:installed|available|usable|enabled|supported|operational)|disabled|unusable|unavailable)\b)");
        static const QRegularExpression ready(R"((?i)\b(?:installed and usable|is operational)\b)");
        // Some emulator releases return success from the process despite a failed probe.
        const bool usable = ok && !rejected.match(text).hasMatch()
            && (code == "0" || (code.isEmpty() && ready.match(text).hasMatch()));
        if (usable) {
            done(true, "Аппаратное ускорение доступно. " + report);
        } else {
            done(false, "Не удалось подтвердить аппаратное ускорение Android. Проверьте WHPX "
                        "в компонентах Windows и виртуализацию SVM или VT-x в BIOS/UEFI. " + report);
        }
    }, 15000, 256 * 1024, true);
}

void AndroidController::failBoot(const QString &reason)
{
    invalidateDiscovery();
    m_bootTimer.stop();
    m_bootBusy = false;
    emit message(reason, true);
    emit emulatorFailed();
}

void AndroidController::startEmulator(bool cold)
{
    if (m_bootTimer.isActive()) {
        emit message("Ожидание запуска эмулятора…", false);
        return;
    }
    if (m_adb.isEmpty()) {
        failBoot("Не найден adb.exe. Проверьте путь к Android SDK.");
        return;
    }
    if (m_emulator.isEmpty()) {
        failBoot("Android Emulator не установлен. Проверьте путь к SDK.");
        return;
    }
    if (m_avdName.isEmpty() || !QFileInfo(QDir(m_avdHome).filePath(m_avdName + ".ini")).isFile()) {
        failBoot("Не найден профиль " + m_avdName + " в " + m_avdHome + ". Настройте AVD.");
        return;
    }
    invalidateDiscovery();
    m_bootAttempts = 0;
    m_bootAnnounced = false;
    m_coldBoot = cold;
    m_launched = false;
    m_bootTimer.start();
    pollBoot();
}

void AndroidController::pollBoot()
{
    if (m_bootBusy) return;
    m_bootBusy = true;
    run(m_adb, {"devices"}, [this, boot=m_bootGeneration](bool ok, QByteArray out, QString error) {
        if (boot != m_bootGeneration) return;
        if (!ok) {
            if (!m_launched) failBoot("Не удалось получить список устройств. " + error);
            else m_bootBusy = false;
            return;
        }
        const auto devices = AndroidParsers::onlineDevices(QString::fromUtf8(out));
        resolveAvds(devices, [this, devices] { findAvd(devices); });
    });
}

void AndroidController::findAvd(const QStringList &devices)
{
    // Never route an APK to the first phone or to an unrelated emulator.
    const auto boot = m_bootGeneration;
    const auto match = std::find_if(devices.cbegin(), devices.cend(), [this](const QString &serial) {
        return deviceAvd(serial) == m_avdName;
    });
    if (match == devices.cend()) {
        if (m_launched) {
            m_bootBusy = false;
            return;
        }
        emit message("Проверяю аппаратное ускорение…", false);
        if (boot != m_bootGeneration) return;
        probeAcceleration([this, boot](bool usable, const QString &description) {
            if (boot != m_bootGeneration) return;
            if (!usable) failBoot(description);
            else launchEmulator();
        });
        return;
    }
    const auto serial = *match;
    if (!m_bootAnnounced) {
        const bool alreadyOpen = !m_launched && m_coldBoot;
        m_bootAnnounced = true;
        m_launched = true;
        if (alreadyOpen)
            emit message("Профиль уже открыт. Для холодного запуска закройте окно эмулятора.", false);
        else
            emit message("Найден " + serial + ". Ожидаю завершения загрузки Android…", false);
        if (boot != m_bootGeneration) return;
    }
    run(m_adb, {"-s",serial,"shell","getprop","sys.boot_completed"},
        [this, devices, serial, boot](bool ready, QByteArray state, QString) {
            if (boot != m_bootGeneration) return;
            m_bootBusy = false;
            if (!ready || state.trimmed() != "1") return;
            m_bootTimer.stop();
            const auto completed = ++m_bootGeneration;
            emit message("Android готов. Устройство " + serial, false);
            if (completed != m_bootGeneration) return;
            emit devicesChanged(devices);
            if (completed == m_bootGeneration) emit emulatorReady(serial);
        }, 5000);
}

void AndroidController::launchEmulator()
{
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
    if (m_coldBoot) args << "-no-snapshot-load";
    emulator.setArguments(args);
    emulator.setStandardOutputFile(QDir(m_avdHome).filePath("emulator.log"));
    emulator.setProcessChannelMode(QProcess::MergedChannels);
    emulator.setStandardInputFile(QProcess::nullDevice());
    if (!emulator.startDetached()) {
        failBoot("Не удалось запустить эмулятор. " + emulator.errorString());
        return;
    }
    m_launched = true;
    m_bootBusy = false;
    emit message((m_coldBoot ? "Холодный запуск " : "Запускается ") + m_avdName
                 + ". Журнал эмулятора сохранён в каталоге AVD.", false);
}

void AndroidController::analyze(const QString &path)
{
    auto file = QFileInfo(path);
    if (!file.isFile() || !file.isReadable() || m_aapt.isEmpty()) {
        emit message(m_aapt.isEmpty() ? "Не найден aapt2.exe. Установите Android SDK Build-Tools."
                                      : "Не удалось открыть файл " + path, true);
        emit analyzed(path, {});
        return;
    }
    const auto fullPath = file.absoluteFilePath();
    run(m_aapt, {"dump", "badging", fullPath}, [this, path, fullPath](bool ok, QByteArray out, QString err) {
        QString icon;
        auto info = AndroidParsers::manifest(QString::fromUtf8(out), &icon);
        if (!ok || info.isEmpty()) {
            emit message("Не удалось разобрать APK. " + err, true);
            emit analyzed(path, {});
            return;
        }
        info.insert("size", QFileInfo(fullPath).size());
        run(m_aapt, {"dump", "xmltree", "--file", "AndroidManifest.xml", fullPath},
            [this, info, icon, path](bool success, QByteArray tree, QString error) mutable {
                if (!success) emit message("Не удалось получить компоненты APK. " + error, true);
                info.insert("components", AndroidParsers::components(QString::fromUtf8(tree)));
                analyzeArchive(path, std::move(info), icon);
            });
    }, 30000);
}

void AndroidController::analyzeArchive(const QString &path, QVariantMap info, const QString &iconPath)
{
    if (!QFileInfo(iconTool()).isFile()) {
        emit analyzed(path, info);
        return;
    }
    const auto fullPath = QFileInfo(path).absoluteFilePath();
    run(iconTool(), {"-tf", fullPath},
        [this, info, iconPath, path, fullPath](bool ok, QByteArray out, QString) mutable {
            if (ok) {
                QStringList libs;
                for (const auto &line : out.split('\n')) {
                    const auto entry = line.trimmed();
                    if (entry.startsWith("lib/") && entry.endsWith(".so"))
                        libs << QString::fromUtf8(entry);
                }
                info.insert("nativeLibs", libs);
            }
            if (iconPath.isEmpty()) {
                emit analyzed(path, info);
                return;
            }
            run(iconTool(), {"-xOf", fullPath, "--", iconPath},
                [this, info, path](bool success, QByteArray data, QString) mutable {
                    if (success) info.insert("icon", data);
                    emit analyzed(path, info);
                }, 5000, 2 * 1024 * 1024);
        });
}

bool AndroidController::checkPackage(const QString &name)
{
    if (AndroidParsers::validPackage(name)) return true;
    emit message("Имя пакета Android не задано или содержит недопустимые символы.", true);
    return false;
}

void AndroidController::install(const QString &path)
{
    if (!QFileInfo(path).isFile()) {
        emit message("Файл APK не найден. " + path, true);
        emit installed(path, false);
        return;
    }
    emit message("Установка " + QFileInfo(path).fileName() + "…", false);
    adb({"install", "-r", QFileInfo(path).absoluteFilePath()},
        [this, path](bool ok, QByteArray out, QString error) {
            const bool success = ok && out.contains("Success") && !out.contains("Failure");
            if (success) {
                emit message("APK успешно установлен.", false);
            } else {
                if (error.isEmpty()) error = brief(QString::fromUtf8(out));
                QString why;
                if (error.contains("NO_MATCHING_ABIS"))
                    why = "Архитектура библиотек APK несовместима с устройством. ";
                else if (error.contains("UPDATE_INCOMPATIBLE"))
                    why = "Установленная версия подписана другим ключом. ";
                else if (error.contains("VERSION_DOWNGRADE"))
                    why = "На устройстве уже установлена более новая версия. ";
                else if (error.contains("INSUFFICIENT_STORAGE"))
                    why = "Недостаточно места на устройстве. ";
                else if (error.contains("OLDER_SDK"))
                    why = "Приложению нужна более новая версия Android. ";
                else if (error.contains("MISSING_SPLIT"))
                    why = "Для установки требуются дополнительные части APK. ";
                emit message("Ошибка установки. " + why + error, true);
            }
            emit installed(path, success);
        }, 180000);
}

void AndroidController::launch(const QString &packageName)
{
    if (!checkPackage(packageName)) return;
    // Launcher activities need not declare CATEGORY_DEFAULT. Resolve the real
    // component on the selected device before starting an explicit intent.
    adb({"shell", "cmd", "package", "resolve-activity", "--brief", "-a",
         "android.intent.action.MAIN", "-c", "android.intent.category.LAUNCHER", "-p", packageName},
        [this, packageName, generation=m_session](bool resolved, QByteArray body, QString reason) {
            if (generation!=m_session) return;
            const auto component=QString::fromUtf8(body).trimmed().section('\n',-1).trimmed();
            static const QRegularExpression safe(R"(\A[\w.]+/[.\w$]+\z)",QRegularExpression::UseUnicodePropertiesOption);
            if (!resolved || !component.startsWith(packageName+'/') || !safe.match(component).hasMatch()) {
                emit message("Не найден стартовый экран "+packageName+". "+(resolved?brief(component):reason),true);
                return;
            }
            auto escaped=component;
            escaped.replace("$","\\$");
            adb({"shell", "am", "start", "-W", "-a", "android.intent.action.MAIN",
                 "-c", "android.intent.category.LAUNCHER", "-n", escaped},
        [this, packageName](bool ok, QByteArray out, QString error) {
            const auto response = QString::fromUtf8(out);
            if (!ok || response.contains("Error:") || response.contains("Status: timeout")
                || response.contains("Exception")) {
                emit message("Не удалось запустить " + packageName + ". "
                             + (error.isEmpty() ? brief(response) : error), true);
                return;
            }
            const auto time = capture(response, R"(^TotalTime:\s*(\d+))");
            emit message("Команда запуска выполнена для " + packageName
                         + (time.isEmpty() ? QString() : " за " + time + " мс"), false);
            if (m_package == packageName) {
                m_detailAge.invalidate();
                sample();
            }
            }, 40000);
        });
}

void AndroidController::forceStop(const QString &packageName, bool relaunch)
{
    if (!checkPackage(packageName)) return;
    adb({"shell", "am", "force-stop", packageName},
        [this, packageName, relaunch](bool ok, QByteArray out, QString error) {
            if (!ok || out.contains("Exception") || out.contains("Error:")) {
                emit message("Ошибка остановки. " + (error.isEmpty() ? brief(QString::fromUtf8(out)) : error), true);
                return;
            }
            emit message("Пакет остановлен. " + packageName, false);
            if (relaunch) launch(packageName);
            else if (m_package == packageName) {
                m_detailAge.invalidate();
                sample();
            }
        });
}

void AndroidController::stop(const QString &packageName)
{
    forceStop(packageName, false);
}

void AndroidController::restart(const QString &packageName)
{
    forceStop(packageName, true);
}

void AndroidController::clearData(const QString &packageName)
{
    if (!checkPackage(packageName)) return;
    adb({"shell", "pm", "clear", packageName}, [this, packageName](bool ok, QByteArray out, QString error) {
        if (ok && out.contains("Success"))
            emit message("Очищены данные " + packageName, false);
        else
            emit message("Не удалось очистить данные. " + (error.isEmpty() ? brief(QString::fromUtf8(out)) : error), true);
    });
}

void AndroidController::rotate()
{
    adb({"shell", "wm", "user-rotation"}, [this](bool ok, QByteArray out, QString error) {
        if (!ok) {
            emit message("Не удалось проверить поворот экрана. " + error, true);
            return;
        }
        const auto rotation = capture(QString::fromUtf8(out), R"(lock\s+(\d))");
        // Unlock again on the second click, so auto-rotation isn't disabled permanently.
        const bool unlock = rotation == "1" || rotation == "3";
        QStringList args{"shell", "wm", "user-rotation"};
        if (unlock) args << "free";
        else args << "lock" << "1";
        adb(args, [this, unlock](bool ok, QByteArray out, QString error) {
            if (!ok || out.contains("Error") || out.contains("Exception"))
                emit message("Ошибка поворота экрана. " + (error.isEmpty() ? brief(QString::fromUtf8(out)) : error), true);
            else
                emit message(unlock ? "Включён автоповорот." : "Включена альбомная ориентация.", false);
        });
    });
}

void AndroidController::screenshot(const QString &outputFile)
{
    adb({"exec-out", "screencap", "-p"}, [this, outputFile](bool ok, QByteArray png, QString error) {
        if (ok && png.startsWith("\x89PNG\r\n\x1a\n") && png.endsWith("IEND\xae\x42\x60\x82")) {
            QSaveFile file(outputFile);
            if (file.open(QIODevice::WriteOnly) && file.write(png) == png.size() && file.commit()) {
                emit screenshotReady(outputFile, true);
                return;
            }
            error = file.errorString();
        }
        emit message("Снимок экрана недоступен. " + error, true);
        emit screenshotReady(outputFile, false);
    });
}

void AndroidController::beginMonitor(const QString &packageName)
{
    if (!checkPackage(packageName)) return;
    if (m_serial.isEmpty() || m_adb.isEmpty()) {
        emit message("Для мониторинга нужны ADB и выбранное устройство.", true);
        return;
    }
    if (m_package == packageName && m_sampleTimer.isActive()) return;
    endMonitor();
    m_package = packageName;
    m_sampleTimer.start();
    startLogcat();
    sample();
}

void AndroidController::endMonitor()
{
    ++m_session;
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

void AndroidController::startLogcat()
{
    if (m_logcat || m_serial.isEmpty() || m_package.isEmpty()) return;
    auto *proc = new QProcess(this);
    m_logcat = proc;
    auto lost = [this, proc] {
        proc->disconnect(this);
        proc->deleteLater();
        m_logcat = nullptr;
        m_pending.clear();
        if (!m_logError) {
            m_logError = true;
            QString reason = brief(QString::fromUtf8(proc->readAllStandardError()));
            emit message("Поток Logcat прерван. Повторное подключение через 3 с. " + reason, true);
        }
    };
    connect(proc, &QProcess::errorOccurred, this, [lost](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) lost();
    });
    connect(proc, &QProcess::finished, this, lost);
    connect(proc, &QProcess::readyReadStandardOutput, this, &AndroidController::consumeLogcat);
    proc->start(m_adb, {"-s", m_serial, "logcat", "-v", "threadtime", "-b", "main",
                        "-b", "system", "-b", "crash", "-T", "1"}, QIODevice::ReadOnly);
}

void AndroidController::consumeLogcat()
{
    if (!m_logcat) return;
    const auto session = m_session;
    m_pending += m_logcat->readAllStandardOutput();
    if (m_logError) {
        m_logError = false;
        emit message("Соединение с Logcat восстановлено.", false);
    }
    static const QRegularExpression announced(
        R"((?:ActivityManager\s*:\s*Start proc (\d+):(\S+?)/|AndroidRuntime\s*:\s*Process:\s*([^,\s]+), PID:\s*(\d+)))");
    qsizetype start = 0;
    while (session == m_session) {
        const auto end = m_pending.indexOf('\n', start);
        if (end < 0) break;
        auto line = QString::fromUtf8(m_pending.constData() + start, end - start);
        start = end + 1;
        if (line.endsWith('\r')) line.chop(1);
        if (line.isEmpty() || line.startsWith("--------- ")) continue;
        if (line.contains("Start proc ") || line.contains("Process: ")) {
            auto match = announced.match(line);
            if (match.hasMatch()) {
                const auto name = match.capturedView(match.hasCaptured(1) ? 2 : 3);
                const auto pid = match.captured(match.hasCaptured(1) ? 1 : 4);
                auto pids = m_lastMetrics.value("pids").toStringList();
                if (processMatches(name, m_package) && !pids.contains(pid)) {
                    pids.append(pid);
                    m_detailAge.invalidate();
                    m_lastMetrics.remove("cpu");
                    m_lastMetrics.remove("ram");
                    m_lastMetrics.insert("pids", pids);
                    emit metrics(m_lastMetrics);
                }
            }
        }
        if (session == m_session) emit logLine(line);
    }
    if (session == m_session) m_pending.remove(0, start);
}

void AndroidController::sample()
{
    if (m_package.isEmpty()) return;
    if (!m_logcat) startLogcat();
    if (m_sampling) return;
    m_sampling = true;
    // Sample PIDs every 3 s. Run heavyweight reports every other tick, or after a
    // process change. Do not write duplicate CPU/PSS values on the light ticks.
    const bool detailed = !m_detailAge.isValid() || m_detailAge.elapsed() >= 5500;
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
    adb({"shell", command}, [this, session = m_session, detailed](bool ok, QByteArray out, QString) {
        if (session != m_session) return;
        m_sampling = false;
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
    }, 8500);
}
