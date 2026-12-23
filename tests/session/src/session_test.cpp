#include "session/inc/session_test.hpp"
#include "session/inc/session_controller.hpp"
#include "android/inc/adb.hpp"
#include "android/inc/android.hpp"
#include "android/inc/environment.hpp"
#include "android/inc/fake_sdk.hpp"
#include "diagnostics/inc/diagnostics_stream.hpp"
#include "history/inc/session_store.hpp"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>

namespace {
using State = SessionController::State;

struct Fixture {
    QTemporaryDir sdk;
    AndroidController android;
    SessionStore store{sdk.path()};
    SessionController session{android, store};
    SessionController::Request request;

    bool flag(const QString &name) const
    {
        return QFile(sdk.filePath(name)).open(QIODevice::WriteOnly);
    }

    bool prepare()
    {
        request.apk = {{"package", "dev.lab"}, {"label", "Demo"}, {"version", "1"}};
        request.installPath = sdk.filePath("sample.apk");
        request.serial = "emulator-1234";
        request.api = 34;
        if (!sdk.isValid() || !QDir(sdk.path()).mkdir("platform-tools") ||
            !QFile::copy(QCoreApplication::applicationFilePath(), sdk.filePath("platform-tools/adb.exe")) ||
            !QFile(request.installPath).open(QIODevice::WriteOnly)) return false;
        android.configure(sdk.path(), {}, {});
        android.selectDevice(request.serial);
        return true;
    }
};

QStringList texts(const QVariantList &records)
{
    QStringList result;
    for (const auto &row : records) result.append(row.toMap().value("text").toString());
    return result;
}

QStringList pids(const QVariantList &samples)
{
    QStringList result;
    for (const auto &row : samples) result.append(row.toMap().value("pids").toStringList());
    return result;
}
}

void SessionTest::recordingWithoutWidgets()
{
    QList<State> states;
    Fixture f;
    QVERIFY(f.prepare());
    connect(&f.session, &SessionController::stateChanged, this, [&](State state) { states.append(state); });
    QSignalSpy saved(&f.store, &SessionStore::sessionReady);
    QSignalSpy lines(&f.android, &AndroidController::logLine);
    auto *stream = f.android.diagnostics();
    stream->addEvent("before");
    f.session.start(f.request);
    const auto id = f.session.id();
    QVERIFY(!id.isEmpty());
    f.session.start(f.request);
    QCOMPARE(f.session.id(), id);
    QTRY_COMPARE(f.session.state(), State::Recording);
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("launched")));
    QTRY_VERIFY(!lines.isEmpty());
    QTRY_COMPARE(f.session.latestMetrics().value("ram").toDouble(), 2.);
    const auto sample = f.session.latestMetrics();
    stream->addEvent("before export");
    f.session.flush();
    f.store.loadSession(id);
    QTRY_COMPARE(saved.size(), 1);
    QVERIFY(texts(saved.first().at(1).toList()).contains("before export"));

    stream->addEvent("last event");
    f.session.finish();
    f.session.finish();
    QVERIFY(f.session.id().isEmpty());
    QVERIFY(f.session.latestMetrics().isEmpty());
    QCOMPARE(states, QList<State>({State::Preparing, State::StartingMonitor, State::Installing,
                                   State::Recording, State::Finishing, State::Idle}));
    stream->addEvent("after");
    stream->flush();
    f.store.loadSession(id);
    QTRY_COMPARE(saved.size(), 2);
    const auto logs = texts(saved.last().at(1).toList());
    QVERIFY(!logs.contains("before") && !logs.contains("after"));
    QVERIFY(logs.contains("hello"));
    QCOMPARE(logs.count("APK успешно установлен."), 1);
    QCOMPARE(logs.count("before export"), 1);
    QCOMPARE(logs.count("last event"), 1);
    QCOMPARE(logs.count("Сеанс завершён"), 1);
    QCOMPARE(logs.last(), QString("Сеанс завершён"));
    const auto samples = saved.last().at(2).toList();
    QVERIFY(std::any_of(samples.cbegin(), samples.cend(), [&](const QVariant &row) {
        return row.toMap().value("ts").toLongLong() == sample.value("ts").toLongLong()
            && row.toMap().value("ram").toDouble() == 2.;
    }));
    QCOMPARE(saved.last().at(4).toMap().value("api").toInt(), 34);
}

void SessionTest::recordedVersion_data()
{
    QTest::addColumn<bool>("install");
    QTest::addColumn<bool>("unavailable");
    QTest::addColumn<QString>("expected");
    QTest::newRow("installation") << true << false << QString("1");
    QTest::newRow("installed package") << false << false << QString("3.2 beta");
    QTest::newRow("ADB failure") << false << true << QString();
}

void SessionTest::recordedVersion()
{
    QFETCH(bool, install);
    QFETCH(bool, unavailable);
    QFETCH(QString, expected);
    Fixture f;
    QVERIFY(f.prepare());
    if (!install) f.request.installPath.clear();
    if (unavailable) QVERIFY(QFile(f.sdk.filePath("version-error")).open(QIODevice::WriteOnly));
    QSignalSpy sessions(&f.store, &SessionStore::sessionsReady);
    QSignalSpy exported(&f.store, &SessionStore::message);
    f.session.start(f.request);
    if (!install) {
        QCOMPARE(f.session.state(), State::Preparing);
        QVERIFY(f.session.id().isEmpty());
    }
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("launched")));
    QCOMPARE(f.session.state(), State::Recording);
    QCOMPARE(QFile::exists(f.sdk.filePath("version-1")), !install);
    const auto id = f.session.id();
    f.session.finish();
    QTRY_COMPARE(sessions.size(), 2);
    const auto row = sessions.last().first().toList().first().toMap();
    QCOMPARE(row.value("version").toString(), expected);
    QCOMPARE(row.value("device").toString(), f.request.serial);
    QFile file(f.sdk.filePath("version.json"));
    f.store.exportSession(id, file.fileName());
    QTRY_COMPARE(exported.size(), 1);
    QVERIFY2(!exported.first().at(1).toBool(), qPrintable(exported.first().first().toString()));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto data = QJsonDocument::fromJson(file.readAll()).toVariant().toMap().value("session").toMap();
    QCOMPARE(data.value("id").toString(), id);
    QCOMPARE(data.value("version").toString(), expected);
}

void SessionTest::cancelVersion()
{
    Fixture f;
    QVERIFY(f.prepare());
    f.request.installPath.clear();
    QVERIFY(QFile(f.sdk.filePath("hold-version")).open(QIODevice::WriteOnly));
    QSignalSpy replies(&f.android, &AndroidController::installedVersionReady);
    QSignalSpy sessions(&f.store, &SessionStore::sessionsReady);
    f.session.start(f.request);
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("version-1")));
    f.session.finish();
    QVERIFY(f.session.idle());
    f.session.start(f.request);
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("version-2")));
    QVERIFY(QFile(f.sdk.filePath("release-version-1")).open(QIODevice::WriteOnly));
    QTRY_COMPARE(replies.size(), 1);
    QCOMPARE(replies.first().at(1).toString(), "obsolete");
    QCOMPARE(f.session.state(), State::Preparing);
    QVERIFY(f.session.id().isEmpty());
    QVERIFY(QFile(f.sdk.filePath("release-version-2")).open(QIODevice::WriteOnly));
    QTRY_COMPARE(f.session.state(), State::Recording);
    QTRY_COMPARE(sessions.size(), 1);
    QCOMPARE(sessions.first().first().toList().first().toMap().value("version").toString(), "3.2 beta");
    f.session.finish();

    f.session.start(f.request);
    QCOMPARE(f.session.state(), State::Preparing);
    f.android.selectDevice("other");
    QVERIFY(f.session.idle());
    f.android.selectDevice(f.request.serial);
    f.store.refreshSessions();
    QTRY_COMPARE(sessions.size(), 3);
    QCOMPARE(sessions.last().first().toList().size(), 1);
}

void SessionTest::rejectUnconfirmedIsolation()
{
    Fixture f;
    QVERIFY(f.prepare());
    f.request.configuredAvd = "Demo";
    f.request.isolated = true;
    QSignalSpy messages(&f.session, &SessionController::message);
    for (const auto *name : {"", "Other", "Demo"}) {
        f.request.avd = name;
        f.session.start(f.request);
        QVERIFY(f.session.idle());
        QVERIFY(!f.android.environment()->busy());
    }
    f.request.serial = "phone";
    f.android.selectDevice(f.request.serial);
    f.request.installPath.clear();
    f.session.start(f.request);
    QVERIFY(f.session.idle());
    QCOMPARE(messages.size(), 4);
    for (const auto &message : messages) QVERIFY(message.last().toBool());
}

void SessionTest::startupError_data()
{
    QTest::addColumn<QString>("problem");
    QTest::addColumn<QString>("reason");
    QTest::newRow("invalid package") << QString("package") << QString("Имя пакета Android");
    QTest::newRow("logcat failed") << QString("logcat") << QString("Не удалось запустить Logcat");
    QTest::newRow("incomplete boot id") << QString("timeout") << QString("Не удалось запустить Logcat");
    QTest::newRow("install failed") << QString("install") << QString("Файл APK не найден");
}

void SessionTest::startupError()
{
    QFETCH(QString, problem);
    QFETCH(QString, reason);
    Fixture f;
    QVERIFY(f.prepare());
    if (problem == "package") f.request.apk["package"] = "bad package";
    if (problem == "logcat") f.android.diagnostics()->configure(f.sdk.filePath("missing.exe"));
    if (problem == "timeout") QVERIFY(f.flag("split-token"));
    if (problem == "install") f.request.installPath = f.sdk.filePath("missing.apk");
    QSignalSpy installed(&f.android, &AndroidController::installed);
    QSignalSpy sessions(&f.store, &SessionStore::sessionsReady);
    QSignalSpy saved(&f.store, &SessionStore::sessionReady);
    f.session.start(f.request);
    if (problem == "package") QVERIFY(f.session.idle());
    QTRY_VERIFY_WITH_TIMEOUT(f.session.idle(), 10000);
    QCOMPARE(installed.size(), problem == "install" ? 1 : 0);
    QTRY_VERIFY(sessions.size() >= 2);
    const auto item = sessions.last().first().toList().value(0).toMap();
    QVERIFY(item.value("end").toLongLong() > 0);
    f.store.loadSession(item.value("id").toString());
    QTRY_COMPARE(saved.size(), 1);
    const auto logs = texts(saved.first().at(1).toList());
    QCOMPARE(logs.join(' ').count(reason), 1);
    QCOMPARE(logs.last(), QString("Сеанс завершён"));
    QVERIFY(!QFile::exists(f.sdk.filePath("resolved")));
}

void SessionTest::cancelInspection()
{
    Fixture f;
    QVERIFY(f.prepare());
    f.request.avd = f.request.configuredAvd = "Demo";
    QSignalSpy opened(&f.session, &SessionController::recordingStarted);
    QSignalSpy sessions(&f.store, &SessionStore::sessionsReady);
    QSignalSpy messages(&f.session, &SessionController::message);
    f.request.configuredApi = 36;
    f.session.start(f.request);
    QVERIFY(f.session.idle() && !f.android.environment()->busy() && opened.isEmpty());
    QVERIFY(!messages.isEmpty() && messages.last().last().toBool());
    QVERIFY(messages.last().first().toString().contains("36"));
    QVERIFY(messages.last().first().toString().contains("34"));
    f.request.configuredApi = 34;
    f.session.start(f.request);
    QCOMPARE(f.session.state(), State::Preparing);
    QVERIFY(f.android.environment()->busy());
    f.android.selectDevice("other");
    f.android.selectDevice(f.request.serial);
    QVERIFY(f.session.idle());
    QTRY_VERIFY(!f.android.environment()->busy());
    f.store.refreshSessions();
    QTRY_COMPARE(sessions.size(), 1);
    QVERIFY(sessions.first().first().toList().isEmpty());
    QVERIFY(opened.isEmpty());
}

void SessionTest::switchDuringStartup()
{
    Fixture f;
    QVERIFY(f.prepare());
    QSignalSpy installed(&f.android, &AndroidController::installed);
    QSignalSpy saved(&f.store, &SessionStore::sessionReady);
    f.session.start(f.request);
    const auto first = f.session.id();
    QCOMPARE(f.session.state(), State::StartingMonitor);
    f.android.selectDevice("other");
    QVERIFY(f.session.idle());
    f.android.selectDevice(f.request.serial);
    f.request.installPath.clear();
    f.session.start(f.request);
    QVERIFY(!first.isEmpty() && first != f.session.id());
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("launched")));
    QCOMPARE(f.session.state(), State::Recording);
    QVERIFY(installed.isEmpty());
    f.android.diagnostics()->addEvent("second only");
    f.session.finish();
    f.store.loadSession(first);
    QTRY_COMPARE(saved.size(), 1);
    const auto logs = texts(saved.first().at(1).toList());
    QVERIFY(!logs.contains("second only"));
    QCOMPARE(logs.count("Сеанс завершён"), 1);
}

void SessionTest::lateInstall()
{
    Fixture f;
    QVERIFY(f.prepare());
    QVERIFY(QFile(f.sdk.filePath("hold-first")).open(QIODevice::WriteOnly));
    f.session.start(f.request);
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("installing")));
    QCOMPARE(f.session.state(), State::Installing);
    f.session.finish();
    f.session.start(f.request);
    const auto second = f.session.id();
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("launched")));
    QVERIFY(QFile(f.sdk.filePath("release")).open(QIODevice::WriteOnly));
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("replied")));
    QSignalSpy shots(&f.android, &AndroidController::screenshotReady);
    f.android.screenshot(f.sdk.filePath("mark.png"));
    QTRY_COMPARE(shots.size(), 1);
    QCOMPARE(f.session.id(), second);
    QCOMPARE(f.session.state(), State::Recording);
    f.session.finish();
}

void SessionTest::reusedEmulatorPort_data()
{
    QTest::addColumn<QString>("phase");
    QTest::newRow("before Logcat") << QString("start");
    QTest::newRow("isolated reconnect") << QString("reconnect");
    QTest::newRow("while Logcat stays open") << QString("sample");
}

void SessionTest::reusedEmulatorPort()
{
    QFETCH(QString, phase);
    const auto previous = qgetenv("APKLAB_DATA");
    const auto restore = qScopeGuard([&] { qputenv("APKLAB_DATA", previous); });
    Fixture f;
    QVERIFY(f.prepare());
    QVERIFY(qputenv("APKLAB_DATA", f.sdk.path().toUtf8()));
    const bool isolated = phase == "reconnect";
    if (isolated) {
        QFile flags(f.sdk.filePath("flags"));
        QVERIFY(flags.open(QIODevice::WriteOnly));
        flags.write("-read-only");
        flags.close();
        QSettings runs(f.sdk.filePath("isolated-runs.ini"), QSettings::IniFormat);
        runs.setValue(f.request.serial, QStringList{f.sdk.filePath("Demo.ini"), "a4b77791-8b42-4fec-808f-e5f1089ea852"});
        runs.sync();
        QCOMPARE(runs.status(), QSettings::NoError);
        f.request.isolated = true;
        f.request.avd = f.request.configuredAvd = "Demo";
        f.request.configuredApi = 34;
        f.request.installPath.clear();
    }
    f.android.configure(f.sdk.path(), f.sdk.path(), "Demo", isolated);
    QSignalSpy devices(&f.android, &AndroidController::devicesChanged);
    f.android.refreshDevices();
    QTRY_COMPARE(devices.size(), 1);
    f.android.selectDevice(f.request.serial);
    QCOMPARE(f.android.selectedDevice(), f.request.serial);
    QCOMPARE(f.android.selectedIsolated(), isolated);
    QVERIFY(f.flag("hold-log"));
    auto *stream = f.android.diagnostics();
    QSignalSpy changed(stream, &DiagnosticsStream::launchChanged);
    QSignalSpy started(stream, &DiagnosticsStream::monitorStarted);
    QSignalSpy saved(&f.store, &SessionStore::sessionReady);
    QSignalSpy sessions(&f.store, &SessionStore::sessionsReady);
    QSignalSpy lines(&f.android, &AndroidController::logLine);
    QSignalSpy installs(&f.android, &AndroidController::installed);
    QSignalSpy messages(&f.session, &SessionController::message);
    const bool initial = phase == "start";
    if (initial) QVERIFY(f.flag("switched"));
    f.session.start(f.request);
    if (!initial) {
        QTRY_COMPARE_WITH_TIMEOUT(f.session.state(), State::Recording, 15000);
        QTRY_VERIFY(QFile::exists(f.sdk.filePath("launched")));
        QTRY_COMPARE(lines.size(), 1);
        QTRY_COMPARE(f.session.latestMetrics().value("ram").toDouble(), 2.);
        // Даже при прежнем serial первый чужой ответ должен остановить обе ветви сбора.
        if (isolated) {
            QVERIFY(f.flag("disconnect"));
            QTRY_VERIFY(std::any_of(messages.cbegin(), messages.cend(), [](const auto &msg) {
                return msg.first().toString().contains("Поток Logcat прерван");
            }));
        }
        QVERIFY(f.flag("switched"));
        stream->refresh("dev.lab");
    }
    QTRY_COMPARE_WITH_TIMEOUT(changed.size(), 1, 10000);
    QVERIFY(f.session.idle());
    QVERIFY(f.android.selectedDevice().isEmpty());
    QCOMPARE(started.size(), initial ? 0 : 1);
    QCOMPARE(installs.size(), phase == "sample" ? 1 : 0);
    QCOMPARE(lines.size(), initial ? 0 : 1);
    QCOMPARE(QFile::exists(f.sdk.filePath("resolved")), !initial);
    QCOMPARE(std::count_if(messages.cbegin(), messages.cend(), [](const auto &msg) {
        return msg.first().toString() == Adb::launchMismatch() && msg.last().toBool();
    }), 1);
    QTRY_COMPARE(sessions.size(), 2);
    const auto row = sessions.last().first().toList().first().toMap();
    QVERIFY(row.value("end").toLongLong() > 0);
    f.store.loadSession(row.value("id").toString());
    QTRY_COMPARE(saved.size(), 1);
    const auto logs = texts(saved.first().at(1).toList());
    const auto samples = pids(saved.first().at(2).toList());
    if (isolated) QCOMPARE(saved.first().at(4).toMap().value("avd").toString(), "Demo");
    QCOMPARE(logs.count("hello"), initial ? 0 : 1);
    QCOMPARE(samples.contains("555"), !initial);
    QVERIFY(!logs.contains("FROM_B"));
    QVERIFY(!samples.contains("777"));
    QCOMPARE(logs.count(Adb::launchMismatch()), 1);
    QCOMPARE(logs.count("Сеанс завершён"), 1);
    QCOMPARE(logs.last(), "Сеанс завершён");
}

void SessionTest::reconnectSameBoot()
{
    Fixture f;
    QVERIFY(f.prepare());
    QVERIFY(f.flag("split-token"));
    QVERIFY(f.flag("hold-log"));
    QVERIFY(f.flag("quiet"));
    auto *stream = f.android.diagnostics();
    QSignalSpy started(stream, &DiagnosticsStream::monitorStarted);
    QSignalSpy changed(stream, &DiagnosticsStream::launchChanged);
    QSignalSpy messages(&f.session, &SessionController::message);
    QSignalSpy lines(&f.android, &AndroidController::logLine);
    f.session.start(f.request);
    const auto id = f.session.id();
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("partial")));
    QCOMPARE(f.session.state(), State::StartingMonitor);
    QVERIFY(started.isEmpty());
    QVERIFY(f.flag("continue"));
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("launched")));
    QTRY_COMPARE(f.session.latestMetrics().value("ram").toDouble(), 2.);
    QVERIFY(lines.isEmpty());
    QVERIFY(f.flag("disconnect"));
    QTRY_VERIFY(std::any_of(messages.cbegin(), messages.cend(), [](const auto &msg) {
        return msg.first().toString().contains("Поток Logcat прерван");
    }));
    QVERIFY(f.flag("unreadable"));
    stream->refresh("dev.lab");
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("probe-failed")));
    QCOMPARE(f.session.state(), State::Recording);
    QVERIFY(QFile::remove(f.sdk.filePath("unreadable")));
    QVERIFY(QFile::remove(f.sdk.filePath("quiet")));
    stream->refresh("dev.lab");
    QTRY_VERIFY_WITH_TIMEOUT(!lines.isEmpty(), 10000);
    QVERIFY(lines.first().first().toString().endsWith("hello"));
    QCOMPARE(f.session.id(), id);
    QCOMPARE(f.android.selectedDevice(), f.request.serial);
    QCOMPARE(started.size(), 1);
    QVERIFY(changed.isEmpty());
    f.session.finish();
}

void SessionTest::lateSample()
{
    Fixture f;
    QVERIFY(f.prepare());
    QVERIFY(f.flag("hold-sample"));
    QVERIFY(f.flag("hold-log"));
    QSignalSpy saved(&f.store, &SessionStore::sessionReady);
    QSignalSpy changed(f.android.diagnostics(), &DiagnosticsStream::launchChanged);
    f.session.start(f.request);
    QTRY_COMPARE(f.session.state(), State::Recording);
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("sampling")));
    f.session.finish();
    QVERIFY(f.flag("switched"));
    f.session.start(f.request);
    const auto second = f.session.id();
    QTRY_COMPARE(f.session.latestMetrics().value("ram").toDouble(), 9.);
    QVERIFY(f.flag("release-sample"));
    QTRY_VERIFY(QFile::exists(f.sdk.filePath("sample-replied")));
    QSignalSpy fresh(&f.session, &SessionController::metrics);
    f.android.diagnostics()->refresh("dev.lab");
    QTRY_VERIFY(!fresh.isEmpty());
    QCOMPARE(f.session.id(), second);
    QCOMPARE(f.session.state(), State::Recording);
    QVERIFY(changed.isEmpty());
    f.session.finish();
    f.store.loadSession(second);
    QTRY_COMPARE(saved.size(), 1);
    const auto samples = pids(saved.first().at(2).toList());
    QVERIFY(samples.contains("777"));
    QVERIFY(!samples.contains("555"));
}

void SessionTest::phoneMonitor()
{
    Fixture f;
    QVERIFY(f.prepare());
    f.request.serial = "phone";
    f.android.selectDevice(f.request.serial);
    QSignalSpy lines(&f.android, &AndroidController::logLine);
    f.session.start(f.request);
    QTRY_COMPARE(f.session.state(), State::Recording);
    QTRY_VERIFY(!lines.isEmpty());
    QTRY_COMPARE(f.session.latestMetrics().value("ram").toDouble(), 2.);
    f.session.finish();
}

int main(int argc, char **argv)
{
    SessionTest suite;
    return runWithFakeSdk(suite, argc, argv);
}
