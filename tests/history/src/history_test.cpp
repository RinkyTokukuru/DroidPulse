#include "history/inc/history_test.hpp"

#include "history/inc/database.hpp"
#include "history/inc/log_fixture.hpp"
#include "history/inc/repository.hpp"
#include "history/inc/session_environment.hpp"
#include "history/inc/session_store.hpp"
#include "profiles/inc/profile.hpp"

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

using HistoryFixtures::logAt;

void HistoryTest::queuedWritesSurviveShutdown()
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
    QSignalSpy errors(&store, &SessionStore::storageError);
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
    QVERIFY(args.at(4).toMap().isEmpty());
}

void HistoryTest::removeApkFromLibrary()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto path = tmp.filePath("сборка 'demo'%.apk");
    const auto missing = tmp.filePath("сборка 'demo'2.apk");
    const QVariantMap info{{"package", "demo"}, {"label", "Demo"}, {"version", "1"}};
    QFile apk(path);
    QVERIFY(apk.open(QIODevice::WriteOnly));
    QCOMPARE(apk.write("test APK"), 8);
    apk.close();

    QString id;
    {
        SessionStore store(tmp.path());
        QSignalSpy library(&store, &SessionStore::libraryReady);
        QSignalSpy errors(&store, &SessionStore::storageError);
        store.saveApk(path, info);
        store.saveApk(missing, info);
        id = store.startSession("demo", "Demo", "1", "device");
        store.addLogs(id, {logAt(42)});
        store.finishSession(id);
        store.removeApk(path);
        QTRY_COMPARE(library.size(), 3);
        QVERIFY(errors.isEmpty());
        QCOMPARE(library.at(1).first().toList().size(), 2);
        const auto remaining = library.last().first().toList();
        QCOMPARE(remaining.size(), 1);
        QCOMPARE(remaining.first().toMap().value("path").toString(), missing);
    }

    QVERIFY(apk.open(QIODevice::ReadOnly));
    QCOMPARE(apk.readAll(), QByteArray("test APK"));
    apk.close();
    SessionStore store(tmp.path());
    QSignalSpy library(&store, &SessionStore::libraryReady);
    QSignalSpy loaded(&store, &SessionStore::sessionReady);
    QSignalSpy errors(&store, &SessionStore::storageError);
    store.refreshLibrary();
    store.removeApk(missing);
    store.saveApk(path, info);
    store.loadSession(id);
    QTRY_COMPARE(loaded.size(), 1);
    QVERIFY(errors.isEmpty());
    QCOMPARE(library.size(), 3);
    const auto restored = library.first().first().toList();
    QCOMPARE(restored.size(), 1);
    QCOMPARE(restored.first().toMap().value("path").toString(), missing);
    QVERIFY(library.at(1).first().toList().isEmpty());
    const auto added = library.last().first().toList();
    QCOMPARE(added.size(), 1);
    QCOMPARE(added.first().toMap().value("path").toString(), path);
    QCOMPARE(loaded.first().at(0).toString(), id);
    QCOMPARE(loaded.first().at(1).toList(), QVariantList{logAt(42)});
}

void HistoryTest::storageErrorsAreSeparate()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    SessionStore store(tmp.path());
    QSignalSpy errors(&store, &SessionStore::storageError);
    QSignalSpy messages(&store, &SessionStore::message);
    store.loadSession("does-not-exist");
    QTRY_COMPARE(errors.size(), 1);
    QVERIFY(!errors.first().first().toString().isEmpty());
    QVERIFY(messages.isEmpty());
}

void HistoryTest::legacySessionMigration()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto path = tmp.filePath("history.sqlite");
    {
        const auto name = QUuid::createUuid().toString();
        const auto cleanup = qScopeGuard([&] { QSqlDatabase::removeDatabase(name); });
        auto legacy = QSqlDatabase::addDatabase("QSQLITE", name);
        legacy.setDatabaseName(path);
        QVERIFY(legacy.open());
        QSqlQuery q(legacy);
        QVERIFY(q.exec("CREATE TABLE sessions (id TEXT PRIMARY KEY, package TEXT, label TEXT, version TEXT,"
                       "device TEXT, start INTEGER, end INTEGER)"));
        QVERIFY(q.exec("INSERT INTO sessions VALUES('old','demo','Demo','1','phone',1,3)"));
        QVERIFY(q.exec("CREATE TABLE items (session TEXT NOT NULL REFERENCES sessions(id), "
                       "kind INTEGER NOT NULL, ts INTEGER NOT NULL, data BLOB NOT NULL)"));
        QVERIFY(q.exec(R"(INSERT INTO items VALUES('old',0,2,'{"text":"original"}'))"));
    }
    {
        History::Database snapshot(path, History::Database::Mode::ReadSnapshot);
        History::Repository reader(snapshot);
        QVERIFY(!reader.session("old").contains("environment"));
        QVERIFY(!snapshot.connection().record("sessions").contains("environment"));
    }
    {
        History::Database database(path);
        History::Repository repo(database);
        QVERIFY(database.connection().record("sessions").contains("environment"));
        const auto view = repo.loadSession("old");
        QVERIFY(view.environment.isEmpty());
        QCOMPARE(view.logs.size(), 1);
        QCOMPARE(view.logs.first().toMap().value("text").toString(), "original");
        repo.startSession("new", "demo", "Demo", "2", "emulator", 4, HistoryFixtures::environment());
    }
    History::Database reopened(path);
    History::Repository repo(reopened);
    QCOMPARE(repo.sessions().size(), 2);
    QCOMPARE(repo.loadSession("new").environment, HistoryFixtures::environment());
    QVERIFY(!repo.session("old").contains("environment"));
}

void HistoryTest::environmentRoundTrip()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QString id;
    auto expected = HistoryFixtures::environment();
    expected["profileId"] = "custom";
    expected["profileUuid"] = "4fe4d3ab-807b-4442-9dcf-2ecd0b14a088";
    expected["profileMatched"] = false;
    expected["imageId"] = "system-images;android-35;google_apis;x86_64";
    expected["profileSettings"] = QVariantMap{{"ramMiB", 2048}, {"cores", 2}, {"width", 720}, {"height", 1280},
        {"dpi", 320}, {"isolated", true}, {"logLevels", 2 | 16}, {"coldBoot", true}, {"options", QVariantMap{{"wifi", false},
            {"services", QVariantMap{{"com.google.android.gms", true}}}, {"apps", QVariantMap{{"org.lab.chat", true}}}}}};
    {
        SessionStore store(tmp.path());
        auto source = expected;
        source["apkPaths"] = QStringList{"C:/private/companion.apk"};
        source["apps"] = QVariantMap{{"org.lab.chat", R"(C:\private\companion.apk)"}};
        source["packages"] = QStringList{"org.lab.chat", "demo", "org.lab.mail"};
        source["disabled"] = QStringList{"org.lab.chat", "demo"};
        auto requested = source.value("profileSettings").toMap();
        requested["path"] = "C:/private/companion.apk";
        auto flags = requested.value("options").toMap();
        flags["apk"] = "C:/private/companion.apk";
        flags["apps"] = QVariantMap{{"org.lab.chat", true}, {"demo", false}, {"C:/private/companion.apk", true}};
        requested["options"] = flags;
        source["profileSettings"] = requested;
        id = store.startSession("demo", "Demo", "2", "emulator-5554", source);
        source["profile"] = "Другой профиль";
        source["profileSettings"] = QVariantMap{{"logLevels", 4}};
    }
    {
        History::Database db(tmp.filePath("history.sqlite"), History::Database::Mode::ReadSnapshot);
        QSqlQuery q(db.connection());
        QVERIFY(q.exec("SELECT environment FROM sessions"));
        QVERIFY(q.next());
        QCOMPARE(QJsonDocument::fromJson(q.value(0).toByteArray()), QJsonDocument::fromVariant(expected));
    }
    SessionStore store(tmp.path());
    QSignalSpy loaded(&store, &SessionStore::sessionReady);
    store.loadSession(id);
    QTRY_COMPARE(loaded.size(), 1);
    const auto restored = loaded.first().at(4).toMap();
    QCOMPARE(restored, expected);
    QCOMPARE(restored.value("packages").typeId(), int(QMetaType::QStringList));
    QCOMPARE(restored.value("disabled").typeId(), int(QMetaType::QStringList));
    QCOMPARE(restored.value("ramMiB").typeId(), int(QMetaType::Int));
    const auto text = History::describeEnvironment(restored);
    QVERIFY(text.contains("2048") && text.contains("3072") && text.contains("Debug, Error"));
    QVERIFY(text.contains("Google APIs · Android 15 · API 35 · x86_64"));
    QVERIFY(text.contains("Android API   34"));
    QCOMPARE(Lab::Profile::fromSession(restored).imageId, expected.value("imageId").toString());
    QVERIFY(text.contains(expected.value("profileUuid").toString()));
    QVERIFY(History::canRestoreEnvironment(restored));
}

void HistoryTest::androidImages()
{
    auto source = HistoryFixtures::environment();
    source["profileUuid"] = "integration";
    source.remove("api");
    const QVariantMap settings{{"isolated", true}, {"logLevels", 18}};
    source["profileSettings"] = settings;
    for (const auto &image : Lab::ImageCatalog::all()) {
        source["imageId"] = image.id;
        const auto snapshot = History::sessionEnvironment(source);
        QVERIFY(!snapshot.contains("api"));
        QCOMPARE(snapshot, source);
        QCOMPARE(History::sessionEnvironment(snapshot), snapshot);
        QVERIFY(History::canRestoreEnvironment(snapshot));
        const auto report = History::describeEnvironment(snapshot);
        QVERIFY(report.contains(image.label()));
        QVERIFY(!report.contains("Android API   "));
        const auto item = Lab::Profile::fromSession(snapshot);
        QCOMPARE(item.imageId, image.id);
        QVERIFY(item.isolated);

        auto legacy = source;
        legacy.remove("imageId");
        legacy["mode"] = image.tag == "default" ? "light" : "compatible";
        auto requested = settings;
        requested["apiLevel"] = image.apiLevel;
        legacy["profileSettings"] = requested;
        QCOMPARE(History::sessionEnvironment(legacy), snapshot);
        QCOMPARE(Lab::Profile::fromSession(legacy).imageId, image.id);
    }
    source.remove("imageId");
    source["mode"] = "compatible";
    source["profileSettings"] = QVariantMap{{"apiLevel", 36}};
    source["api"] = 0;
    QVERIFY(!History::sessionEnvironment(source).contains("api"));
    QCOMPARE(Lab::Profile::fromSession(source).image().apiLevel, 36);
    source["api"] = 33;
    const auto actual = History::sessionEnvironment(source);
    QCOMPARE(Lab::Profile::fromSession(actual).imageId, "system-images;android-36;google_apis;x86_64");
    QCOMPARE(actual.value("api").toInt(), 33);
    QCOMPARE(History::sessionEnvironment(actual), actual);
    QVERIFY(!actual.contains("mode") && !actual.contains("profileSettings"));
    source.remove("profileSettings");
    QCOMPARE(Lab::Profile::fromSession(History::sessionEnvironment(source)).image().apiLevel, 33);
    source["api"] = 0;
    QCOMPARE(Lab::Profile::fromSession(source).imageId, Lab::ImageCatalog::google34Id());
    source.remove("api");
    const auto old = History::sessionEnvironment(source);
    QVERIFY(!old.contains("api"));
    QVERIFY(!old.contains("profileSettings"));
    QCOMPARE(Lab::Profile::fromSession(old).imageId, Lab::ImageCatalog::google34Id());
    for (const auto &invalid : QVariantList{0, 32, 34.5, 37, true, "36"}) {
        source["profileSettings"] = QVariantMap{{"apiLevel", invalid}, {"isolated", "false"}};
        const auto malformed = History::sessionEnvironment(source);
        QVERIFY(!malformed.contains("profileSettings") && !History::canRestoreEnvironment(malformed));
        QCOMPARE(History::sessionEnvironment(malformed), malformed);
    }
    source["profileSettings"] = QVariantMap{{"apiLevel", 34}};
    source["imageId"] = Lab::ImageCatalog::aosp34Id();
    QVERIFY(!History::canRestoreEnvironment(History::sessionEnvironment(source)));
    source["imageId"] = "system-images;android-34;unknown;x86_64";
    QVERIFY(!History::canRestoreEnvironment(History::sessionEnvironment(source)));
    source.remove("mode");
    source.remove("profileSettings");
    const auto unknown = History::sessionEnvironment(source);
    QVERIFY(!History::canRestoreEnvironment(unknown));
    QVERIFY(!Lab::Profile::fromSession(unknown).image().valid());
    QCOMPARE(History::sessionEnvironment(unknown), unknown);
    QVERIFY(History::describeEnvironment(unknown).contains("org.lab.chat"));
}

void HistoryTest::environmentValidation()
{
    auto source = HistoryFixtures::environment();
    source["profileUuid"] = "integration";
    source["profileSettings"] = QVariantMap{{"ramMiB", 999999}, {"cores", true}, {"logLevel", 1.5},
                                           {"dpi", "320"}, {"coldBoot", "true"}, {"width", 720}};
    QCOMPARE(History::sessionEnvironment(source).value("profileSettings").toMap(), QVariantMap({{"width", 720}}));
    source["profileSettings"] = QVariantMap{{"logLevel", 3}};
    const auto legacy = History::sessionEnvironment(source);
    QCOMPARE(legacy.value("profileSettings").toMap(), QVariantMap({{"logLevels", 8 | 16 | 32}}));
    QVERIFY(History::describeEnvironment(legacy).contains("Warn, Error, Fatal"));
    QVERIFY(History::describeEnvironment(source).contains("Warn, Error, Fatal"));
    for (const QVariant &bad : QVariantList{0, -1, 64, 1.5, true, "3"}) {
        source["profileSettings"] = QVariantMap{{"logLevels", bad}};
        QVERIFY(!History::sessionEnvironment(source).contains("profileSettings"));
    }
    source["profileSettings"] = QVariantMap{{"logLevels", 1}};
    source["profileUuid"] = "other";
    QVERIFY(!History::sessionEnvironment(source).contains("profileSettings"));
    source["profileUuid"] = "integration";
    source["managed"] = false;
    const auto external = History::sessionEnvironment(source);
    QVERIFY(!external.contains("profileSettings"));
    QVERIFY(!external.contains("packages"));
    QVERIFY(!external.contains("disabled"));
    QVERIFY(!external.contains("services"));
    QVERIFY(!History::canRestoreEnvironment(external));

    source["managed"] = true;
    source["captured"] = false;
    const auto failed = History::sessionEnvironment(source);
    QVERIFY(!History::canRestoreEnvironment(failed));
    QVERIFY(!failed.contains("packages"));
    source["captured"] = "true";
    QVERIFY(!History::canRestoreEnvironment(History::sessionEnvironment(source)));
    source["captured"] = true;
    source["disabled"] = QStringList{"org.lab.missing"};
    QVERIFY(!History::canRestoreEnvironment(History::sessionEnvironment(source)));
    source["profileId"] = "unsupported";
    source["profile"] = "C:/private/companion.apk";
    source["packages"] = QStringList{"C:/private/companion.apk"};
    source["services"] = QVariantMap{{"org.lab.mail", "C:/private/companion.apk"}};
    const auto malformed = History::sessionEnvironment(source);
    QCOMPARE(malformed.value("profileId").toString(), "custom");
    QVERIFY(!QJsonDocument::fromVariant(malformed).toJson().contains("companion.apk"));
    QVERIFY(!History::canRestoreEnvironment(malformed));
    source["packages"] = QStringList{};
    source["disabled"] = QStringList{};
    source["services"] = QVariantMap{};
    QVERIFY(History::canRestoreEnvironment(History::sessionEnvironment(source)));
    source["avd"] = "..";
    QVERIFY(!History::canRestoreEnvironment(History::sessionEnvironment(source)));
}

void HistoryTest::readSnapshotIsIsolated()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto path = tmp.filePath("history.sqlite");
    const auto before = QSqlDatabase::connectionNames().size();
    {
        History::Database writer(path);
        History::Repository repo(writer);
        const QString id = "test";
        repo.startSession(id, "demo", "Demo", "1", "device", 1);
        repo.insertRecords(id, History::ItemKind::Log, {logAt(2)});
        {
            History::Database snapshot(path, History::Database::Mode::ReadSnapshot);
            History::Repository reader(snapshot);
            QCOMPARE(reader.loadSession(id).logs.size(), 1);
            repo.insertRecords(id, History::ItemKind::Log, {logAt(3)});
            QCOMPARE(reader.loadSession(id).logs.size(), 1);
            QCOMPARE(repo.loadSession(id).logs.size(), 2);
        }
        QCOMPARE(QSqlDatabase::connectionNames().size(), before + 1);
    }
    QCOMPARE(QSqlDatabase::connectionNames().size(), before);
}

QTEST_GUILESS_MAIN(HistoryTest)
