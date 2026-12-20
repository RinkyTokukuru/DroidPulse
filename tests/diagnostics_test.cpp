#include "diagnostics.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabBar>
#include <QTableView>
#include <QtTest>

namespace {
QString line(int pid, const QString &msg, const QString &level = "E", const QString &tag = "AndroidRuntime")
{
    return QStringLiteral("12-20 18:41:12.123  %1  1001 %2 %3  : %4")
        .arg(pid).arg(level, tag, msg);
}
}

class DiagnosticsTest : public QObject {
    Q_OBJECT
private slots:
    void crashBeforePid()
    {
        LogPanel panel;
        panel.reset("org.demo");
        QSignalSpy stored(&panel, &LogPanel::recordsReady);
        QSignalSpy alerts(&panel, &LogPanel::issueFound);
        panel.appendLine(line(123,"FATAL EXCEPTION: main"));
        panel.appendLine(line(321,"Process: org.demo.other, PID: 321"));
        panel.appendLine(line(123,"Process: org.demo:remote, PID: 123"));
        panel.appendLine(line(123,"java.lang.NullPointerException: null") + "\n\tat org.demo.Main.onCreate(Main.java:35)\r\n");
        panel.flush();
        QCOMPARE(stored.size(),1);
        const auto batch = stored.first().first().toList();
        QCOMPARE(batch.size(),5);
        QCOMPARE(alerts.size(),2);
        QVERIFY(batch.at(0).toMap()["app"].toBool());
        QVERIFY(!batch.at(1).toMap()["app"].toBool());
        QVERIFY(batch.at(3).toMap()["issue"].toString().contains("ссылк"));
        QVERIFY(batch.at(4).toMap()["app"].toBool());
        QCOMPARE(batch.at(4).toMap()["pid"].toString(),"123");
        QCOMPARE(batch.at(4).toMap()["tag"].toString(),"AndroidRuntime");
        QVERIFY(batch.at(4).toMap()["ts"].toLongLong() > 0);
        auto *table = panel.findChild<QTableView *>("logTable");
        QCOMPARE(table->model()->rowCount(),4);
        const auto index = table->model()->index(0,0);
        table->setCurrentIndex(index);
        table->clicked(index);
        const auto text = panel.findChild<QPlainTextEdit *>("logDetails")->toPlainText();
        QVERIFY(text.contains("Main.java:35"));
        QVERIFY(text.contains("ссылк"));
        QVERIFY(!text.contains("org.demo.other"));
    }

    void filterPauseRestartAndHistory()
    {
        LogPanel panel;
        panel.reset("org.demo");
        QSignalSpy stored(&panel, &LogPanel::recordsReady);
        QSignalSpy alerts(&panel, &LogPanel::issueFound);
        auto *pause = panel.findChild<QPushButton *>("logPause");
        auto *table = panel.findChild<QTableView *>("logTable")->model();
        pause->click();
        panel.setPids({"100"});
        panel.appendLine(line(100,"Пуск","I","main"));
        panel.appendLine(line(100,"Пуск","I","main"));
        panel.setPids({"101"});
        panel.appendLine(line(100,"java.lang.SecurityException"));
        panel.appendLine(line(101,"java.net.SocketTimeoutException"));
        panel.appendLine(line(101,"java.net.SocketTimeoutException"));
        panel.addEvent("Снимок");
        panel.flush();
        QCOMPARE(stored.size(),1);
        QCOMPARE(alerts.size(),1);
        QCOMPARE(table->rowCount(),0);
        pause->click();
        QCOMPARE(table->rowCount(),3);
        auto *group = panel.findChild<QPushButton *>("logGroup");
        group->click();
        QCOMPARE(table->rowCount(),5);
        auto *search = panel.findChild<QLineEdit *>("logSearch");
        search->setText("пуск");
        QCOMPARE(table->rowCount(),2);
        search->clear();
        auto *tabs = panel.findChild<QTabBar *>("logTabs");
        tabs->setCurrentIndex(1);
        QCOMPARE(table->rowCount(),5);
        auto *appOnly = panel.findChild<QCheckBox *>("logAppOnly");
        QVERIFY(appOnly && appOnly->isHidden());
        tabs->setCurrentIndex(2);
        QVERIFY(appOnly->isChecked() && !appOnly->isHidden());
        QCOMPARE(table->rowCount(),2);
        appOnly->click();
        QCOMPARE(table->rowCount(),3);
        auto *pid = panel.findChild<QLineEdit *>("logPid");
        pid->setText("101");
        QCOMPARE(table->rowCount(),2);
        pid->clear();
        tabs->setCurrentIndex(3);
        QVERIFY(appOnly->isHidden());
        QCOMPARE(table->rowCount(),1);
        panel.loadHistory(stored.first().first().toList());
        QVERIFY(appOnly->isChecked());
        QCOMPARE(table->rowCount(),5);
        QCOMPARE(stored.size(),1);
        QCOMPARE(alerts.size(),1);
        QVERIFY(!pause->isEnabled());
        auto *severity = panel.findChild<QComboBox *>("logSeverity");
        severity->setCurrentIndex(4);
        QCOMPARE(table->rowCount(),2);
    }

    void frameAdviceIsNotAnError()
    {
        LogPanel panel;
        panel.reset("org.demo");
        panel.setPids({"42"});
        QSignalSpy stored(&panel, &LogPanel::recordsReady);
        QSignalSpy alerts(&panel, &LogPanel::issueFound);
        panel.appendLine(line(42, "Skipped 36 frames!  The application may be doing too much work on its main thread.",
                              "I", "Choreographer"));
        panel.appendLine(line(42, "Skipped 8 frames!", "W", "Choreographer"));
        panel.appendLine(line(42, "Skipped 0 frames!", "I", "Choreographer"));
        panel.appendLine(line(42, "Skipped 9 frames!", "I", "AnotherTag"));
        panel.flush();
        QCOMPARE(alerts.size(), 0);
        const auto batch = stored.first().first().toList();
        for (const auto &record : batch) QVERIFY(record.toMap()["issue"].toString().isEmpty());
        QCOMPARE(batch.first().toMap()["level"].toString(), "I");
        auto *table = panel.findChild<QTableView *>("logTable");
        auto *details = panel.findChild<QPlainTextEdit *>("logDetails");
        auto inspect = [table, details](int row) {
            const auto idx = table->model()->index(row, 4);
            table->setCurrentIndex(idx);
            table->clicked(idx);
            return details->toPlainText();
        };
        QVERIFY(inspect(0).contains("Пропущено кадров — 36"));
        QVERIFY(inspect(1).contains("главном потоке"));
        QVERIFY(!inspect(2).contains("Пропущено кадров"));
        QVERIFY(!inspect(3).contains("Пропущено кадров"));
        panel.findChild<QTabBar *>("logTabs")->setCurrentIndex(2);
        QCOMPARE(table->model()->rowCount(),0);
        panel.findChild<QCheckBox *>("logAppOnly")->click();
        QCOMPARE(table->model()->rowCount(),0);
        panel.loadHistory(batch);
        QVERIFY(inspect(0).contains("Пропущено кадров — 36"));
        QCOMPARE(alerts.size(),0);
    }

    void errorsForSelectedPackage()
    {
        LogPanel panel;
        panel.reset("org.demo");
        panel.setPids({"12"});
        panel.appendLine(line(11, "Background service error", "E", "system"));
        panel.appendLine(line(11, "ANR in org.demo", "E", "ActivityManager"));
        panel.appendLine(line(12, "java.lang.IllegalStateException"));
        panel.addEvent("Ошибка ADB", true);
        panel.flush();
        auto *model = panel.findChild<QTableView *>("logTable")->model();
        auto *tabs = panel.findChild<QTabBar *>("logTabs");
        tabs->setCurrentIndex(2);
        QCOMPARE(model->rowCount(),2);
        QCOMPARE(model->index(0,4).data().toString(),"ANR in org.demo");
        QCOMPARE(model->index(1,4).data().toString(),"java.lang.IllegalStateException");
        panel.findChild<QCheckBox *>("logAppOnly")->click();
        QCOMPARE(model->rowCount(),4);
        tabs->setCurrentIndex(0);
        QCOMPARE(model->rowCount(),3);
    }

    void startupAndAnr()
    {
        LogPanel panel;
        panel.reset("com.product.app");
        QSignalSpy alerts(&panel, &LogPanel::issueFound);
        panel.appendLine(line(2, "Start proc 1569:com.product.app/ui0", "I", "ActivityManager"));
        panel.appendLine(line(1569, "org.example.SQLiteException: failure"));
        panel.appendLine(line(2, "ANR in com.product.app", "E", "ActivityManager"));
        QTRY_COMPARE(alerts.size(), 2);
        QCOMPARE(panel.findChild<QTableView *>("logTable")->model()->rowCount(), 3);
    }

    void crashAcrossBatchBoundary()
    {
        LogPanel panel;
        panel.reset("org.demo");
        QSignalSpy alerts(&panel, &LogPanel::issueFound);
        for (int i = 0; i < 511; ++i) panel.appendLine(line(5, "ok", "I", "Test"));
        panel.appendLine(line(333, "FATAL EXCEPTION: main"));
        panel.appendLine(line(333, "Process: org.demo, PID: 333"));
        panel.flush();
        QCOMPARE(alerts.size(),1);
        QCOMPARE(panel.findChild<QTableView *>("logTable")->model()->rowCount(),2);
    }

    void boundedDisplayAndFullStorage()
    {
        LogPanel panel;
        panel.reset("org.demo");
        panel.setPids({"1"});
        int received = 0;
        connect(&panel, &LogPanel::recordsReady, this, [&](const QVariantList &logs){ received += logs.size(); });
        const auto same = line(1,"same","I","test");
        for (int i = 0; i < 21500; ++i) panel.appendLine(same);
        panel.flush();
        QCOMPARE(received, 21500);
        auto *table = panel.findChild<QTableView *>("logTable")->model();
        QCOMPARE(table->rowCount(),1);
        QVERIFY(table->index(0,4).data().toString().contains("×"));
        panel.findChild<QPushButton *>("logGroup")->click();
        QVERIFY(table->rowCount() > 18000);
        QVERIFY(table->rowCount() <= 20000);
    }
};

QTEST_MAIN(DiagnosticsTest)
#include "diagnostics_test.moc"
