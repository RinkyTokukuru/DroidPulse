#include "updates/inc/updateprocess.hpp"
#include "updates/inc/update_limits.hpp"
#include "updates/inc/updatearchive.hpp"
#include "updates/inc/updatefiles.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>
#include <QVersionNumber>
#include <qt_windows.h>
#include <memory>

namespace Updates {
namespace {
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
const QString executable = "/DroidPulse.exe";

QString versionAt(const QString &dir)
{
    QFile marker(dir + "/DroidPulse.version");
    if (!marker.open(QIODevice::ReadOnly) || marker.size() > Limits::maxVersionBytes)
        return {};
    return QString::fromLatin1(marker.readAll().trimmed());
}

bool validStage(const QString &stage)
{
    static const QRegularExpression name(R"(\A\.droidpulse-update-[A-Za-z0-9]{6}\z)");
    QFileInfo info(stage);
    return name.match(info.fileName()).hasMatch() && info.isDir() &&
           !info.isJunction() && !info.isSymbolicLink();
}

// Both processes must see the expected executable at the other end. Never
// accept a user-supplied path to replace, or delete an arbitrary directory.
Handle peer(const QString &pid, const QString &exe)
{
    Handle process(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                               FALSE, pid.toUInt()), CloseHandle);
    wchar_t image[32768];
    DWORD size = DWORD(std::size(image));
    if (!process || !QueryFullProcessImageNameW(process.get(), 0, image, &size) ||
        QFileInfo(QString::fromWCharArray(image, size)) != QFileInfo(exe))
        process.reset();
    return process;
}

QString eventName(const QString &token)
{
    return "Local\\DroidPulse-" + token;
}

bool acknowledge(const QString &token)
{
    if (QUuid(token).isNull()) return false;
    Handle event(OpenEventW(EVENT_MODIFY_STATE, FALSE,
                            eventName(token).toStdWString().c_str()), CloseHandle);
    return event && SetEvent(event.get());
}

// Wait for the new process to load Qt and validate its arguments. A successful
// CreateProcess alone would miss errors such as a runtime DLL failing to load.
bool launch(const QString &dir, QStringList args)
{
    const auto token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    Handle ready(CreateEventW(nullptr, TRUE, FALSE,
                              eventName(token).toStdWString().c_str()), CloseHandle);
    if (!ready || GetLastError() == ERROR_ALREADY_EXISTS) return false;
    args << QString::number(QCoreApplication::applicationPid()) << token;
    qint64 pid = 0;
    if (!QProcess::startDetached(dir + executable, args, dir, &pid)) return false;
    Handle child(OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid)), CloseHandle);
    if (!child) return false;
    const HANDLE handles[] = {ready.get(), child.get()};
    return WaitForMultipleObjects(2, handles, FALSE, Limits::launchTimeoutMs) == WAIT_OBJECT_0;
}
} // namespace

bool portable()
{
    const QString dir = QCoreApplication::applicationDirPath();
    return versionAt(dir) == QCoreApplication::applicationVersion() &&
           QFileInfo(dir + "/DroidPulse.files").isFile() &&
           QFileInfo(dir + executable) == QFileInfo(QCoreApplication::applicationFilePath());
}

QString prepare(const QString &stage, const QString &version)
{
    const auto error = unpack(stage + "/package.zip", stage, version);
    if (!error.isEmpty()) return error;
    const auto conflict = checkFiles(QCoreApplication::applicationDirPath(), stage);
    if (!conflict.isEmpty()) return conflict;
    if (!launch(stage + "/DroidPulse", {"--apply-update", version}))
        return QCoreApplication::translate("UpdateProcess", "Не удалось запустить обновление. Проверьте комплект выпуска и права на папку программы.");
    return {};
}

int apply(const QStringList &args)
{
    // This instance is running from <installed>/.droidpulse-update-XXXXXX/DroidPulse.
    QDir dir(QCoreApplication::applicationDirPath());
    if (args.size() != 5 || args[2] != QCoreApplication::applicationVersion() ||
        !portable() || dir.dirName() != "DroidPulse" || !dir.cdUp()) return 6;
    const auto stage = dir.absolutePath();
    if (!validStage(stage) || !dir.cdUp()) return 6;
    const auto target = dir.absolutePath();
    const auto oldVersion = QVersionNumber::fromString(versionAt(target));
    auto previous = peer(args[3], target + executable);
    if (oldVersion.isNull() || oldVersion >= QVersionNumber::fromString(args[2]) ||
        !previous || !acknowledge(args[4])) return 6;
    if (WaitForSingleObject(previous.get(), Limits::exitTimeoutMs) != WAIT_OBJECT_0) {
        QMessageBox::warning(nullptr, "DroidPulse", QCoreApplication::translate("UpdateProcess", "Не удалось дождаться закрытия DroidPulse. Обновление отменено."));
        return 7;
    }
    previous.reset();
    const QString error = replaceFiles(target, stage, [&] {
        return launch(target, {"--finish-update", QFileInfo(stage).fileName()});
    });
    if (error.isEmpty()) return 0;
    QMessageBox::critical(nullptr, QCoreApplication::translate("UpdateProcess", "Не удалось обновить DroidPulse"),
                          QCoreApplication::translate("UpdateProcess", "%1\n\nПапка обновления\n%2").arg(error, QDir::toNativeSeparators(stage)));
    return 8;
}

bool finish(const QStringList &args)
{
    // Only the restarted program may remove its own helper and backup, after
    // the helper exits. A failed handoff keeps the backup available.
    if (args.size() != 5 || QFileInfo(args[2]).fileName() != args[2]) return false;
    const QString stage = QCoreApplication::applicationDirPath() + "/" + args[2];
    if (!validStage(stage) || !portable()) return false;
    auto helper = peer(args[3], stage + "/DroidPulse" + executable);
    if (!helper || !acknowledge(args[4])) return false;
    auto *timer = new QTimer(qApp);
    std::shared_ptr<void> handle(std::move(helper));
    QObject::connect(timer, &QTimer::timeout, timer, [timer, handle, stage] {
        if (WaitForSingleObject(handle.get(), 0) != WAIT_OBJECT_0) return;
        timer->stop();
        timer->deleteLater();
        if (validStage(stage) && QDir(stage + "/backup").exists())
            QDir(stage).removeRecursively();
    });
    timer->start(Limits::cleanupPollMs);
    return true;
}
} // namespace Updates
