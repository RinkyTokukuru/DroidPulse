#include "history/inc/report_exporter_test.hpp"

#include "core/inc/localization.hpp"
#include "core/inc/redaction.hpp"
#include "diagnostics/inc/analyzer.hpp"
#include "diagnostics/inc/log_model.hpp"
#include "history/inc/database.hpp"
#include "history/inc/log_fixture.hpp"
#include "history/inc/repository.hpp"
#include "history/inc/session_environment.hpp"
#include "history/inc/session_store.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

using HistoryFixtures::logAt;

namespace {
QByteArray readAll(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

QString unpackReport(const QString &file, const QString &folder)
{
    QProcess unpack;
    unpack.setWorkingDirectory(folder);
    // Пути с кириллицей открывает Qt независимо от кодировки аргументов tar.exe.
    unpack.setStandardInputFile(file);
    const auto tar = QDir(qEnvironmentVariable("SystemRoot", "C:/Windows")).filePath("System32/tar.exe");
    unpack.start(tar, {"-xf", "-"});
    if (!unpack.waitForFinished(15000))
        return QStringLiteral("tar.exe: %1").arg(unpack.errorString());
    if (unpack.exitStatus() != QProcess::NormalExit || unpack.exitCode() != 0)
        return QStringLiteral("tar.exe (exit %1): %2")
            .arg(unpack.exitCode()).arg(QString::fromLocal8Bit(unpack.readAllStandardError()));
    return {};
}
} // namespace

void ReportExporterTest::secrets()
{
    const QStringList tokens{
        "Password=do-not-show", R"({"access_token":"do-not-show"})",
        "X-Api-Key: do-not-show", "Authorization: Bearer do-not-show",
        "https://demo:do-not-show@example.com", "?token=do-not-show&next=1",
        "пароль: 'do-not-show value'", "Cookie: a=123; b=do-not-show",
        "Bearer do-not-show"
    };
    for (auto value : tokens)
        QVERIFY2(!maskSecrets(value).contains("do-not-show"), qPrintable(value));
    QCOMPARE(maskSecrets("обычная запись"), QStringLiteral("обычная запись"));
}

void ReportExporterTest::exportFormats()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto png = tmp.filePath("скриншот.png");
    QFile image(png);
    QVERIFY(image.open(QIODevice::WriteOnly));
    image.write(QByteArray::fromBase64("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVQIW2P4////fwAJ+wP+6BnqGAAAAABJRU5ErkJggg=="));
    image.close();
    SessionStore store(tmp.path());
    QSignalSpy done(&store, &SessionStore::message);
    auto environment = HistoryFixtures::environment();
    environment["profile"] = "Интеграция <QA> token=do-not-show";
    environment["profileUuid"] = "integration";
    environment["imageId"] = "system-images;android-35;google_apis;x86_64";
    environment["profileSettings"] = QVariantMap{{"isolated", false}, {"logLevels", 18}};
    environment["apkPaths"] = QStringList{"C:/private/companion.apk"};
    const auto id = store.startSession("demo", "Отчёт", "2", "emulator", environment);
    environment.remove("apkPaths");
    environment["profile"] = "Интеграция <QA> token=***";
    const auto expected = QJsonDocument::fromVariant(environment).toVariant().toMap();
    const auto now = QDateTime::currentMSecsSinceEpoch();
    store.addLogs(id, {logAt(now - 30001), logAt(now - 30000), logAt(now)});
    store.addMark(id, now, "<img> token=do-not-show", png, {});
    store.addMetrics(id, {{"ts", now}, {"ram", 43.5}});
    store.addLogs(id, {logAt(now + 10000), logAt(now + 10001)});
    store.finishSession(id);
    for (const auto &ext : QStringList{"json", "txt", "html", "zip"}) {
        const QString file = tmp.filePath("тест отчёт." + ext);
        store.exportSession(id, file);
        QTRY_VERIFY_WITH_TIMEOUT(!done.isEmpty(), 15000);
        auto result = done.takeFirst();
        QVERIFY2(!result.at(1).toBool(), qPrintable(result.at(0).toString()));
        const auto payload = readAll(file);
        QVERIFY(!payload.isEmpty());
        QVERIFY(!payload.contains("do-not-show"));
        QVERIFY(!payload.contains("companion.apk"));
        if (ext == "json") {
            const auto doc = QJsonDocument::fromJson(payload).toVariant().toMap();
            QCOMPARE(doc.value("session").toMap().value("environment").toMap(), expected);
            QCOMPARE(doc.value("logs").toList().size(), 5);
            QCOMPARE(doc.value("metrics").toList().size(), 1);
            const auto marks = doc.value("marks").toList();
            QCOMPARE(marks.size(), 1);
            const auto context = marks.first().toMap().value("context").toList();
            QCOMPARE(context.size(), 3);
            QCOMPARE(context.first().toMap().value("ts").toLongLong(), now - 30000);
            QCOMPARE(context.last().toMap().value("ts").toLongLong(), now + 10000);
        } else if (ext == "html") {
            const auto css = readAll(":/templates/report.css");
            QVERIFY(!css.isEmpty());
            QVERIFY(payload.contains("<html lang=\"ru\">"));
            QVERIFY(payload.contains("<style>" + css + "</style>"));
            QVERIFY(payload.contains("<body><h2>DroidPulse"));
            QVERIFY(payload.trimmed().endsWith("</html>"));
            QVERIFY(!payload.contains("{{content}}"));
            QVERIFY(!payload.contains("{{style}}"));
            QVERIFY(payload.contains("data:image/png;base64,"));
            QVERIFY(payload.contains("<h2>Среда при запуске</h2>"));
            QVERIFY(payload.contains("Интеграция &lt;QA&gt; token=***"));
            QVERIFY(payload.contains("org.lab.chat"));
            QVERIFY(payload.contains("Google APIs · Android 15 · API 35 · x86_64"));
            QVERIFY(!payload.contains("<QA>"));
            QVERIFY(payload.contains("&lt;script&gt;"));
            QVERIFY(!payload.contains("<script>"));
            QVERIFY(!payload.contains("<img>"));
        } else if (ext == "zip") {
            QVERIFY(payload.startsWith("PK\x03\x04"));
            for (auto name : {"report.html", "session.json", "log.txt", "screenshots/mark-1.png"})
                QVERIFY2(payload.contains(name), name);
            const auto error = unpackReport(file, tmp.path());
            QVERIFY2(error.isEmpty(), qPrintable(error));
            for (auto name : {"report.html", "session.json", "log.txt"}) {
                const auto part = readAll(tmp.filePath(name));
                QVERIFY2(part.contains("org.lab.chat"), name);
                QVERIFY2(!part.contains("companion.apk"), name);
                QVERIFY2(!part.contains("do-not-show"), name);
            }
            const auto doc = QJsonDocument::fromJson(readAll(tmp.filePath("session.json"))).toVariant().toMap();
            QCOMPARE(doc.value("session").toMap().value("environment").toMap(), expected);
        } else {
            QVERIFY(payload.contains("Проблема сети"));
            QVERIFY(payload.contains("Среда при запуске"));
            QVERIFY(payload.contains("Интеграция <QA> token=***"));
            QVERIFY(payload.contains("org.lab.chat   ·   отключено"));
            QVERIFY(payload.contains("Google APIs · Android 15 · API 35 · x86_64"));
            QVERIFY(payload.contains("Android API   34"));
            QVERIFY(payload.contains("Образ Android   Google APIs"));
            QVERIFY(payload.contains("com.google.android.gms   отключён"));
            QVERIFY(payload.contains("3072 МиБ"));
            QVERIFY(payload.contains("Wi-Fi   вкл."));
            QVERIFY(payload.contains("Геолокация   выкл."));
        }
    }
}

void ReportExporterTest::legacyImages()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto path = tmp.filePath("history.sqlite");
    QMap<QString, QByteArray> snapshots;
    {
        History::Database db(path);
        History::Repository repo(db);
        for (const auto &id : QStringList{"legacy", "unknown"}) {
            auto source = HistoryFixtures::environment();
            if (id == "legacy") {
                source.remove("imageId");
                source["mode"] = "light";
                source["profileUuid"] = "integration";
                source["profileSettings"] = QVariantMap{{"apiLevel", 35}, {"logLevels", 18}};
            } else {
                source["imageId"] = "system-images;android-34;unknown;x86_64";
            }
            snapshots[id] = QJsonDocument::fromVariant(source).toJson();
            repo.startSession(id, "demo", "Demo", "2", "emulator", 1);
            repo.insertRecords(id, History::ItemKind::Log, {logAt(2)});
            repo.finishSession(id, 3);
            QSqlQuery q(db.connection());
            QVERIFY(q.prepare("UPDATE sessions SET environment = ? WHERE id = ?"));
            q.addBindValue(snapshots.value(id));
            q.addBindValue(id);
            QVERIFY(q.exec());
        }
    }
    SessionStore store(tmp.path());
    QSignalSpy done(&store, &SessionStore::message);
    for (const auto &[id, original] : snapshots.asKeyValueRange()) {
        const auto report = tmp.filePath(id + ".json");
        store.exportSession(id, report);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 15000);
        QVERIFY(!done.takeFirst().at(1).toBool());
        const auto doc = QJsonDocument::fromJson(readAll(report)).toVariant().toMap();
        QCOMPARE(doc.value("logs").toList().size(), 1);
        const auto environment = doc.value("session").toMap().value("environment").toMap();
        QCOMPARE(environment.value("api").toInt(), 34);
        QCOMPARE(History::canRestoreEnvironment(environment), id == "legacy");
        if (id == "legacy") {
            QCOMPARE(environment.value("imageId").toString(), "system-images;android-35;default;x86_64");
            QVERIFY(!environment.contains("mode") && !environment.value("profileSettings").toMap().contains("apiLevel"));
        } else {
            QVERIFY(!environment.contains("imageId"));
        }
        History::Database db(path, History::Database::Mode::ReadSnapshot);
        QSqlQuery q(db.connection());
        QVERIFY(q.prepare("SELECT environment FROM sessions WHERE id = ?"));
        q.addBindValue(id);
        QVERIFY(q.exec() && q.next());
        QCOMPARE(q.value(0).toByteArray(), original);
    }
}

void ReportExporterTest::largeSessionRetainsFullJournal()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    SessionStore store(tmp.path());
    QSignalSpy loaded(&store, &SessionStore::sessionReady);
    QSignalSpy messages(&store, &SessionStore::message);
    const auto id = store.startSession("demo", "Large", "1", "emulator");
    store.addLogs(id, {QVariantMap{{"ts", 1}, {"text", "oldest-marker"}}});
    constexpr int capacity = Diagnostics::LogModel::capacity;
    const QVariantMap line{{"ts", 50000}, {"text", "batch-marker"}};
    store.addLogs(id, QVariantList(capacity - 1, line));
    store.loadSession(id);
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 20000);
    QVERIFY(messages.isEmpty());
    loaded.clear();
    store.addLogs(id, {line});
    store.loadSession(id);
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 20000);
    QCOMPARE(messages.size(), 1);
    QVERIFY(messages.first().first().toString().contains(QLocale(Lab::languageCode()).toString(capacity)));
    QVERIFY(!loaded.first().at(5).toBool());
    QCOMPARE(loaded.first().at(1).toList().first().toMap().value("text").toString(), "oldest-marker");
    loaded.clear();
    messages.clear();
    store.addMark(id, 1, "Early", {}, {});
    store.addLogs(id, QVariantList(50000 - capacity, line));
    store.finishSession(id);
    store.loadSession(id);
    QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 20000);
    QVERIFY(loaded.first().at(5).toBool());
    QCOMPARE(messages.size(), 1);
    QVERIFY(messages.first().first().toString().contains(QLocale(Lab::languageCode()).toString(capacity)));
    const auto visible = loaded.first().at(1).toList();
    QCOMPARE(visible.size(), 50000);
    QCOMPARE(visible.first().toMap().value("text").toString(), "batch-marker");
    messages.clear();
    const auto file = tmp.filePath("all.txt");
    store.exportSession(id, file);
    QTRY_COMPARE_WITH_TIMEOUT(messages.size(), 1, 20000);
    QVERIFY2(!messages.first().at(1).toBool(), qPrintable(messages.first().first().toString()));
    const auto exported = readAll(file);
    QCOMPARE(exported.count("oldest-marker"), 2); // Контекст ранней отметки и полный журнал.
    QVERIFY(!exported.contains("Среда при запуске"));
    QCOMPARE(exported.count("batch-marker"), 50000);
}

void ReportExporterTest::invalidSessionKeepsExistingExport()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString path = tmp.filePath("previous.json");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("previous");
    file.close();
    SessionStore store(tmp.path());
    QSignalSpy done(&store, &SessionStore::message);
    store.exportSession("not-found", path);
    QTRY_COMPARE(done.size(), 1);
    QVERIFY(done.first().at(1).toBool());
    QCOMPARE(readAll(path), QByteArray("previous"));
}

void ReportExporterTest::localizedReportsPreserveRawData()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto previousRoot = qgetenv("APKLAB_DATA");
    QVERIFY(qputenv("APKLAB_DATA", tmp.path().toLocal8Bit()));
    const auto restore = qScopeGuard([&] {
        Lab::setLanguage("ru");
        if (previousRoot.isNull()) qunsetenv("APKLAB_DATA");
        else qputenv("APKLAB_DATA", previousRoot);
    });
    QVERIFY(Lab::setLanguage("ru"));

    Diagnostics::Analyzer analyzer;
    analyzer.reset("dev.demo");
    analyzer.setPids({"1234"});
    const QString text = "java.lang.SecurityException: Доступ <закрыт>";
    const auto line = "12-20 12:34:56.123 1234 1234 E AndroidRuntime: " + text;
    analyzer.appendLine(line);
    const auto batch = analyzer.takeBatch();
    QCOMPARE(batch.alerts(), QStringList{"Отказ в доступе"});
    const auto entry = batch.entries.first();
    const auto record = entry.toMap();
    QCOMPARE(record.value("issueId").toString(), "permission-denied");
    auto legacy = record;
    legacy.remove("issueId");
    auto custom = legacy;
    custom["issue"] = "Диагноз из журнала";
    QString id;
    {
        SessionStore store(tmp.path());
        id = store.startSession("dev.demo", "Моё приложение", "1", "device", HistoryFixtures::environment());
        store.addLogs(id, {record, legacy, custom});
        store.addMark(id, entry.ts, "Отказ в доступе", {}, {});
        store.finishSession(id);
    }

    QVERIFY(Lab::setLanguage("en"));
    QCOMPARE(Lab::languageCode(), "en");
    QCOMPARE(batch.alerts(), QStringList{"Access denied"});
    auto profile = HistoryFixtures::environment();
    profile["profile"] = "Интеграционный";
    QVERIFY(History::describeEnvironment(profile).contains("Profile   Integration"));
    profile["profileId"] = "custom";
    QVERIFY(History::describeEnvironment(profile).contains("Profile   Интеграционный"));
    const auto english = Diagnostics::LogEntry::fromMap(record);
    QCOMPARE(english.issue, "Access denied");
    QCOMPARE(english.text, text);
    const auto oldEntry = Diagnostics::LogEntry::fromMap(legacy);
    QCOMPARE(oldEntry.issue, english.issue);
    QCOMPARE(Diagnostics::LogEntry::fromMap(custom).issue, "Диагноз из журнала");
    QVERIFY(Diagnostics::Analyzer::details({english}, 0).contains("Check the app"));
    analyzer.appendLine(line);
    QVERIFY(analyzer.takeBatch().alerts().isEmpty());

    SessionStore store(tmp.path());
    QSignalSpy done(&store, &SessionStore::message);
    const auto file = tmp.filePath("report.zip");
    store.exportSession(id, file);
    // Меняем язык до окончания экспорта. Все три файла должны остаться английскими.
    QVERIFY(Lab::setLanguage("ru"));
    QCOMPARE(english.adviceTitle(), "Отказ в доступе");
    QCOMPARE(oldEntry.adviceTitle(), "Отказ в доступе");
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 15000);
    QVERIFY2(!done.first().at(1).toBool(), qPrintable(done.first().first().toString()));
    QVERIFY(done.first().first().toString().startsWith("Отчёт сохранён"));
    const auto error = unpackReport(file, tmp.path());
    QVERIFY2(error.isEmpty(), qPrintable(error));
    const auto html = readAll(tmp.filePath("report.html"));
    QVERIFY(html.contains("<html lang=\"en\">"));
    QVERIFY(html.contains("Доступ &lt;закрыт&gt;"));
    const auto txt = readAll(tmp.filePath("log.txt"));
    QVERIFY(txt.contains(text.toUtf8()));
    for (const auto &part : {html, txt}) {
        QVERIFY(part.contains("Environment at launch"));
        QVERIFY(part.contains("Google APIs · Android 14 · API 34 · x86_64"));
        QVERIFY(!part.contains("Compatible"));
        QVERIFY(part.contains("Bookmark 1"));
        QVERIFY(part.contains("Log from 30 seconds before to 10 seconds after the bookmark"));
        QVERIFY(part.contains("Session log"));
        QVERIFY(part.contains("Access denied"));
        QVERIFY(part.contains("Интеграция"));
        QVERIFY(part.contains("Моё приложение"));
        QVERIFY(part.contains("Диагноз из журнала"));
    }
    const auto doc = QJsonDocument::fromJson(readAll(tmp.filePath("session.json"))).toVariant().toMap();
    const auto rows = doc.value("logs").toList();
    QCOMPARE(rows.size(), 3);
    QCOMPARE(rows.at(0).toMap().value("issueId").toString(), "permission-denied");
    QCOMPARE(rows.at(0).toMap().value("text").toString(), text);
    QCOMPARE(rows.at(1).toMap().value("issue").toString(), english.issue);
    QCOMPARE(rows.at(2).toMap().value("issue").toString(), "Диагноз из журнала");
    const auto marks = doc.value("marks").toList();
    QCOMPARE(marks.size(), 1);
    QCOMPARE(marks.first().toMap().value("note").toString(), "Отказ в доступе");

    const auto second = tmp.filePath("report-ru.html");
    store.exportSession(id, second);
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 15000);
    QVERIFY2(!done.last().at(1).toBool(), qPrintable(done.last().first().toString()));
    const auto russian = readAll(second);
    QVERIFY(russian.contains("<html lang=\"ru\">"));
    QVERIFY(russian.contains("Журнал сеанса"));
    QVERIFY(russian.contains("Журнал за 30 с до и 10 с после отметки"));
    QVERIFY(!russian.contains("Access denied"));

    QSignalSpy loaded(&store, &SessionStore::sessionReady);
    store.loadSession(id);
    QTRY_COMPARE(loaded.size(), 1);
    const auto saved = loaded.first().at(1).toList();
    QCOMPARE(saved.size(), 3);
    QCOMPARE(saved.first().toMap().value("issue").toString(), "Отказ в доступе");
    QVERIFY(!saved.at(1).toMap().contains("issueId"));
}

QTEST_GUILESS_MAIN(ReportExporterTest)
