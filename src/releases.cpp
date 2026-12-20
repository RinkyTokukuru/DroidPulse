#include "releases.h"

#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTemporaryFile>
#include <QThread>
#include <QTimer>
#include <array>
#include <memory>

namespace Updates {
namespace {
constexpr qint64 maxMetadata = 2 * 1024 * 1024;
constexpr qint64 maxArchive = 128 * 1024 * 1024;
constexpr int maxRedirects = 4;
constexpr auto archiveName = "DroidPulse-Windows-x64.zip";

std::array<int, 3> versionParts(const QString &version)
{
    static const QRegularExpression pattern(
        R"(\A(v?)([0-9]{1,9})\.([0-9]{1,9})(?:\.([0-9]{1,9}))?\z)");
    auto m = pattern.match(version);
    if (!m.hasMatch() || (!m.captured(1).isEmpty() && m.captured(4).isEmpty()))
        throw QStringLiteral("Ожидается номер версии в формате 1.2, 1.2.3 или v1.2.3.");
    return {m.captured(2).toInt(), m.captured(3).toInt(), m.captured(4).toInt()};
}

Release parseRelease(const QString &repo, const QString &current, const QByteArray &body)
{
    const auto doc = QJsonDocument::fromJson(body);
    if (!doc.isObject())
        throw QStringLiteral("GitHub вернул некорректное описание выпуска.");
    const auto object = doc.object();
    const auto tag = object.value("tag_name").toString();
    if (!object.value("draft").isBool() || !object.value("prerelease").isBool())
        throw QStringLiteral("GitHub вернул неполное описание выпуска.");
    if (object.value("draft").toBool() || object.value("prerelease").toBool())
        return {};
    const auto parts = versionParts(tag);
    if (parts <= versionParts(current))
        return {};

    // Derive both URLs from the validated repository and tag. Do not trust html_url.
    Release result;
    result.version = QStringLiteral("%1.%2.%3").arg(parts[0]).arg(parts[1]).arg(parts[2]);
    const auto base = "https://github.com/" + repo + "/releases/";
    result.page = QUrl(base + "tag/" + tag);
    const auto assets = object.value("assets").toArray();
    QJsonObject asset;
    for (const auto &item : assets) {
        const auto candidate = item.toObject();
        if (candidate.value("name").toString() != archiveName)
            continue;
        if (!asset.isEmpty())
            return result;
        asset = candidate;
    }
    const auto size = asset.value("size").toInteger();
    const auto digest = asset.value("digest").toString();
    static const QRegularExpression sha256(R"(\Asha256:([a-fA-F0-9]{64})\z)");
    const auto match = sha256.match(digest);
    if (size <= 0 || size > maxArchive || !match.hasMatch() ||
        asset.value("state").toString("uploaded") != "uploaded")
        return result;

    const auto url = asset.value("browser_download_url").toString();
    const auto prefix = "https://github.com/" + repo;
    const auto suffix = "/releases/download/" + tag + "/" + archiveName;
    if (!url.startsWith(prefix, Qt::CaseInsensitive) || url.mid(prefix.size()) != suffix)
        return result;
    result.download = QUrl(prefix + suffix, QUrl::StrictMode);
    result.size = size;
    result.sha256 = match.captured(1).toLatin1().toLower();
    return result;
}

bool trustedAssetHost(const QUrl &url)
{
    const auto host = url.host();
    return url.isValid() && url.scheme() == "https" && !url.hasFragment() &&
           (url.authority() == host || url.authority() == host + ":443") &&
           (host == "release-assets.githubusercontent.com" || host == "objects.githubusercontent.com" ||
            host == "github-releases.githubusercontent.com");
}

void checkStop(const std::atomic_bool &canceled, QDeadlineTimer deadline)
{
    if (canceled.load())
        throw QStringLiteral("Операция отменена.");
    if (deadline.hasExpired())
        throw QStringLiteral("Истекло время ожидания ответа GitHub.");
}

// Runs on the worker thread. Redirects are inspected before any subsequent request.
// Never include presigned download URLs or server-supplied response bodies in errors.
void transfer(QNetworkAccessManager &network, QUrl url, bool asset, qint64 limit,
              const std::atomic_bool &canceled, const std::function<bool(const QByteArray &)> &write)
{
    QDeadlineTimer deadline(asset ? 300000 : 30000);
    for (int hop = 0; ; ++hop) {
        checkStop(canceled, deadline);
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
        request.setTransferTimeout(asset ? 60000 : 15000);
        request.setRawHeader("User-Agent", "DroidPulse-Updates");
        request.setRawHeader("Accept", asset ? "application/octet-stream" : "application/vnd.github+json");
        request.setRawHeader("Accept-Encoding", "identity");

        QEventLoop loop;
        std::unique_ptr<QNetworkReply> reply(network.get(request));
        reply->setReadBufferSize(512 * 1024);
        QString error;
        qint64 bytes = 0;
        auto status = [&] { return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); };
        auto consume = [&] {
            while (reply->bytesAvailable() > 0 && error.isEmpty() && !canceled.load()) {
                const auto block = reply->read(64 * 1024);
                if (block.isEmpty())
                    break;
                bytes += block.size();
                if (bytes > (status() == 200 ? limit : 64 * 1024))
                    error = QStringLiteral("Ответ GitHub превышает допустимый размер.");
                else if (status() == 200 && !write(block))
                    error = QStringLiteral("Не удалось записать обновление. Проверьте свободное место и права доступа.");
                if (!error.isEmpty())
                    reply->abort();
            }
        };
        QObject::connect(reply.get(), &QIODevice::readyRead, &loop, consume);
        QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QTimer stop;
        QObject::connect(&stop, &QTimer::timeout, &loop, [&] {
            if (canceled.load() || deadline.hasExpired())
                reply->abort();
        });
        stop.start(100);
        if (!reply->isFinished())
            loop.exec();
        checkStop(canceled, deadline);
        consume();
        if (!error.isEmpty())
            throw error;
        const int code = status();
        if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
            const auto target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (!asset || hop >= maxRedirects || !trustedAssetHost(target))
                throw QStringLiteral("GitHub перенаправил запрос на недопустимый адрес.");
            url = target;
            continue;
        }
        if (code == 404)
            throw asset ? QStringLiteral("Архив выпуска не найден.")
                        : QStringLiteral("Публичный репозиторий или стабильный выпуск не найден.");
        if (code == 403 || code == 429)
            throw QStringLiteral("GitHub ограничил доступ. Повторите проверку позже.");
        if (code != 200 || reply->error() != QNetworkReply::NoError)
            throw QStringLiteral("Не удалось получить данные с GitHub. Проверьте подключение и повторите попытку.");
        return;
    }
}
} // namespace

Releases::Releases(QObject *parent)
    : QObject(parent), makeNetwork([] { return new QNetworkAccessManager; })
{
}

Releases::~Releases()
{
    cancel();
    if (job)
        job->wait();
}

QString Releases::normalize(const QString &input)
{
    QString repo = input.trimmed();
    const QString prefix = "https://github.com/";
    if (repo.startsWith(prefix, Qt::CaseInsensitive))
        repo.remove(0, prefix.size());
    if (repo.endsWith('/'))
        repo.chop(1);
    if (repo.endsWith(".git", Qt::CaseInsensitive))
        repo.chop(4);
    static const QRegularExpression slug(
        R"(\A([a-zA-Z0-9](?:[a-zA-Z0-9-]{0,37}[a-zA-Z0-9])?)/([a-zA-Z0-9_.-]{1,100})\z)");
    const auto match = slug.match(repo);
    if (!match.hasMatch() || match.captured(1).contains("--") ||
        match.captured(2) == "." || match.captured(2) == ".." ||
        repo.endsWith(".git", Qt::CaseInsensitive))
        return {};
    return repo;
}

void Releases::check(const QString &repo, const QString &currentVersion)
{
    if (job)
        return;
    offered = {};
    run(true, [this, slug = normalize(repo), currentVersion](QNetworkAccessManager &network) {
        if (slug.isEmpty())
            throw QStringLiteral("Укажите открытый репозиторий GitHub в формате владелец/репозиторий.");
        versionParts(currentVersion);
        const QUrl endpoint("https://api.github.com/repos/" + slug + "/releases/latest");
        QByteArray body;
        transfer(network, endpoint, false, maxMetadata, canceled, [&](const QByteArray &data) {
            body += data;
            return true;
        });
        return parseRelease(slug, currentVersion, body);
    });
}

void Releases::download(const Release &release, const QString &path)
{
    if (job)
        return;
    run(false, [this, expected = offered, release, path](QNetworkAccessManager &network) -> Release {
        if (expected.download.isEmpty() || release.version != expected.version ||
            release.page != expected.page || release.download != expected.download ||
            release.size != expected.size || release.sha256 != expected.sha256)
            throw QStringLiteral("Выпуск не прошёл проверку. Повторите поиск обновлений.");

        const QFileInfo target(path);
        if (!target.isAbsolute() || !target.absoluteDir().exists() ||
            target.exists() || target.isSymbolicLink() || target.isJunction())
            throw QStringLiteral("Для обновления нужен свободный путь в существующей папке.");
        QTemporaryFile output(target.absoluteDir().filePath(".droidpulse-update-XXXXXX"));
        if (!output.open())
            throw QStringLiteral("Не удалось создать временный файл обновления.");
        QCryptographicHash digest(QCryptographicHash::Sha256);
        QElapsedTimer throttle;
        throttle.start();
        emit progress(0, expected.size);
        transfer(network, expected.download, true, expected.size, canceled, [&](const QByteArray &block) {
            if (output.write(block) != block.size())
                return false;
            digest.addData(block);
            if (throttle.elapsed() >= 100) {
                emit progress(output.pos(), expected.size);
                throttle.restart();
            }
            return true;
        });
        if (output.pos() != expected.size || digest.result().toHex() != expected.sha256)
            throw QStringLiteral("Размер архива или контрольная сумма SHA-256 не совпадает с данными выпуска.");
        if (!output.flush() || !output.seek(0) || output.read(4) != QByteArray("PK\x03\x04", 4))
            throw QStringLiteral("Полученный файл не является ZIP-архивом.");
        checkStop(canceled, QDeadlineTimer(QDeadlineTimer::Forever));
        if (!output.rename(target.absoluteFilePath()))
            throw QStringLiteral("Не удалось сохранить обновление. Проверьте путь и права доступа.");
        output.setAutoRemove(false);
        emit progress(expected.size, expected.size);
        return {};
    });
}

void Releases::cancel()
{
    canceled.store(true);
}

void Releases::run(bool checking, std::function<Release(QNetworkAccessManager &)> task)
{
    struct Result { QString error; Release release; };
    auto result = std::make_shared<Result>();
    canceled.store(false);
    job = QThread::create([this, task = std::move(task), result] {
        try {
            std::unique_ptr<QNetworkAccessManager> network(makeNetwork());
            result->release = task(*network);
        } catch (const QString &error) {
            result->error = error;
        }
    });
    job->setParent(this);
    connect(job, &QThread::finished, this, [this, checking, result] {
        job->deleteLater();
        job = nullptr;
        if (!result->error.isEmpty()) {
            emit failed(result->error);
        } else if (checking) {
            offered = result->release;
            emit checked(offered);
        } else {
            emit downloaded();
        }
    }, Qt::QueuedConnection);
    QTimer::singleShot(0, job, [thread = job] { thread->start(); });
}
} // namespace Updates
