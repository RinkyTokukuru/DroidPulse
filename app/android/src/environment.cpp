#include "android/inc/environment.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/android_parsers.hpp"
#include "android/inc/packages.hpp"

#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <algorithm>
#include <utility>

namespace Packages = Lab::Android::Packages;
namespace Timeouts = Lab::Android::Timeouts;

namespace {
bool silent(const QString &reply)
{
    return reply.isEmpty();
}

bool confirmed(const QVariantMap &snapshot, const QVariantMap &changes)
{
    const auto apps = snapshot.value("packages").toStringList();
    const auto disabled = snapshot.value("disabled").toStringList();
    const auto services = snapshot.value("services").toMap();
    for (auto [key, value] : changes.asKeyValueRange()) {
        if (key == "apps" || key == "services") {
            for (auto [name, enabled] : value.toMap().asKeyValueRange()) {
                if (key == "services") {
                    if (services.value(name) != enabled) return false;
                } else if (!apps.contains(name) || disabled.contains(name) == enabled.toBool()) {
                    return false;
                }
            }
        } else if (key == "removed") {
            if (apps.contains(value.toString())) return false;
        } else if (snapshot.value(key) != value) {
            return false;
        }
    }
    return true;
}
}

Environment::Environment(Environment *service, QObject *parent)
    : QObject(parent), m_service(service)
{
    connect(m_service, &Environment::finished, this, [this](QVariantMap snapshot, const QString &error) {
        m_snapshot = std::move(snapshot);
        finish(m_stale ? tr("Выбрано другое устройство или профиль.") : error);
    }, Qt::QueuedConnection);
}

void Environment::dispatch(std::function<void(Environment &)> command)
{
    if (m_busy) return;
    m_busy = true;
    m_stale = false;
    QMetaObject::invokeMethod(m_service, [service = m_service, command = std::move(command)] {
        command(*service);
    }, Qt::QueuedConnection);
    emit busyChanged(true);
}

bool Environment::begin(const QString &avd, int expectedApi)
{
    if (m_busy) return false;
    m_busy = true;
    m_serial = m_adb->serial();
    m_avd = avd;
    emit busyChanged(true);
    static const QRegularExpression emulator(R"(\Aemulator-[0-9]{4}\z)");
    if (!emulator.match(m_serial).hasMatch() || avd.isEmpty() || avd == "." || avd == ".."
        || AndroidParsers::avdName(avd) != avd) {
        finish(tr("Выберите работающий эмулятор с известным именем AVD."));
        return false;
    }
    if (expectedApi > 0) {
        m_steps.append(Step{{"shell", "getprop ro.build.version.sdk; getprop ro.product.cpu.abilist"},
            [this, expectedApi](const QString &out) {
                const auto props = out.split('\n');
                const auto api = props.value(0).trimmed().toInt();
                if (api != expectedApi) return false;
                m_snapshot.insert("api", api);
                const auto abi = props.value(1).trimmed();
                if (!abi.isEmpty()) m_snapshot.insert("abi", abi);
                return true;
            }, Timeouts::deviceInfoMs, tr("Запущенный AVD не подтвердил API %1. Проверьте версию Android и имя AVD.").arg(expectedApi)});
    }
    return true;
}

void Environment::finish(const QString &error)
{
    const auto result = error.isEmpty() ? m_snapshot : QVariantMap{};
    m_steps.clear();
    m_expected.clear();
    m_snapshot.clear();
    m_busy = false;
    emit busyChanged(false);
    emit finished(result, error);
}

void Environment::next(bool verify)
{
    if (m_adb->serial() != m_serial) return finish(tr("Выбрано другое устройство."));
    // Тот же порт уже может принадлежать другому AVD. Сверяем и перед выдачей снимка.
    const auto step = verify ? Step{{"emu", "avd", "name"}, [this](const QString &out) {
        return AndroidParsers::avdName(out) == m_avd;
    }, Timeouts::probeMs, tr("Имя запущенного эмулятора не совпадает с выбранным AVD.")} : m_steps.takeFirst();
    m_adb->command(step.args, [this, guard = QPointer(this), step, verify]
                  (bool ok, QByteArray body, QString error) {
        if (!guard) return;
        const auto reply = QString::fromUtf8(body).replace("\r\n", "\n").trimmed();
        if (!ok && step.optional) return next();
        if (!ok) return finish(tr("Ошибка ADB. %1").arg(error));
        if (!step.accept(reply) && !step.optional) {
            if (!step.error.isEmpty()) return finish(step.error);
            return finish(tr("Android не подтвердил команду %1. %2").arg(step.args.join(' '), ProcessRunner::brief(reply)));
        }
        if (!verify || !m_steps.isEmpty()) return next(!verify);
        if (!confirmed(m_snapshot, m_expected))
            return finish(tr("Состояние Android не совпало с запрошенным. Обновите сведения об эмуляторе."));
        finish();
    }, step.timeoutMs, (verify && !m_steps.isEmpty()) || step.snapshotRead
                       ? Adb::Check::SnapshotRead : Adb::Check::VerifyLaunch);
}

void Environment::packages(const QString &filter, std::function<bool(const QStringList &)> accept,
                           const QString &error)
{
    m_steps.append(Step{{"shell", "pm", "list", "packages", filter, "--user", "0"},
        [accept = std::move(accept)](const QString &reply) {
            QStringList result;
            for (const auto &raw : reply.split('\n', Qt::SkipEmptyParts)) {
                const auto line = raw.trimmed();
                if (!line.startsWith("package:") || !AndroidParsers::validPackage(line.mid(8))) return false;
                result.append(line.mid(8));
            }
            result.removeDuplicates();
            result.sort();
            return accept(result);
        }, Timeouts::commandMs, error});
}

void Environment::requirePackages(const QString &filter, const QStringList &names)
{
    if (names.isEmpty()) return;
    packages(filter, [names](const QStringList &installed) {
        return std::all_of(names.cbegin(), names.cend(), [&](const QString &name) {
            return installed.contains(name);
        });
    }, filter == "-3" ? tr("Пакет не найден среди сторонних приложений.")
                      : tr("Выбранная системная служба отсутствует на эмуляторе."));
}

void Environment::run()
{
    const auto firstRead = m_steps.size();
    packages("-d", [this](const QStringList &disabled) {
        m_snapshot.insert("disabled", disabled);
        return true;
    });
    packages("-s", [this](const QStringList &system) {
        if (system.isEmpty()) return false;
        QVariantMap services;
        const auto disabled = m_snapshot.value("disabled").toStringList();
        for (const auto &name : Packages::services())
            if (system.contains(name)) services.insert(name, !disabled.contains(name));
        m_snapshot.insert("services", services);
        return true;
    });
    packages("-3", [this](const QStringList &apps) {
        auto disabled = m_snapshot.value("disabled").toStringList();
        const QString gms = Packages::googlePlayServices;
        const bool present = m_snapshot.value("services").toMap().contains(gms) || apps.contains(gms);
        m_snapshot.insert("google", !present ? "missing" : disabled.contains(gms) ? "disabled" : "enabled");
        disabled.removeIf([&](const QString &name) { return !apps.contains(name); });
        m_snapshot.insert("disabled", disabled);
        m_snapshot.insert("packages", apps);
        return true;
    });
    m_steps.append(Step{{"shell", "cat", "/proc/meminfo"}, [this](const QString &reply) {
        static const QRegularExpression memory(R"(^MemTotal:\s+([0-9]+)\s+kB\b)");
        const int mib = memory.match(reply).captured(1).toInt() / 1024;
        if (mib > 0) m_snapshot.insert("ramMiB", mib);
        return mib > 0;
    }});
    m_steps.append(Step{{"shell", "cmd", "location", "is-location-enabled", "--user", "0"},
        [this](const QString &reply) {
            if (reply == "null") return true;
            if (reply != "true" && reply != "false") return false;
            m_snapshot.insert("location", reply == "true");
            return true;
        }, Timeouts::commandMs, {}, true});
    // На AVD без SIM значение settings global mobile_data бывает равно 1 даже без подписки.
    // Отбираем только два служебных поля. Остальные сведения о телефонии не покидают Android.
    m_steps.append(Step{{"shell", "dumpsys telephony.registry | grep -E 'mActiveDataSubId=|mUserMobileDataState=' || true"},
        [this](const QString &reply) {
            static const QRegularExpression subscription(R"(mActiveDataSubId=\s*[0-9]+\b)");
            static const QRegularExpression setting(R"(mUserMobileDataState=\s*(true|false)\b)");
            const auto state=setting.match(reply);
            if (subscription.match(reply).hasMatch() && state.hasMatch() && reply.count("mUserMobileDataState=")==1)
                m_snapshot.insert("mobile",state.captured(1)=="true");
            return true;
        }, Timeouts::commandMs, {}, true});
    m_steps.append(Step{{"shell", "settings", "get", "global", "wifi_on"}, [this](const QString &reply) {
        if (reply == "null") return true;
        // Значения 2 и 3 — включённый и выключенный Wi-Fi в режиме полёта.
        if (reply != "0" && reply != "1" && reply != "2" && reply != "3") return false;
        m_snapshot.insert("wifi", reply == "1" || reply == "2");
        return true;
    }, Timeouts::commandMs, {}, true});
    // Метка проверяется перед каждой изменяющей командой, в начале и в конце чтения снимка.
    // Консоль ADB по-прежнему сверяет имя AVD между всеми шагами.
    for (auto i = firstRead + 1; i < m_steps.size(); ++i) m_steps[i].snapshotRead = true;
    next();
}

void Environment::inspect(const QString &avd, int expectedApi)
{
    if (m_service) return dispatch([avd, expectedApi](Environment &service) { service.inspect(avd, expectedApi); });
    if (begin(avd, expectedApi)) run();
}

void Environment::toggle(const QString &name, bool enabled)
{
    m_steps.append(Step{{"shell", "pm", enabled ? "enable" : "disable-user", "--user", "0", name},
        [name, enabled](const QString &reply) {
            return reply == "Package " + name + " new state: " + (enabled ? "enabled" : "disabled-user");
        }});
}

void Environment::apply(const QString &avd, const QVariantMap &changes, int expectedApi)
{
    if (m_service) return dispatch([avd, changes, expectedApi](Environment &service) { service.apply(avd, changes, expectedApi); });
    if (!begin(avd, expectedApi)) return;
    if (m_adb->isolated() && changes.contains("apps"))
        return finish(tr("В изолированном профиле дополнительные APK недоступны."));
    // Сначала проверяем весь запрос, чтобы неверный последний пакет не приводил к частичному применению.
    for (auto [key, value] : changes.asKeyValueRange()) {
        if (key == "apps" || key == "services") {
            if (value.typeId() != QMetaType::QVariantMap) return finish(tr("Ожидался список пакетов."));
            const auto group = value.toMap();
            for (auto [name, enabled] : group.asKeyValueRange()) {
                if (enabled.typeId() != QMetaType::Bool || !AndroidParsers::validPackage(name)
                    || (key == "services" && !Packages::services().contains(name)))
                    return finish(tr("Недопустимый пакет или состояние приложения."));
            }
            requirePackages(key == "apps" ? "-3" : "-s", group.keys());
        } else if ((key != "wifi" && key != "mobile" && key != "location")
                   || value.typeId() != QMetaType::Bool) {
            return finish(tr("Недопустимый параметр среды эмулятора."));
        }
    }
    for (auto [key, value] : changes.asKeyValueRange()) {
        if (key == "wifi") {
            m_steps.append(Step{{"shell", "cmd", "wifi", "set-wifi-enabled",
                                 value.toBool() ? "enabled" : "disabled"}, silent});
        } else if (key == "mobile") {
            m_steps.append(Step{{"shell", "cmd", "phone", "data", value.toBool() ? "enable" : "disable"}, silent});
        } else if (key == "location") {
            m_steps.append(Step{{"shell", "cmd", "location", "set-location-enabled",
                                 value.toBool() ? "true" : "false", "--user", "0"}, silent});
        } else {
            for (auto [name, enabled] : value.toMap().asKeyValueRange()) toggle(name, enabled.toBool());
        }
    }
    m_expected = changes;
    run();
}

void Environment::packageAction(const QString &avd, const QString &action, const QString &target,
                                const QString &permission, int expectedApi)
{
    if (m_service) return dispatch([avd, action, target, permission, expectedApi](Environment &service) {
        service.packageAction(avd, action, target, permission, expectedApi);
    });
    if (!begin(avd, expectedApi)) return;
    if (m_adb->isolated()) return finish(tr("В изолированном профиле дополнительные APK недоступны."));
    const bool changePermission = action == "grant" || action == "revoke";
    if (!changePermission && !permission.isEmpty()) return finish(tr("Для этого действия разрешение не требуется."));
    if (action == "install") {
        const QFileInfo apk(target);
        if (target.contains(QChar::Null) || !apk.isAbsolute() || !apk.isNativePath()
            || apk.suffix().compare("apk", Qt::CaseInsensitive) || !apk.isFile() || !apk.isReadable())
            return finish(tr("Укажите полный путь к существующему файлу APK."));
        m_steps.append(Step{{"install", "-r", apk.absoluteFilePath()}, [](const QString &reply) {
            return reply.section('\n', -1).trimmed() == "Success" && !reply.contains("Failure")
                && !reply.contains("Error:") && !reply.contains("Exception");
        }, Timeouts::installMs});
        return run();
    }
    if (!AndroidParsers::validPackage(target)) return finish(tr("Недопустимое имя приложения."));
    requirePackages("-3", {target});
    if (action == "enable" || action == "disable") {
        const bool enabled = action == "enable";
        toggle(target, enabled);
        m_expected.insert("apps", QVariantMap{{target, enabled}});
    } else if (action == "clear" || action == "uninstall") {
        m_steps.append(Step{{"shell", "pm", action, "--user", "0", target},
            [](const QString &reply) { return reply == "Success"; }, Timeouts::clearOrUninstallMs});
        if (action == "uninstall") m_expected.insert("removed", target);
    } else if (action == "stop") {
        m_steps.append(Step{{"shell", "am", "force-stop", "--user", "0", target}, silent});
    } else if (changePermission) {
        const QString prefix = Packages::permissionPrefix;
        const auto name = permission.startsWith(prefix) ? permission.mid(prefix.size()) : permission;
        if (std::ranges::none_of(Packages::permissions, [&](const auto &item) { return name == item.name; }))
            return finish(tr("Управление этим разрешением недоступно."));
        m_steps.append(Step{{"shell", "pm", action, "--user", "0", target, prefix + name}, silent});
    } else if (action == "launch") {
        const QStringList intent{"--user", "0", "-a", "android.intent.action.MAIN",
                                 "-c", "android.intent.category.LAUNCHER"};
        m_steps.append(Step{QStringList{"shell", "cmd", "package", "resolve-activity", "--brief"}
                            + intent + QStringList{"-p", target}, [this, target, intent](const QString &reply) {
            auto component = reply.section('\n', -1).trimmed();
            static const QRegularExpression safe(R"(\A[\w.]+/[.\w$]+\z)", QRegularExpression::UseUnicodePropertiesOption);
            if (!component.startsWith(target + '/') || !safe.match(component).hasMatch()) return false;
            component.replace("$", "\\$");
            m_steps.prepend(Step{QStringList{"shell", "am", "start", "-W"} + intent + QStringList{"-n", component},
                [](const QString &out) {
                    return out.split('\n').contains("Status: ok") && !out.contains("Error:") && !out.contains("Exception");
                }, Timeouts::launchMs});
            return true;
        }, Timeouts::commandMs, tr("Не найден стартовый экран приложения %1.").arg(target)});
    } else {
        return finish(tr("Неизвестное действие с приложением."));
    }
    run();
}
