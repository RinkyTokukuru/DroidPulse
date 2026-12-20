#include "history.h"

#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace {
QByteArray readAll(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

QVariantMap logAt(qint64 timestamp)
{
    return {{"ts", timestamp}, {"level", "E"}, {"tag", "Example"}, {"pid", "1234"},
            {"app", true}, {"event", false}, {"issue", "Проблема сети"},
            {"text", "Ошибка <script>test</script> password=do-not-show"}};
}
} // namespace

class HistoryTest final : public QObject
{
    Q_OBJECT

private slots:
    void secrets()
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

    void queuedWritesSurviveShutdown()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QString id;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const QVariantMap m{{"ts", now}, {"cpu", 17.5}, {"ram", 22.0}, {"pids", QStringList{"1234"}}};
        {
            SessionStore store(tmp.path());
            const QString path = tmp.filePath("пример 'test'.apk");
            store.saveApk(path, {{"package", "demo"}, {"version", "1"}});
            store.saveApk(path, {{"package", "demo"}, {"version", "2"}});
            id = store.startSession("demo", "Пример", "2", "emulator-5554");
            store.addLogs(id, {logAt(now), logAt(now + 1)});
            store.addMetrics(id, m);
            store.addMark(id, now, "Тест", "shot.png", m);
            store.finishSession(id);
        }
        SessionStore store(tmp.path());
        QSignalSpy library(&store, &SessionStore::libraryReady);
        QSignalSpy sessions(&store, &SessionStore::sessionsReady);
        QSignalSpy loaded(&store, &SessionStore::sessionReady);
        QSignalSpy errors(&store, &SessionStore::message);
        store.refreshLibrary();
        store.refreshSessions();
        store.loadSession(id);
        QTRY_COMPARE(loaded.size(), 1);
        QVERIFY(errors.isEmpty());
        QCOMPARE(library.size(), 1);
        auto apps = library.first().first().toList();
        QCOMPARE(apps.size(), 1);
        QCOMPARE(apps.first().toMap().value("version").toString(), "2");
        QCOMPARE(sessions.size(), 1);
        auto session = sessions.first().first().toList().first().toMap();
        QCOMPARE(session.value("id").toString(), id);
        QVERIFY(session.value("end").toLongLong() >= session.value("start").toLongLong());
        const auto args = loaded.first();
        QCOMPARE(args.at(1).toList().size(), 2);
        QCOMPARE(args.at(1).toList().last().toMap(), logAt(now + 1));
        QCOMPARE(args.at(2).toList().first().toMap(), m);
        QCOMPARE(args.at(3).toList().first().toMap().value("note").toString(), "Тест");
    }

    void exportFormats()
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
        const auto id = store.startSession("demo", "Отчёт", "2", "emulator");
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
            if (ext == "json") {
                const auto doc = QJsonDocument::fromJson(payload).toVariant().toMap();
                QCOMPARE(doc.value("logs").toList().size(), 5);
                QCOMPARE(doc.value("metrics").toList().size(), 1);
                const auto marks = doc.value("marks").toList();
                QCOMPARE(marks.size(), 1);
                QCOMPARE(marks.first().toMap().value("context").toList().size(), 3);
            } else if (ext == "html") {
                QVERIFY(payload.contains("data:image/png;base64,"));
                QVERIFY(payload.contains("&lt;script&gt;"));
                QVERIFY(!payload.contains("<script>"));
                QVERIFY(!payload.contains("<img>"));
            } else if (ext == "zip") {
                QVERIFY(payload.startsWith("PK\x03\x04"));
                for (auto name : {"report.html", "session.json", "log.txt", "screenshots/mark-1.png"})
                    QVERIFY2(payload.contains(name), name);
            } else {
                QVERIFY(payload.contains("Проблема сети"));
            }
        }
    }

    void largeSessionRetainsFullJournal()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        SessionStore store(tmp.path());
        QSignalSpy loaded(&store, &SessionStore::sessionReady);
        QSignalSpy messages(&store, &SessionStore::message);
        const auto id = store.startSession("demo", "Large", "1", "emulator");
        store.addLogs(id, {QVariantMap{{"ts", 1}, {"text", "oldest-marker"}}});
        const QVariantList batch(500, QVariantMap{{"ts", 2}, {"text", "batch-marker"}});
        for (int i = 0; i < 100; ++i)
            store.addLogs(id, batch);
        store.finishSession(id);
        store.loadSession(id);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 20000);
        const auto visible = loaded.first().at(1).toList();
        QCOMPARE(visible.size(), 50000);
        QCOMPARE(visible.first().toMap().value("text").toString(), "batch-marker");
        messages.clear();
        const auto file = tmp.filePath("all.txt");
        store.exportSession(id, file);
        QTRY_COMPARE_WITH_TIMEOUT(messages.size(), 1, 20000);
        QVERIFY2(!messages.first().at(1).toBool(), qPrintable(messages.first().first().toString()));
        const auto exported = readAll(file);
        QVERIFY(exported.contains("oldest-marker"));
        QCOMPARE(exported.count("batch-marker"), 50000);
    }

    void invalidSessionKeepsExistingExport()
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
};
QTEST_GUILESS_MAIN(HistoryTest)
#include "history_test.moc"
