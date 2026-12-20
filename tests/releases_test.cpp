#include "releases.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <cstring>

namespace Updates {
namespace {
const QString repo = "RinkyTokukuru/DroidPulse";
const QUrl api("https://api.github.com/repos/RinkyTokukuru/DroidPulse/releases/latest");
const QUrl asset("https://github.com/RinkyTokukuru/DroidPulse/releases/download/v1.10.0/DroidPulse-Windows-x64.zip");
const QUrl cdn("https://release-assets.githubusercontent.com/github-production-release-asset/file?test=1");
const QByteArray zip("PK\x03\x04" "fake release data");

QJsonObject validAsset()
{
    auto digest = QCryptographicHash::hash(zip, QCryptographicHash::Sha256).toHex();
    return {{"name", "DroidPulse-Windows-x64.zip"}, {"size", int(zip.size())}, {"state", "uploaded"},
            {"browser_download_url", asset.toString()}, {"digest", "sha256:" + QString::fromLatin1(digest)}};
}

QByteArray releaseJson(const QString &tag = "v1.10.0", QJsonArray assets = QJsonArray{validAsset()},
                       bool draft = false, bool prerelease = false)
{
    QJsonObject data{{"tag_name", tag}, {"draft", draft}, {"prerelease", prerelease},
                     {"html_url", "https://example.invalid/untrusted"}, {"assets", assets}};
    return QJsonDocument(data).toJson();
}

struct Response {
    int code;
    QByteArray data;
    QUrl redirect{};
};

class FakeReply final : public QNetworkReply {
public:
    FakeReply(QObject *parent, const QNetworkRequest &request, Response response)
        : QNetworkReply(parent), payload(std::move(response.data))
    {
        setRequest(request);
        setOperation(QNetworkAccessManager::GetOperation);
        setUrl(request.url());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, response.code);
        if (!response.redirect.isEmpty())
            setAttribute(QNetworkRequest::RedirectionTargetAttribute, response.redirect);
        setOpenMode(QIODevice::ReadOnly | QIODevice::Unbuffered);
        if (response.code != 0) {
            QTimer::singleShot(0, this, [this] {
                if (isFinished())
                    return;
                emit readyRead();
                if (!isFinished()) {
                    setFinished(true);
                    emit finished();
                }
            });
        }
    }

    void abort() override
    {
        if (isFinished())
            return;
        setError(OperationCanceledError, "canceled");
        setFinished(true);
        emit finished();
    }
    qint64 bytesAvailable() const override { return payload.size() - offset; }

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        const auto count = qMin(maxSize, bytesAvailable());
        if (!count)
            return -1;
        std::memcpy(data, payload.constData() + offset, size_t(count));
        offset += count;
        return count;
    }

private:
    QByteArray payload;
    qint64 offset = 0;
};

using Handler = std::function<Response(const QUrl &)>;
class FakeNetwork final : public QNetworkAccessManager {
public:
    explicit FakeNetwork(Handler fn) : handler(std::move(fn)) {}
protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &req, QIODevice *) override
    {
        if (op != GetOperation || req.rawHeader("User-Agent") != "DroidPulse-Updates" ||
            req.attribute(QNetworkRequest::RedirectPolicyAttribute) != QNetworkRequest::ManualRedirectPolicy)
            return new FakeReply(this, req, {400, {}});
        return new FakeReply(this, req, handler(req.url()));
    }
private:
    Handler handler;
};
} // namespace

class ReleasesTest final : public QObject {
    Q_OBJECT

    static void useFake(Releases &client, Handler handler)
    {
        client.makeNetwork = [handler] { return new FakeNetwork(handler); };
    }

    static void offer(Releases &client, Release &result)
    {
        useFake(client, [](const QUrl &url) -> Response {
            return url == api ? Response{200, releaseJson()} : Response{404, {}};
        });
        QSignalSpy checked(&client, &Releases::checked);
        client.check("https://github.com/" + repo + ".git/", "1.9.9");
        QTRY_COMPARE(checked.size(), 1);
        result = checked.first().first().value<Release>();
        QCOMPARE(result.version, "1.10.0");
        QCOMPARE(result.page, QUrl("https://github.com/RinkyTokukuru/DroidPulse/releases/tag/v1.10.0"));
        QCOMPARE(result.download, asset);
        QCOMPARE(result.sha256, QCryptographicHash::hash(zip, QCryptographicHash::Sha256).toHex());
        QCOMPARE(result.size, zip.size());
    }

private slots:
    void normalize()
    {
        QCOMPARE(Releases::normalize(" RinkyTokukuru/DroidPulse "), repo);
        QCOMPARE(Releases::normalize("https://GitHub.com/RinkyTokukuru/DroidPulse.git/"), repo);
        QCOMPARE(Releases::normalize("dev-123/app_demo.v1/"), "dev-123/app_demo.v1");
        for (auto invalid : {"http://github.com/x/y", "https://user@github.com/x/y", "github.com/x/y",
                             "https://github.com.evil.test/x/y", "x/y/z", "-owner/repo", "x/..", "x/a%2fb",
                             "x/y?x", "owner//repo", "x/y#fragment", "x/.", "owner/repo.git.git", ""})
            QVERIFY2(Releases::normalize(invalid).isEmpty(), invalid);
    }

    void stableReleaseOnly()
    {
        for (const auto &body : {releaseJson("v1.2.0"), releaseJson("1.2"), releaseJson("v1.1.99"),
                                 releaseJson("v2.0.0", {}, true), releaseJson("v2.0.0-beta", {}, false, true)}) {
            Releases client;
            useFake(client, [body](const QUrl &) { return Response{200, body}; });
            QSignalSpy checked(&client, &Releases::checked);
            client.check(repo, "1.2");
            QTRY_COMPARE(checked.size(), 1);
            QVERIFY(checked.first().first().value<Release>().version.isEmpty());
        }
    }

    void manualFallback()
    {
        for (auto field : {"digest", "name", "browser_download_url", "size", "state"}) {
            auto broken = validAsset();
            broken.insert(field, field == QByteArray("size") ? QJsonValue(129 * 1024 * 1024)
                                                             : QJsonValue("bad"));
            Releases client;
            useFake(client, [broken](const QUrl &) { return Response{200, releaseJson("v1.10.0", {broken})}; });
            QSignalSpy checked(&client, &Releases::checked);
            client.check(repo, "1.9");
            QTRY_COMPARE(checked.size(), 1);
            auto result = checked.first().first().value<Release>();
            QCOMPARE(result.version, "1.10.0");
            QCOMPARE(result.page, QUrl("https://github.com/RinkyTokukuru/DroidPulse/releases/tag/v1.10.0"));
            QVERIFY(result.download.isEmpty());
            QVERIFY(result.sha256.isEmpty());
        }
        Releases client;
        useFake(client, [](const QUrl &) { return Response{200, releaseJson("2.0", {})}; });
        QSignalSpy checked(&client, &Releases::checked);
        client.check(repo, "1.9");
        QTRY_COMPARE(checked.size(), 1);
        auto result = checked.first().first().value<Release>();
        QCOMPARE(result.version, "2.0.0");
        QCOMPARE(result.page, QUrl("https://github.com/RinkyTokukuru/DroidPulse/releases/tag/2.0"));
        QVERIFY(result.download.isEmpty());
    }

    void rejectBadMetadata()
    {
        for (auto body : {QByteArray("not JSON"), QByteArray(2 * 1024 * 1024 + 1, ' '),
                          releaseJson("../bad")}) {
            Releases client;
            useFake(client, [body](const QUrl &) { return Response{200, body}; });
            QSignalSpy failed(&client, &Releases::failed);
            client.check(repo, "1.0");
            QTRY_COMPARE(failed.size(), 1);
        }
    }

    void downloadAndNoOverwrite()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto path = tmp.filePath("update.zip");
        Releases client;
        Release release;
        offer(client, release);
        useFake(client, [](const QUrl &url) -> Response {
            if (url == asset)
                return {302, "redirect body", cdn};
            return url == cdn ? Response{200, zip} : Response{404, {}};
        });
        QSignalSpy success(&client, &Releases::downloaded);
        QSignalSpy failed(&client, &Releases::failed);
        QSignalSpy progress(&client, &Releases::progress);
        client.download(release, path);
        QTRY_VERIFY(!success.isEmpty() || !failed.isEmpty());
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        QVERIFY(!progress.isEmpty());
        QCOMPARE(progress.last().first().toLongLong(), release.size);
        client.download(release, path);
        QTRY_COMPARE(failed.size(), 1);
        QFile result(path);
        QVERIFY(result.open(QIODevice::ReadOnly));
        QCOMPARE(result.readAll(), zip);
        QCOMPARE(success.size(), 1);
    }

    void rejectedDownloadsLeaveNoFiles()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        Releases client;
        Release release;
        offer(client, release);
        const auto path = tmp.filePath("update.zip");
        QSignalSpy failed(&client, &Releases::failed);
        const QList<Response> bad{
            {302, {}, QUrl("https://github.com/other/project/releases/download/v1.10.0/DroidPulse-Windows-x64.zip")},
            {302, {}, QUrl("https://release-assets.githubusercontent.com.evil.test/file")},
            {302, {}, QUrl("http://release-assets.githubusercontent.com/file")},
            {302, {}, QUrl("https://user@objects.githubusercontent.com/file")},
            {302, {}, QUrl("https://objects.githubusercontent.com:9443/file")},
            {200, zip.chopped(1)}, {200, zip + "!"}, {200, QByteArray(zip.size(), 'a')}
        };
        for (auto response : bad) {
            useFake(client, [response](const QUrl &url) { return url == asset ? response : Response{200, zip}; });
            client.download(release, path);
            QTRY_COMPARE(failed.size(), 1);
            failed.clear();
            QVERIFY(QDir(tmp.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
        }
        release.download = QUrl("https://github.com/other/project/releases/download/v1.10.0/DroidPulse-Windows-x64.zip");
        client.download(release, path);
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(!QFileInfo::exists(path));
    }

    void cancellation()
    {
        Releases client;
        useFake(client, [](const QUrl &) { return Response{0, {}}; });
        QSignalSpy failed(&client, &Releases::failed);
        client.check(repo, "1.0");
        QTimer::singleShot(50, &client, &Releases::cancel);
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(failed.first().first().toString().contains("отменена"));
    }
};
} // namespace Updates

QTEST_GUILESS_MAIN(Updates::ReleasesTest)
#include "releases_test.moc"
