#include "android/inc/apk_analyzer.hpp"
#include "core/inc/localization.hpp"
#include "android/inc/android_parsers.hpp"
#include "android/inc/timeouts.hpp"

#include <QDir>
#include <QFileInfo>
#include <utility>

namespace {
QString iconTool()
{
    // Windows 10 ships bsdtar. Stream only the selected entry to stdout.
    return QDir(qEnvironmentVariable("SystemRoot", "C:/Windows")).filePath("System32/tar.exe");
}
}

void ApkAnalyzer::analyze(const QString &path, quint64 request)
{
    auto file = QFileInfo(path);
    if (!file.isFile() || !file.isReadable() || m_aapt.isEmpty()) {
        emit message(m_aapt.isEmpty() ? tr("Не найден aapt2.exe. Установите Android SDK Build-Tools.")
                                      : tr("Не удалось открыть файл %1").arg(path), true);
        emit analyzed(path, {}, request);
        return;
    }
    const auto fullPath = file.absoluteFilePath();
    // Смена SDK во время чтения не должна смешивать версии AAPT2 в одном анализе.
    const auto aapt = m_aapt;
    m_runner.run(aapt, {"dump", "badging", fullPath}, [this, path, fullPath, aapt, request](bool ok, QByteArray out, QString err) {
        QString icon;
        auto info = AndroidParsers::manifest(QString::fromUtf8(out), &icon, Lab::languageCode());
        if (!ok || info.isEmpty()) {
            emit message(tr("Не удалось разобрать APK. %1").arg(err), true);
            emit analyzed(path, {}, request);
            return;
        }
        info.insert("size", QFileInfo(fullPath).size());
        m_runner.run(aapt, {"dump", "xmltree", "--file", "AndroidManifest.xml", fullPath},
            [this, info, icon, path, request](bool success, QByteArray tree, QString error) mutable {
                if (!success) emit message(tr("Не удалось получить компоненты APK. %1").arg(error), true);
                info.insert("components", AndroidParsers::components(QString::fromUtf8(tree)));
                analyzeArchive(path, std::move(info), icon, request);
            });
    }, Lab::Android::Timeouts::apkBadgingMs);
}

void ApkAnalyzer::analyzeArchive(const QString &path, QVariantMap info, const QString &iconPath, quint64 request)
{
    if (!QFileInfo(iconTool()).isFile()) {
        emit analyzed(path, info, request);
        return;
    }
    const auto fullPath = QFileInfo(path).absoluteFilePath();
    m_runner.run(iconTool(), {"-tf", fullPath},
        [this, info, iconPath, path, fullPath, request](bool ok, QByteArray out, QString) mutable {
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
                emit analyzed(path, info, request);
                return;
            }
            m_runner.run(iconTool(), {"-xOf", fullPath, "--", iconPath},
                [this, info, path, request](bool success, QByteArray data, QString) mutable {
                    if (success) info.insert("icon", data);
                    emit analyzed(path, info, request);
                }, Lab::Android::Timeouts::apkIconMs, 2 * 1024 * 1024);
        });
}
