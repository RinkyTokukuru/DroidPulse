#include "core/inc/process_runner_test.hpp"
#include "core/inc/process_runner.hpp"

#include <QProcess>
#include <QTest>
#include <QThread>
#include <cstdio>

void ProcessRunnerTest::run_data()
{
    QTest::addColumn<QString>("mode");
    QTest::addColumn<bool>("expected");
    QTest::addColumn<QString>("diagnostic");
    QTest::newRow("stdout") << QString("normal") << true << QString();
    QTest::newRow("failed process") << QString("error") << false << QString("test error");
    QTest::newRow("missing executable") << QString("missing") << false << QString();
    QTest::newRow("output limit") << QString("limit") << false << QString("размер ответа");
    QTest::newRow("timeout") << QString("wait") << false << QString("время ожидания");
}

void ProcessRunnerTest::run()
{
    QFETCH(QString, mode);
    QFETCH(bool, expected);
    QFETCH(QString, diagnostic);
    const auto path = QCoreApplication::applicationFilePath();
    int calls = 0;
    bool success = false;
    QString error;
    QByteArray output;
    ProcessRunner runner;
    runner.run(mode == "missing" ? path + ".missing" : path, {"--child", mode},
               [&](bool ok, QByteArray out, QString reason) {
                   success = ok;
                   output = out;
                   error = reason;
                   ++calls;
               }, mode == "wait" ? 150 : 5000, mode == "limit" ? 2 : 4096);
    QTRY_COMPARE_WITH_TIMEOUT(calls, 1, 7000);
    QCOMPARE(success, expected);
    if (expected) QCOMPARE(output, QByteArray("test output"));
    else QVERIFY(!error.isEmpty());
    QVERIFY2(error.contains(diagnostic), qPrintable(error));
    QTRY_VERIFY(runner.findChildren<QProcess *>().isEmpty());
    QCOMPARE(calls, 1);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.value(1) == "--child") {
        if (args.value(2) == "wait") QThread::sleep(5);
        if (args.value(2) == "error") {
            std::fputs("test error", stderr);
            return 1;
        }
        std::fputs("test output", stdout);
        return 0;
    }
    ProcessRunnerTest suite;
    return QTest::qExec(&suite, argc, argv);
}
