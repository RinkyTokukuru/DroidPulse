#include "updates/inc/releases_test.hpp"

#include "updates/inc/releases.hpp"
#include "updates/inc/install_dialog.hpp"
#include "updates/inc/update_button.hpp"
#include "core/inc/localization.hpp"

#include <QApplication>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>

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

struct UpdateProfile {
    QTemporaryDir root;
    QSettings prefs{root.filePath("settings.ini"), QSettings::IniFormat};
    const QByteArray original = qgetenv("APKLAB_DATA");

    UpdateProfile() {
        QCoreApplication::setApplicationVersion("1.2.1");
        qputenv("APKLAB_DATA", root.path().toUtf8());
        prefs.beginGroup("updates");
    }
    ~UpdateProfile() {
        if (original.isNull()) qunsetenv("APKLAB_DATA");
        else qputenv("APKLAB_DATA", original);
    }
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

void ReleasesTest::useFake(Releases &client, Handler handler)
{
    client.makeNetwork = [handler] { return new FakeNetwork(handler); };
}

void ReleasesTest::offer(Releases &client, Release &result)
{
    useFake(client, [](const QUrl &url) -> Response {
        return url == api ? Response{200, releaseJson()} : Response{404, {}};
    });
    QSignalSpy checked(&client, &Releases::checked);
    client.check("1.9.9");
    QTRY_COMPARE(checked.size(), 1);
    result = checked.first().first().value<Release>();
    QCOMPARE(result.version, "1.10.0");
    QCOMPARE(result.page, QUrl("https://github.com/RinkyTokukuru/DroidPulse/releases/tag/v1.10.0"));
    QCOMPARE(result.download, asset);
    QCOMPARE(result.sha256, QCryptographicHash::hash(zip, QCryptographicHash::Sha256).toHex());
    QCOMPARE(result.size, zip.size());
}

void ReleasesTest::officialUpdates()
{
    QCOMPARE(Releases::repository(), repo);
    for (const auto &foreign : {"elsewhere/DroidPulse", ""}) {
        UpdateProfile profile;
        QVERIFY(profile.root.isValid());
        profile.prefs.setValue("repo", foreign);
        profile.prefs.setValue("auto", false);
        profile.prefs.setValue("lastCheck", QDateTime::currentSecsSinceEpoch());
        profile.prefs.setValue("available", "98.0.0");
        profile.prefs.sync();
        QWidget host;
        UpdateButton button([] { return true; }, &host);
        QVERIFY(button.isHidden());
        auto *client = button.findChild<Releases *>();
        QVERIFY(client);
        useFake(*client, [](const QUrl &url) -> Response {
            return url == api ? Response{200, releaseJson()} : Response{404, {}};
        });
        QSignalSpy checked(client, &Releases::checked);
        button.checkOnStartup();
        button.checkOnStartup();
        QTRY_COMPARE(checked.size(), 1);
        QVERIFY(!button.isHidden());
        QVERIFY(button.toolTip().isEmpty());
        QVERIFY(button.accessibleDescription().contains(repo));
        QVERIFY(button.accessibleDescription().contains("1.10.0"));
        QVERIFY(!QApplication::activeModalWidget());
        profile.prefs.sync();
        QCOMPARE(profile.prefs.value("repo").toString(), QString(foreign));
        QCOMPARE(profile.prefs.value("available").toString(), "98.0.0");
        QCOMPARE(profile.prefs.value(repo + "/available").toString(), "1.10.0");
        QVERIFY(profile.prefs.value(repo + "/lastCheck").toLongLong() > 0);
        UpdateButton next([] { return true; }, &host);
        auto *again = next.findChild<Releases *>();
        QVERIFY(again);
        useFake(*again, [](const QUrl &) -> Response { return {500, {}}; });
        next.checkOnStartup();
        QVERIFY(!again->job);
        QVERIFY(!next.isHidden());
        QVERIFY(next.toolTip().isEmpty());
        QVERIFY(next.accessibleDescription().contains("1.10.0"));
    }
}

void ReleasesTest::previousCache()
{
    for (const auto &source : {QString(), repo, repo.toLower()}) {
        UpdateProfile profile;
        QVERIFY(profile.root.isValid());
        if (!source.isNull()) profile.prefs.setValue("repo", source);
        profile.prefs.setValue("available", "1.3.0");
        profile.prefs.setValue("lastCheck", QDateTime::currentSecsSinceEpoch() - 600);
        profile.prefs.sync();
        QWidget host;
        UpdateButton button([] { return true; }, &host);
        auto *client = button.findChild<Releases *>();
        QVERIFY(client);
        useFake(*client, [](const QUrl &) -> Response { return {500, {}}; });
        button.checkOnStartup();
        QVERIFY(!client->job);
        QVERIFY(!button.isHidden());
        QVERIFY(button.toolTip().isEmpty());
        QVERIFY(button.accessibleDescription().contains("1.3.0"));
        QVERIFY(!profile.prefs.contains(repo + "/lastCheck"));
    }
}

void ReleasesTest::checkSchedule()
{
    UpdateProfile profile;
    QVERIFY(profile.root.isValid());
    QWidget host;
    for (const auto &invalid : {"1.2.1", "1.0.0", "999.0.0-beta", "../123"}) {
        profile.prefs.setValue(repo + "/available", invalid);
        profile.prefs.sync();
        UpdateButton button([] { return true; }, &host);
        QVERIFY(button.isHidden());
    }
    for (const auto elapsed : {86400, -3600}) {
        profile.prefs.setValue(repo + "/lastCheck", QDateTime::currentSecsSinceEpoch() - elapsed);
        profile.prefs.setValue(repo + "/available", "1.3.0");
        profile.prefs.sync();
        UpdateButton button([] { return true; }, &host);
        auto *client = button.findChild<Releases *>();
        QVERIFY(client);
        useFake(*client, [](const QUrl &) -> Response { return {503, {}}; });
        QSignalSpy failed(client, &Releases::failed);
        button.checkOnStartup();
        QVERIFY(!button.isEnabled());
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(!QApplication::activeModalWidget());
        QVERIFY(!button.isHidden());
        QVERIFY(button.isEnabled());
        button.checkOnStartup();
        QVERIFY(!client->job);
    }
    profile.prefs.setValue(repo + "/lastCheck", 0);
    profile.prefs.sync();
    UpdateButton button([] { return true; }, &host);
    auto *client = button.findChild<Releases *>();
    QVERIFY(client);
    useFake(*client, [](const QUrl &) -> Response { return {200, releaseJson("v1.2.1")}; });
    QSignalSpy checked(client, &Releases::checked);
    button.checkOnStartup();
    QTRY_COMPARE(checked.size(), 1);
    QVERIFY(button.isHidden());
    QVERIFY(profile.prefs.value(repo + "/available").toString().isEmpty());
}

void ReleasesTest::confirmation()
{
    UpdateProfile profile;
    QVERIFY(profile.root.isValid());
    profile.prefs.setValue(repo + "/available", "1.3.0");
    profile.prefs.sync();
    QWidget host;
    bool idle = false;
    UpdateButton button([&] { return idle; }, &host);
    auto *client = button.findChild<Releases *>();
    QVERIFY(client);
    useFake(*client, [](const QUrl &url) -> Response {
        return url == api ? Response{200, releaseJson()} : Response{500, {}};
    });
    QSignalSpy checked(client, &Releases::checked);
    QSignalSpy downloaded(client, &Releases::downloaded);
    QStringList prompts;
    QTimer dismiss;
    connect(&dismiss, &QTimer::timeout, &button, [&] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            prompts << box->text();
            box->reject();
        }
    });
    dismiss.start(10);
    button.click();
    QCOMPARE(prompts.size(), 1);
    QVERIFY(!client->job);
    idle = true;
    button.click();
    idle = false; // Сеанс начался, пока выполнялся запрос.
    QTRY_COMPARE(checked.size(), 1);
    QCOMPARE(prompts.size(), 2);
    QCOMPARE(prompts.first(), prompts.last());
    idle = true;
    button.click();
    QTRY_COMPARE(checked.size(), 2);
    QCOMPARE(prompts.size(), 3);
    QVERIFY(prompts.last().contains(repo));
    QVERIFY(downloaded.isEmpty());
    QVERIFY(!button.installing());
    QVERIFY(button.isEnabled());
}

void ReleasesTest::installDialog()
{
    UpdateProfile profile;
    QVERIFY(profile.root.isValid());
    QVERIFY(Lab::setLanguage("ru"));
    InstallDialog dialog;
    auto *cancel = dialog.findChild<QPushButton *>("cancel");
    auto *bar = dialog.findChild<QProgressBar *>("bar");
    auto *text = dialog.findChild<QLabel *>("text");
    QVERIFY(cancel && bar && text);
    QSignalSpy cancelled(&dialog, &InstallDialog::cancelRequested);
    dialog.show();
    dialog.setProgress(25, 50);
    QCOMPARE(bar->value(), 50);
    cancel->click();
    QVERIFY(dialog.cancelling() && !cancel->isEnabled());
    dialog.reject();
    QVERIFY(dialog.isVisible());
    QCOMPARE(cancelled.size(), 1);
    QVERIFY(!dialog.beginPreparation());
    dialog.setProgress(50, 50);
    QCOMPARE(bar->value(), 50);
    QCOMPARE(text->text(), "Отменяем загрузку…");

    InstallDialog verifying;
    QSignalSpy ignored(&verifying, &InstallDialog::cancelRequested);
    auto *status = verifying.findChild<QLabel *>("text");
    auto *progress = verifying.findChild<QProgressBar *>("bar");
    QVERIFY(status && progress);
    verifying.show();
    QVERIFY(verifying.beginPreparation());
    QCOMPARE(progress->maximum(), 0);
    QTest::keyClick(&verifying, Qt::Key_Escape);
    QVERIFY(ignored.isEmpty() && verifying.isVisible() && !verifying.cancelling());
    QVERIFY(Lab::setLanguage("en"));
    QTRY_COMPARE(text->text(), "Cancelling download…");
    QTRY_COMPARE(status->text(), "Verifying the package and preparing to restart…");
    QVERIFY(!cancel->isEnabled());
    QCOMPARE(bar->value(), 50);
    QVERIFY(Lab::setLanguage("ru"));
    QTRY_COMPARE(status->text(), "Проверяем комплект и готовим перезапуск…");
}

void ReleasesTest::stableReleaseOnly()
{
    for (const auto &body : {releaseJson("v1.2.0"), releaseJson("1.2"), releaseJson("v1.1.99"),
                             releaseJson("v2.0.0", {}, true), releaseJson("v2.0.0-beta", {}, false, true)}) {
        Releases client;
        useFake(client, [body](const QUrl &) { return Response{200, body}; });
        QSignalSpy checked(&client, &Releases::checked);
        client.check("1.2");
        QTRY_COMPARE(checked.size(), 1);
        QVERIFY(checked.first().first().value<Release>().version.isEmpty());
    }
}

void ReleasesTest::sizeLimits()
{
    constexpr int maxZip = 128 * 1024 * 1024;
    constexpr int maxMetadata = 2 * 1024 * 1024;
    for (int size : {0, 1, maxZip, maxZip + 1}) {
        auto candidate = validAsset();
        candidate["size"] = size;
        const auto body = releaseJson("v1.10.0", {candidate}).leftJustified(maxMetadata, ' ');
        Releases client;
        useFake(client, [body](const QUrl &) { return Response{200, body}; });
        QSignalSpy checked(&client, &Releases::checked);
        client.check("1.9");
        QTRY_COMPARE(checked.size(), 1);
        const auto result = checked.first().first().value<Release>();
        QCOMPARE(result.version, "1.10.0");
        const bool allowed = size == 1 || size == maxZip;
        QCOMPARE(result.download, allowed ? asset : QUrl());
        QCOMPARE(result.size, allowed ? size : 0);
    }
}

void ReleasesTest::manualFallback()
{
    for (auto field : {"digest", "name", "browser_download_url", "size", "state"}) {
        auto broken = validAsset();
        broken.insert(field, field == QByteArray("size") ? QJsonValue(129 * 1024 * 1024)
                                                         : QJsonValue("bad"));
        if (field == QByteArray("browser_download_url"))
            broken.insert(field, asset.toString().replace(repo, "other/DroidPulse"));
        Releases client;
        useFake(client, [broken](const QUrl &) { return Response{200, releaseJson("v1.10.0", {broken})}; });
        QSignalSpy checked(&client, &Releases::checked);
        client.check("1.9");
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
    client.check("1.9");
    QTRY_COMPARE(checked.size(), 1);
    auto result = checked.first().first().value<Release>();
    QCOMPARE(result.version, "2.0.0");
    QCOMPARE(result.page, QUrl("https://github.com/RinkyTokukuru/DroidPulse/releases/tag/2.0"));
    QVERIFY(result.download.isEmpty());
}

void ReleasesTest::rejectBadMetadata()
{
    for (auto body : {QByteArray("not JSON"), releaseJson().leftJustified(2 * 1024 * 1024 + 1, ' '),
                      releaseJson("../bad")}) {
        Releases client;
        useFake(client, [body](const QUrl &) { return Response{200, body}; });
        QSignalSpy failed(&client, &Releases::failed);
        client.check("1.0");
        QTRY_COMPARE(failed.size(), 1);
    }
}

void ReleasesTest::downloadAndNoOverwrite()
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

void ReleasesTest::rejectedDownloadsLeaveNoFiles()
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

void ReleasesTest::cancellation()
{
    Releases client;
    useFake(client, [](const QUrl &) { return Response{0, {}}; });
    QSignalSpy failed(&client, &Releases::failed);
    client.check("1.0");
    QTimer::singleShot(50, &client, &Releases::cancel);
    QTRY_COMPARE(failed.size(), 1);
    QVERIFY(failed.first().first().toString().contains("отменена"));
}
} // namespace Updates

QTEST_MAIN(Updates::ReleasesTest)
