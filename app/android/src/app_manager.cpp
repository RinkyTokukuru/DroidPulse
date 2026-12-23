#include "android/inc/app_manager.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/android_parsers.hpp"
#include "android/inc/timeouts.hpp"

#include <QFileInfo>
#include <QRegularExpression>

namespace Timeouts = Lab::Android::Timeouts;

bool AppManager::checkPackage(const QString &name)
{
    if (AndroidParsers::validPackage(name)) return true;
    emit message(tr("Имя пакета Android не задано или содержит недопустимые символы."), true);
    return false;
}

void AppManager::readInstalledVersion(const QString &packageName, quint64 request)
{
    if (!AndroidParsers::validPackage(packageName))
        return emit installedVersionReady(request, {});
    m_adb.command({"shell", "dumpsys", "package", packageName},
        [this, request, packageName](bool ok, QByteArray body, QString) {
            const auto version = ok ? AndroidParsers::installedVersion(QString::fromUtf8(body), packageName)
                                    : QString();
            emit installedVersionReady(request, version);
        }, Timeouts::probeMs);
}

void AppManager::install(const QString &path)
{
    if (!QFileInfo(path).isFile()) {
        emit message(tr("Файл APK не найден. %1").arg(path), true);
        emit installed(path, false);
        return;
    }
    emit message(tr("Установка %1…").arg(QFileInfo(path).fileName()), false);
    m_adb.command({"install", "-r", QFileInfo(path).absoluteFilePath()},
        [this, path, generation=m_session](bool ok, QByteArray out, QString error) {
            if (generation != m_session) return;
            const bool success = ok && out.contains("Success") && !out.contains("Failure");
            if (success) {
                emit message(tr("APK успешно установлен."), false);
            } else {
                if (error.isEmpty()) error = ProcessRunner::brief(QString::fromUtf8(out));
                QString why;
                if (error.contains("NO_MATCHING_ABIS"))
                    why = tr("Архитектура библиотек APK несовместима с устройством.");
                else if (error.contains("UPDATE_INCOMPATIBLE"))
                    why = tr("Установленная версия подписана другим ключом.");
                else if (error.contains("VERSION_DOWNGRADE"))
                    why = tr("На устройстве уже установлена более новая версия.");
                else if (error.contains("INSUFFICIENT_STORAGE"))
                    why = tr("Недостаточно места на устройстве.");
                else if (error.contains("OLDER_SDK"))
                    why = tr("Приложению нужна более новая версия Android.");
                else if (error.contains("MISSING_SPLIT"))
                    why = tr("Для установки требуются дополнительные части APK.");
                emit message(tr("Ошибка установки. %1").arg(why.isEmpty() ? error : why + " " + error), true);
            }
            emit installed(path, success);
        }, Timeouts::installMs);
}

void AppManager::launch(const QString &packageName)
{
    if (!checkPackage(packageName)) return;
    // Launcher activities need not declare CATEGORY_DEFAULT. Resolve the real
    // component on the selected device before starting an explicit intent.
    m_adb.command({"shell", "cmd", "package", "resolve-activity", "--brief", "-a",
         "android.intent.action.MAIN", "-c", "android.intent.category.LAUNCHER", "-p", packageName},
        [this, packageName, generation=m_session](bool resolved, QByteArray body, QString reason) {
            if (generation!=m_session) return;
            const auto component=QString::fromUtf8(body).trimmed().section('\n',-1).trimmed();
            static const QRegularExpression safe(R"(\A[\w.]+/[.\w$]+\z)",QRegularExpression::UseUnicodePropertiesOption);
            if (!resolved || !component.startsWith(packageName+'/') || !safe.match(component).hasMatch()) {
                emit message(tr("Не найден стартовый экран %1. %2").arg(packageName, resolved ? ProcessRunner::brief(component) : reason),true);
                return;
            }
            auto escaped=component;
            escaped.replace("$","\\$");
            m_adb.command({"shell", "am", "start", "-W", "-a", "android.intent.action.MAIN",
                 "-c", "android.intent.category.LAUNCHER", "-n", escaped},
            [this, packageName, generation](bool ok, QByteArray out, QString error) {
                if (generation != m_session) return;
                const auto response = QString::fromUtf8(out);
                if (!ok || response.contains("Error:") || response.contains("Status: timeout")
                    || response.contains("Exception")) {
                    emit message(tr("Не удалось запустить %1. %2").arg(packageName,
                                 error.isEmpty() ? ProcessRunner::brief(response) : error), true);
                    return;
                }
                const auto time = AndroidParsers::launchTime(response);
                emit message(time.isEmpty() ? tr("Команда запуска выполнена для %1").arg(packageName)
                                            : tr("Команда запуска выполнена для %1 за %2 мс").arg(packageName, time), false);
                emit packageChanged(packageName);
            }, Timeouts::launchMs);
        });
}

void AppManager::forceStop(const QString &packageName, bool relaunch)
{
    if (!checkPackage(packageName)) return;
    m_adb.command({"shell", "am", "force-stop", packageName},
        [this, packageName, relaunch, generation=m_session](bool ok, QByteArray out, QString error) {
            if (generation != m_session) return;
            if (!ok || out.contains("Exception") || out.contains("Error:")) {
                emit message(tr("Ошибка остановки. %1").arg(error.isEmpty() ? ProcessRunner::brief(QString::fromUtf8(out)) : error), true);
                return;
            }
            emit message(tr("Пакет остановлен. %1").arg(packageName), false);
            if (relaunch) launch(packageName);
            else emit packageChanged(packageName);
        });
}

void AppManager::stop(const QString &packageName)
{
    forceStop(packageName, false);
}

void AppManager::restart(const QString &packageName)
{
    forceStop(packageName, true);
}

void AppManager::clearData(const QString &packageName)
{
    if (!checkPackage(packageName)) return;
    m_adb.command({"shell", "pm", "clear", packageName}, [this, packageName, generation=m_session](bool ok, QByteArray out, QString error) {
        if (generation != m_session) return;
        if (ok && out.contains("Success"))
            emit message(tr("Очищены данные %1").arg(packageName), false);
        else
            emit message(tr("Не удалось очистить данные. %1").arg(error.isEmpty() ? ProcessRunner::brief(QString::fromUtf8(out)) : error), true);
    });
}
