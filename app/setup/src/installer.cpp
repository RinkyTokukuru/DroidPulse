#include "setup/inc/installer.hpp"
#include "setup/inc/system_image_manager.hpp"
#include "core/inc/formatting.hpp"
#include "core/inc/paths.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <algorithm>
#include <functional>
#include <memory>

namespace {
constexpr qint64 MiB = 1024 * 1024;
struct Component {
    QString name;
    QString target;
    QStringList required;
    QString url;
    qint64 bytes;
    QByteArray sha1;
    qint64 expanded;
    const Lab::AndroidImage *image = nullptr;
};

// Stable Windows packages, android-sdk-license. URLs, sizes and checksums from
// dl.google.com/android/repository/ : repository2-3.xml,
// sys-img/google_apis/sys-img2-3.xml and sys-img/android/sys-img2-4.xml.
const QList<Component> components = [] {
    QList<Component> result{
    {"Platform-Tools 37.0.3", "platform-tools", {"adb.exe", "AdbWinApi.dll", "AdbWinUsbApi.dll"},
     "platform-tools_r37.0.3-win.zip", 8188601, "7fea85bc18d0480bc81d3603952d666f49496e5a", 24 * MiB},
    {"Build-Tools 36.0.0", "build-tools/36.0.0", {Lab::SdkTools::aapt2},
     "build-tools_r36_windows.zip", 58699878, "f16ccffd34de8790dede813a6c7d8e2c11a27b50", 160 * MiB},
    {"Android Emulator 37.3.10", "emulator",
     {"emulator.exe", "qemu/windows-x86_64/qemu-system-x86_64.exe"},
     "emulator-windows_x64-16970787.zip", 456613348, "7599293267e61ce67423f87848ff8219da09258b", 1152 * MiB},
    };
    for (const auto &image : Lab::ImageCatalog::all()) {
        result.append({image.label(), image.target(), Lab::ImageCatalog::requiredFiles(), image.url(),
                       image.bytes, image.sha1, image.expandedBytes, &image});
    }
    return result;
}();

bool complete(const QString &dir, const Component &c)
{
    if (c.image) return c.image->complete(dir);
    return std::all_of(c.required.cbegin(), c.required.cend(), [&](const QString &file) {
        const QFileInfo f(QDir(dir).filePath(file));
        return f.isFile() && f.size() > 0;
    });
}

QList<int> pending(const QString &root, const QString &imageId, bool update)
{
    QList<int> result;
    for (int i = 0; i < components.size(); ++i) {
        const auto &c = components.at(i);
        if (c.image && c.image->id != imageId)
            continue;
        if (!QDir::isAbsolutePath(root)) {
            result.append(i);
            continue;
        }
        if (!(update && c.image) && complete(QDir(root).filePath(c.target), c))
            continue;
        if (c.target.startsWith("build-tools/")) {
            QDir versions(QDir(root).filePath(Lab::SdkTools::buildTools));
            auto entries = versions.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            if (std::any_of(entries.cbegin(), entries.cend(), [&](const QString &version) {
                    return complete(versions.filePath(version), c);
                }))
                continue;
        }
        result.append(i);
    }
    return result;
}

void checkCanceled(const std::atomic_bool &canceled)
{
    if (canceled.load())
        throw QCoreApplication::translate("SdkInstaller", "Установка отменена. Уже установленные компоненты сохранены.");
}

struct Download {
    qint64 bytes = 0;
    QByteArray sha1;
};

Download download(QNetworkAccessManager &network, const Component &c, const QString &path,
                  const std::atomic_bool &cancel, const std::function<void(qint64)> &progress)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        throw QCoreApplication::translate("SdkInstaller", "Невозможно создать временный архив. %1").arg(file.errorString());
    QNetworkRequest req(QUrl("https://dl.google.com/android/repository/" + c.url));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    // Large SDK archives can take longer to start on a caching proxy.
    req.setTransferTimeout(c.bytes > 100 * MiB ? 300000 : 60000);
    req.setRawHeader("Accept-Encoding", "identity");
    QEventLoop loop;
    std::unique_ptr<QNetworkReply> reply(network.get(req));
    reply->setReadBufferSize(2 * MiB);
    QCryptographicHash hash(QCryptographicHash::Sha1);
    QString error;
    QElapsedTimer throttle;
    throttle.start();
    auto drain = [&] {
        while (!cancel.load() && error.isEmpty() && reply->bytesAvailable()) {
            const QByteArray block = reply->read(256 * 1024);
            if (block.isEmpty())
                break;
            if (file.pos() + block.size() > c.bytes)
                error = QCoreApplication::translate("SdkInstaller", "Сервер прислал архив неожиданного размера.");
            else if (file.write(block) != block.size())
                error = QCoreApplication::translate("SdkInstaller", "Ошибка записи архива. %1").arg(file.errorString());
            if (!error.isEmpty()) {
                reply->abort();
                break;
            }
            hash.addData(block);
            if (throttle.elapsed() >= 100) {
                progress(file.pos());
                throttle.restart();
            }
        }
    };
    QObject::connect(reply.get(), &QIODevice::readyRead, &loop, drain);
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer monitor;
    QObject::connect(&monitor, &QTimer::timeout, &loop, [&] {
        if (cancel.load())
            reply->abort();
    });
    monitor.start(125);
    if (!reply->isFinished())
        loop.exec();
    checkCanceled(cancel);
    drain();
    if (!error.isEmpty())
        throw error;
    if (reply->error() != QNetworkReply::NoError ||
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
        throw QCoreApplication::translate("SdkInstaller", "Не удалось скачать %1 с dl.google.com. %2").arg(c.name, reply->errorString());
    if (!file.flush())
        throw QCoreApplication::translate("SdkInstaller", "Не удалось записать архив на диск. %1").arg(file.errorString());
    return {file.pos(), hash.result().toHex()};
}

QByteArray tar(const QString &workDir, const QStringList &arguments, const std::atomic_bool &cancel)
{
    QProcess tool;
    tool.setWorkingDirectory(workDir);
    const auto exe = QDir(qEnvironmentVariable("SystemRoot", "C:/Windows")).filePath("System32/tar.exe");
    tool.start(exe, arguments);
    if (!tool.waitForStarted(5000))
        throw QCoreApplication::translate("SdkInstaller", "Не удалось запустить встроенный Windows tar.exe. %1").arg(tool.errorString());
    QElapsedTimer elapsed;
    elapsed.start();
    while (!tool.waitForFinished(150) && tool.state() != QProcess::NotRunning) {
        if (cancel.load() || elapsed.elapsed() > 900000) {
            tool.kill();
            tool.waitForFinished();
            checkCanceled(cancel);
            throw QCoreApplication::translate("SdkInstaller", "Превышено время распаковки архива.");
        }
    }
    checkCanceled(cancel);
    if (tool.exitStatus() != QProcess::NormalExit || tool.exitCode() != 0)
        throw QCoreApplication::translate("SdkInstaller", "Не удалось распаковать архив. %1")
            .arg(QString::fromLocal8Bit(tool.readAllStandardError()).trimmed().left(500));
    return tool.readAllStandardOutput();
}

QString extract(const QDir &stage, const Component &c, const std::atomic_bool &cancel)
{
    // Only the pinned and verified Google archives reach tar. Check entry paths
    // and extract into a private, initially empty directory on the target volume.
    const auto entries = tar(stage.path(), {"-tf", "package.zip"}, cancel).split('\n');
    for (auto line : entries) {
        line.replace('\\', '/');
        if (line.startsWith('/') || line.contains(':') || line.split('/').contains(".."))
            throw QCoreApplication::translate("SdkInstaller", "В архиве обнаружен небезопасный путь.");
    }
    if (!stage.mkdir("out"))
        throw QCoreApplication::translate("SdkInstaller", "Не удалось создать временную папку.");
    tar(stage.path(), {"-xf", "package.zip", "-C", "out"}, cancel);
    const QDir unpacked(stage.filePath("out"));
    const auto dirs = unpacked.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (dirs.size() != 1 || dirs.first().isSymbolicLink() || dirs.first().isJunction() ||
        !complete(dirs.first().absoluteFilePath(), c))
        throw QCoreApplication::translate("SdkInstaller", "В архиве отсутствуют обязательные файлы %1.").arg(c.name);
    checkCanceled(cancel);
    return dirs.first().absoluteFilePath();
}
} // namespace

SdkInstaller::SdkInstaller(QObject *parent) : QObject(parent) {}

SdkInstaller::~SdkInstaller()
{
    cancel();
    if (job)
        job->wait();
}

QStringList SdkInstaller::missing(const QString &sdkRoot, const QString &imageId, bool update)
{
    if (!Lab::ImageCatalog::get(imageId).valid())
        return {QCoreApplication::translate("SdkInstaller", "Этот образ Android не поддерживается.")};
    QStringList list;
    for (int i : pending(sdkRoot, imageId, update))
        list.append(components.at(i).name);
    return list;
}

qint64 SdkInstaller::downloadSize(const QString &sdkRoot, const QString &imageId, bool update)
{
    if (!Lab::ImageCatalog::get(imageId).valid()) return 0;
    qint64 bytes = 0;
    for (int i : pending(sdkRoot, imageId, update))
        bytes += components.at(i).bytes;
    return bytes;
}

bool SdkInstaller::verified(int index, qint64 size, const QByteArray &sha1Hex)
{
    if (index < 0 || index >= components.size())
        return false;
    const auto &c = components.at(index);
    return size == c.bytes && sha1Hex == c.sha1;
}

void SdkInstaller::start(const QString &sdkRoot, const QString &imageId)
{
    Lab::Config cfg;
    cfg.sdk = sdkRoot;
    cfg.imageId = imageId;
    begin(cfg, false);
}

void SdkInstaller::updateImage(const Lab::Config &config)
{
    begin(config, true);
}

void SdkInstaller::begin(const Lab::Config &config, bool update)
{
    if (job)
        return;
    canceled.store(false);
    auto error = std::make_shared<QString>();
    job = QThread::create([this, config, update, error] {
        try {
            checkCanceled(canceled);
            install(config, update);
        } catch (const QString &message) {
            *error = message;
        }
    });
    job->setParent(this);
    connect(job, &QThread::finished, this, [this, error] {
        job->deleteLater();
        job = nullptr;
        emit finished(error->isEmpty(), error->isEmpty() ? QCoreApplication::translate("SdkInstaller", "Компоненты Android SDK готовы.") : *error);
    }, Qt::QueuedConnection);
    // Delay startup by one event loop turn to allow immediate cancellation.
    QTimer::singleShot(0, job, [thread = job] { thread->start(); });
}

void SdkInstaller::cancel()
{
    canceled.store(true);
}

void SdkInstaller::install(const Lab::Config &config, bool update)
{
    const auto &sdkRoot = config.sdk;
    if (!Lab::SystemImageManager::safePath(sdkRoot) || QDir(sdkRoot).isRoot())
        throw QCoreApplication::translate("SdkInstaller", "Выберите отдельную папку Android SDK с полным путём.");
    const auto &image = config.image();
    if (!image.valid()) throw QCoreApplication::translate("SdkInstaller", "Этот образ Android не поддерживается.");
    if (update) {
        const auto state = Lab::SystemImageManager::inspect(config);
        if (!state.block.isEmpty()) throw state.block;
        if (!state.managed || state.revision >= image.revision)
            throw QCoreApplication::translate("SdkInstaller", "Обновление образа недоступно.");
    }
    const auto todo = pending(sdkRoot, config.imageId, update);
    if (todo.isEmpty())
        return;
    const QDir sdk(sdkRoot);
    qint64 total = 0;
    qint64 unpacked = 0;
    qint64 largest = 0;
    for (int i : todo) {
        const auto &c = components.at(i);
        const auto target = sdk.filePath(c.target);
        if (!Lab::SystemImageManager::safePath(target) || (QFileInfo::exists(target) && !(update && c.image)))
            throw QCoreApplication::translate("SdkInstaller", "Неполный компонент уже занимает %1. Выберите другую папку SDK, чтобы сохранить файлы.").arg(target);
        total += c.bytes;
        unpacked += c.expanded;
        largest = std::max(largest, c.bytes);
    }
    if (!QDir().mkpath(sdkRoot))
        throw QCoreApplication::translate("SdkInstaller", "Не удалось создать папку SDK. Проверьте путь и права доступа.");
    const QStorageInfo disk(sdkRoot);
    const auto required = largest + unpacked + 6 * 1024 * MiB;
    if (!disk.isReady() || disk.bytesAvailable() < required)
        throw QCoreApplication::translate("SdkInstaller", "Для загрузки, распаковки и виртуального устройства нужно %1 свободного места.")
            .arg(Lab::prettySize(required));

    QNetworkAccessManager network;
    qint64 done = 0;
    for (int i : todo) {
        checkCanceled(canceled);
        const auto &c = components.at(i);
        QTemporaryDir stage(sdk.filePath(".apk-lab-sdk-XXXXXX"));
        if (!stage.isValid())
            throw QCoreApplication::translate("SdkInstaller", "Не удалось создать временную папку в SDK. %1").arg(stage.errorString());
        auto notify = [&](qint64 bytes) { emit progress(c.name, done + bytes, total, false); };
        notify(0);
        const auto result = download(network, c, stage.filePath("package.zip"), canceled, notify);
        if (!verified(i, result.bytes, result.sha1))
            throw QCoreApplication::translate("SdkInstaller", "Архив %1 не прошёл проверку размера и контрольной суммы. Повторите загрузку.").arg(c.name);
        done += c.bytes;
        emit progress(c.name, done, total, true);
        deployPackage(config, stage.path(), i, update);
    }
}

void SdkInstaller::deployPackage(const Lab::Config &config, const QString &stage, int index, bool update)
{
    const auto &c = components.at(index);
    const auto prepared = extract(QDir(stage), c, canceled);
    const auto target = QDir(config.sdk).filePath(c.target);
    if (c.image && !Lab::SystemImageManager::record(prepared, *c.image))
        throw QCoreApplication::translate("SdkInstaller", "Не удалось проверить распакованные файлы образа.");
    checkCanceled(canceled);
    if (update && c.image) {
        const auto error = Lab::SystemImageManager::replace(config, prepared);
        if (!error.isEmpty()) throw error;
    } else if (!Lab::SystemImageManager::safePath(target) ||
               !QDir().mkpath(QFileInfo(target).absolutePath()) || QFileInfo::exists(target) ||
               !QDir().rename(prepared, target)) {
        throw QCoreApplication::translate("SdkInstaller", "Не удалось разместить компонент в %1. Проверьте права и содержимое папки.").arg(target);
    }
}
