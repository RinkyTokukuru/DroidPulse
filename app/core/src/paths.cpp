#include "core/inc/paths.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace Lab {
QString dataRoot(const QString &appDir) {
    auto root = qEnvironmentVariable("APKLAB_DATA");
    if (root.isEmpty()) {
        // Both build/win64 and dist/DroidPulse share the checkout's data folder.
        // Don't pick up an unrelated "data" directory outside a checkout.
        QDir project(appDir.isEmpty() ? QCoreApplication::applicationDirPath() : appDir);
        if (project.cdUp() && (project.dirName()=="dist" || project.dirName()=="build")
            && project.cdUp() && QFileInfo(project.filePath("CMakeLists.txt")).isFile()
            && QFileInfo(project.filePath("app/main.cpp")).isFile()
            && QFileInfo(project.filePath("data")).isDir())
            root = project.filePath("data");
    }
    if (root.isEmpty()) {
        root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        const auto inUse = [](const QString &path) {
            return QFileInfo(historyPath(path)).isFile() || QFileInfo(settingsPath(path)).isFile()
                || QDir(defaultAvdPath(path)).exists() || QDir(defaultSdkPath(path)).exists();
        };
        // Reuse a previous portable installation in place, keeping database,
        // Android profiles and any absolute paths stored in the settings.
        const auto local = qEnvironmentVariable("LOCALAPPDATA");
        const auto oldRoot = QDir::fromNativeSeparators(local)+"/APK Lab/APK Lab";
        if (!local.isEmpty() && !inUse(root) && inUse(oldRoot)) root=oldRoot;
        // Earlier development builds kept data next to the checkout. Only
        // reuse that layout for an existing installation, never a new clone.
        QDir dir(appDir.isEmpty() ? QCoreApplication::applicationDirPath() : appDir);
        if (dir.cdUp() && (dir.dirName()=="dist" || dir.dirName()=="build")
            && dir.cdUp() && dir.dirName().compare("apk-lab",Qt::CaseInsensitive)==0 && dir.cdUp()) {
            const auto legacy=dir.filePath("apk-lab-data");
            if (inUse(legacy)) root=legacy;
        }
    }
    return QDir::fromNativeSeparators(QDir(root).absolutePath());
}

QString settingsPath(const QString &root) { return QDir(root).filePath("settings.ini"); }
QString profilesPath(const QString &root) { return QDir(root).filePath("profiles.json"); }
QString historyPath(const QString &root) { return QDir(root).absoluteFilePath("history.sqlite"); }
QString defaultSdkPath(const QString &root) { return root + "/sdk"; }
QString defaultAvdPath(const QString &root) { return root + "/avd"; }

// Пустой путь в настройках не должен превращаться в поиск программ в текущем каталоге.
QString adbPath(const QString &sdk) { return sdk + '/' + SdkTools::adb; }
QString emulatorPath(const QString &sdk) { return sdk + '/' + SdkTools::emulator; }
}
