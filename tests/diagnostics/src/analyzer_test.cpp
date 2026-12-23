#include "diagnostics/inc/analyzer_test.hpp"

#include "diagnostics/inc/analyzer.hpp"
#include "diagnostics/inc/diagnostics_stream.hpp"
#include "diagnostics/inc/log_filter.hpp"
#include "diagnostics/inc/log_fixture.hpp"
#include "diagnostics/inc/log_model.hpp"

#include <QThread>
#include <QtTest>

using namespace Diagnostics;
using LogFixture::line;

void AnalyzerTest::errorsForSelectedPackage()
{
    Analyzer analyzer;
    analyzer.reset("org.demo");
    analyzer.setPids({"12"});
    analyzer.appendLine(line(11, "Background service error", "E", "system"));
    analyzer.appendLine(line(11, "ANR in org.demo", "E", "ActivityManager"));
    analyzer.appendLine(line(12, "java.lang.IllegalStateException"));
    analyzer.addEvent("Ошибка ADB", true);
    LogModel model;
    LogFilter filter(model);
    model.append(analyzer.takeBatch().entries);
    LogFilter::Criteria options;
    options.category = LogFilter::Category::Errors;
    filter.setCriteria(options);
    QCOMPARE(filter.rowCount(), 2);
    QCOMPARE(filter.index(0, 4).data().toString(), "ANR in org.demo");
    QCOMPARE(filter.index(1, 4).data().toString(), "java.lang.IllegalStateException");
    options.appErrorsOnly = false;
    filter.setCriteria(options);
    QCOMPARE(filter.rowCount(), 4);
    options.category = LogFilter::Category::Application;
    filter.setCriteria(options);
    QCOMPARE(filter.rowCount(), 3);
    options.levels = 2 | 16;
    filter.setCriteria(options);
    QCOMPARE(filter.rowCount(), 3);
    options.levels = 2 | 8;
    filter.setCriteria(options);
    QCOMPARE(filter.rowCount(), 0);
}

void AnalyzerTest::latePidAndDeduplication()
{
    Analyzer analyzer;
    analyzer.reset("org.demo");
    const auto error = line(12, "java.lang.SecurityException");
    analyzer.appendLine(error);
    analyzer.setPids({"12"});
    const auto first = analyzer.takeBatch();
    QCOMPARE(first.entries.size(), 1);
    QVERIFY(first.entries.first().app);
    QCOMPARE(first.alerts(), QStringList{"Отказ в доступе"});
    analyzer.appendLine(error);
    const auto repeat = analyzer.takeBatch();
    QCOMPARE(repeat.entries.size(), 1);
    QVERIFY(repeat.alerts().isEmpty());

    analyzer.reset("org.other");
    analyzer.appendLine(error);
    QVERIFY(!analyzer.takeBatch().entries.first().app);
    analyzer.setPids({"12"});
    analyzer.appendLine(error);
    QCOMPARE(analyzer.takeBatch().alerts(), first.alerts());
}

void AnalyzerTest::fatalHeaderAtBatchBoundary()
{
    Analyzer analyzer;
    analyzer.reset("org.demo");
    const auto info = line(5, "ok", "I", "Test");
    for (int i = 0; i < 511; ++i) QVERIFY(!analyzer.appendLine(info));
    QVERIFY(!analyzer.appendLine(line(333, "FATAL EXCEPTION: main")));
    QVERIFY(analyzer.appendLine(line(333, "Process: org.demo, PID: 333")));
    const auto batch = analyzer.takeBatch();
    QCOMPARE(batch.entries.size(), 513);
    QVERIFY(batch.entries.at(511).app);
    QVERIFY(batch.entries.at(512).app);
    QCOMPARE(batch.alerts(), QStringList{"Необработанное исключение"});
    QVERIFY(analyzer.takeBatch().entries.isEmpty());
}

void AnalyzerTest::restoreFrameAdvice()
{
    Analyzer analyzer;
    analyzer.appendLine(line(42, "Skipped 36 frames!", "I", "Choreographer"));
    const auto record = analyzer.takeBatch().entries.first().toMap();
    const auto entry = LogEntry::fromMap(record);
    QCOMPARE(entry.toMap(), record);
    QCOMPARE(entry.skipped, 36);
    QVERIFY(!entry.error());
    QVERIFY(Analyzer::details({entry}, 0).contains("главном потоке"));
}

void AnalyzerTest::groupRepeatsAcrossBatches()
{
    Analyzer analyzer;
    analyzer.setPids({"7"});
    const auto info = line(7, "hello", "I", "Test");
    LogModel model;
    LogFilter filter(model);
    for (int i = 0; i < 2; ++i) {
        analyzer.appendLine(info);
        model.append(analyzer.takeBatch().entries);
    }
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(filter.rowCount(), 1);
    QVERIFY(filter.render(filter.index(0, 0)).endsWith("hello (×2)"));
    model.setGrouped(false);
    QCOMPARE(filter.rowCount(), 2);
    QVERIFY(filter.render(filter.index(1, 0)).endsWith("hello"));
    model.setGrouped(true);
    QCOMPARE(filter.rowCount(), 1);
}

void AnalyzerTest::streamDrainsWithoutDuplicates()
{
    DiagnosticsStream stream;
    const auto *workerThread = stream.findChild<QThread *>("DiagnosticsThread");
    QVERIFY(workerThread);
    QVERIFY(workerThread != QThread::currentThread());
    QSignalSpy raw(&stream, &DiagnosticsStream::rawLines);
    int received = 0;
    connect(&stream, &DiagnosticsStream::batchReady, this,
            [&](const Analyzer::Batch &batch, const QVariantList &records) {
        QCOMPARE(QThread::currentThread(), thread());
        QCOMPARE(batch.entries.size(), records.size());
        QVERIFY(!records.isEmpty());
        QVERIFY(records.size() <= 2048);
        for (qsizetype i = 0; i < records.size(); ++i) {
            const auto &entry = batch.entries.at(i);
            QVERIFY(entry.event);
            QCOMPARE(entry.text, QString::number(received++));
            QCOMPARE(entry.toMap(), records.at(i).toMap());
        }
    });

    // Поток окна не обрабатывает события, пока ставит в очередь несколько полных порций и хвост.
    constexpr int count = 4103;
    for (int i = 0; i < count; ++i) stream.addEvent(QString::number(i), i % 2);
    stream.endMonitor();
    QCOMPARE(received, count);
    stream.flush();
    QCOMPARE(received, count);
    stream.addEvent(QString::number(count));
    QTRY_COMPARE(received, count + 1);
    QVERIFY(raw.isEmpty());
}

void AnalyzerTest::streamNestedFlush()
{
    DiagnosticsStream stream;
    QStringList seen;
    bool nested = false;
    connect(&stream, &DiagnosticsStream::batchReady, this, [&](const Analyzer::Batch &batch) {
        for (const auto &entry : batch.entries) seen.append(entry.text);
        if (nested) return;
        nested = true;
        stream.addEvent("последнее");
        stream.flush();
        QCOMPARE(seen.size(), 2501);
    });
    for (int i = 0; i < 2500; ++i) stream.addEvent(QString::number(i));
    stream.flush();
    QCOMPARE(seen.size(), 2501);
    for (int i = 0; i < 2500; ++i) QCOMPARE(seen.at(i), QString::number(i));
    QCOMPARE(seen.last(), "последнее");
}

void AnalyzerTest::streamStartFailureAndCancel()
{
    QTemporaryDir sdk;
    QVERIFY(sdk.isValid());
    DiagnosticsStream stream;
    QStringList events;
    connect(&stream, &DiagnosticsStream::message, this, [&](const QString &text, bool error) {
        if (error && !text.isEmpty()) events.append("error");
    });
    connect(&stream, &DiagnosticsStream::monitorStarted, this, [&](bool ok) {
        events.append(ok ? "started" : "failed");
    });
    const QStringList failure{"error", "failed"};
    stream.beginMonitor("org.demo");
    QCOMPARE(events, failure);
    stream.configure(sdk.filePath("missing-adb.exe"));
    stream.selectDevice("emulator-1234");
    events.clear();
    stream.beginMonitor("org.demo");
    QTRY_COMPARE(events, failure);
    stream.endMonitor();
    QCOMPARE(events, failure);
    events.clear();
    stream.beginMonitor("org.demo");
    stream.selectDevice("emulator-5678");
    stream.flush();
    QCoreApplication::processEvents();
    QVERIFY(!events.contains("started"));
    QVERIFY(!events.contains("failed"));
}

QTEST_GUILESS_MAIN(AnalyzerTest)
