#include "diagnostics/inc/diagnostics_test.hpp"

#include "diagnostics/inc/log_fixture.hpp"
#include "diagnostics/inc/diagnostics_stream.hpp"
#include "diagnostics/inc/log_level_picker.hpp"
#include "diagnostics/inc/log_panel.hpp"
#include "diagnostics/inc/log_table.hpp"
#include "core/inc/localization.hpp"

#include <QCheckBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QTabBar>
#include <QTableView>
#include <QtTest>

using LogFixture::line;

void DiagnosticsTest::crashBeforePid()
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
    auto *table = panel.findChild<LogTable *>("logTable");
    QVERIFY(table && table->model());
    QCOMPARE(table->model()->rowCount(),4);
    const auto index = table->model()->index(0,0);
    table->setCurrentIndex(index);
    table->clicked(index);
    const auto text = panel.findChild<QPlainTextEdit *>("logDetails")->toPlainText();
    QVERIFY(text.contains("Main.java:35"));
    QVERIFY(text.contains("ссылк"));
    QVERIFY(!text.contains("org.demo.other"));
}

void DiagnosticsTest::filterPauseRestartAndHistory()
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
    panel.setInitialLogLevels(16 | 32);
    QCOMPARE(table->rowCount(),2);
}

void DiagnosticsTest::independentLogLevels()
{
    LogPanel panel;
    panel.resize(980,460);
    panel.show();
    panel.reset("org.demo");
    panel.setPids({"101"});
    auto *levels = panel.findChild<Diagnostics::LogLevelPicker *>("logLevels");
    auto *button = panel.findChild<QPushButton *>("logSeverity");
    auto *table = panel.findChild<QTableView *>("logTable");
    auto *search = panel.findChild<QLineEdit *>("logSearch");
    auto *pid = panel.findChild<QLineEdit *>("logPid");
    QVERIFY(levels && button && table && search && pid);
    auto *debug = levels->findChild<QCheckBox *>("levelDebug");
    auto *error = levels->findChild<QCheckBox *>("levelError");
    auto *fatal = levels->findChild<QCheckBox *>("levelFatal");
    auto *all = levels->findChild<QPushButton *>("allLevels");
    auto *warnings = levels->findChild<QPushButton *>("warningLevels");
    auto *errors = levels->findChild<QPushButton *>("errorLevels");
    QVERIFY(debug && error && fatal && all && warnings && errors);
    QCOMPARE(levels->findChildren<QCheckBox *>().size(), 6);
    QCOMPARE(levels->levels(), Lab::LogLevels::all);
    QSignalSpy stored(&panel, &LogPanel::recordsReady);
    QSignalSpy changed(levels, &Diagnostics::LogLevelPicker::levelsChanged);
    panel.setInitialLogLevels(2 | 16);
    QCOMPARE(changed.size(), 1);
    QVERIFY(debug->isChecked() && error->isChecked() && !fatal->isChecked());
    const QString codes="VDIWEF";
    for (const auto code:codes)
        panel.appendLine(line(101,"test " + QString(code),QString(code),"App"));
    panel.appendLine(line(101,"other","D","App"));
    panel.flush();
    QCOMPARE(stored.size(), 1);
    QCOMPARE(stored.first().first().toList().size(), 7);
    QCOMPARE(table->model()->rowCount(), 3);
    search->setText("test");
    pid->setText("101");
    QCOMPARE(table->model()->rowCount(), 2);
    QCOMPARE(table->model()->index(0,4).data().toString(), "test D");
    QCOMPARE(table->model()->index(1,4).data().toString(), "test E");
    QVERIFY(button->toolTip().isEmpty());
    QVERIFY(button->accessibleDescription().contains(debug->text()));
    QVERIFY(button->accessibleDescription().contains(error->text()));

    QTest::mouseClick(button,Qt::LeftButton);
    QTRY_VERIFY(levels->isVisible());
    QTest::mouseClick(debug,Qt::LeftButton,Qt::NoModifier,QPoint(6,debug->height()/2));
    QCOMPARE(levels->levels(), 16);
    QCOMPARE(table->model()->rowCount(), 1);
    QVERIFY(levels->isVisible() && !error->isEnabled());
    error->click();
    QCOMPARE(levels->levels(), 16);
    QTest::mouseClick(fatal,Qt::LeftButton,Qt::NoModifier,QPoint(6,fatal->height()/2));
    QCOMPARE(levels->levels(), 16 | 32);
    QVERIFY(levels->isVisible() && error->isEnabled());
    QTest::keyClick(debug, Qt::Key_Space);
    QCOMPARE(levels->levels(), 2 | 16 | 32);
    QTest::mouseClick(warnings, Qt::LeftButton);
    QCOMPARE(levels->levels(), 8 | 16 | 32);
    QCOMPARE(table->model()->rowCount(), 3);
    QTest::mouseClick(errors, Qt::LeftButton);
    QCOMPARE(levels->levels(), 16 | 32);
    QCOMPARE(table->model()->rowCount(), 2);
    QTest::mouseClick(all, Qt::LeftButton);
    QCOMPARE(levels->levels(), Lab::LogLevels::all);
    QCOMPARE(table->model()->rowCount(), 6);
    QCOMPARE(pid->text(), "101");
    QCOMPARE(search->text(), "test");
    QCOMPARE(stored.size(), 1);
    QVERIFY(levels->isVisible());
    QTest::keyClick(all, Qt::Key_Escape);
    QTRY_VERIFY(!levels->isVisible());
    QTest::keyClick(button, Qt::Key_Space);
    QTRY_VERIFY(levels->isVisible());
    QTest::mouseClick(levels,Qt::LeftButton,Qt::NoModifier,QPoint(-5,-5));
    QTRY_VERIFY(!levels->isVisible());
    levels->setLevels(16);
    levels->setLevels(0);
    QCOMPARE(levels->levels(), Lab::LogLevels::all);
}

void DiagnosticsTest::frameAdviceIsNotAnError()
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

void DiagnosticsTest::startupAndAnr()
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

void DiagnosticsTest::crashAcrossBatchBoundary()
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

void DiagnosticsTest::boundedDisplayAndFullStorage()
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

void DiagnosticsTest::liveStreamBoundaries()
{
    LogPanel panel;
    DiagnosticsStream stream;
    panel.bindStream(&stream);
    auto *table = panel.findChild<QTableView *>("logTable")->model();
    auto *pause = panel.findChild<QPushButton *>("logPause");
    auto *tabs = panel.findChild<QTabBar *>("logTabs");
    QVERIFY(pause && tabs);
    QStringList stored;
    connect(&panel, &LogPanel::recordsReady, this, [&](const QVariantList &records) {
        QCOMPARE(QThread::currentThread(), panel.thread());
        for (const auto &record : records) stored << record.toMap().value("text").toString();
    });

    panel.reset("org.first");
    tabs->setCurrentIndex(3);
    pause->click();
    panel.addEvent("Первый сеанс");
    stream.endMonitor();
    panel.addEvent("Конец записи");
    panel.flush();
    QCOMPARE(stored, QStringList({"Первый сеанс", "Конец записи"}));
    QCOMPARE(table->rowCount(), 0);
    pause->click();
    QCOMPARE(table->rowCount(), 2);

    panel.reset("org.second");
    tabs->setCurrentIndex(3);
    panel.addEvent("Второй сеанс");
    QTRY_COMPARE(table->rowCount(), 1);
    panel.flush();
    QCOMPARE(stored, QStringList({"Первый сеанс", "Конец записи", "Второй сеанс"}));
    panel.bindStream(nullptr);
    stream.addEvent("Уже отключено");
    stream.flush();
    panel.addEvent("Локальная запись");
    panel.flush();
    QCOMPARE(stored.size(), 4);
    QCOMPARE(stored.last(), "Локальная запись");

    // Поток может закрыться до панели. Отложенное уведомление не должно попасть в другой журнал.
    {
        DiagnosticsStream temporary;
        panel.bindStream(&temporary);
        temporary.addEvent("Сохранено перед закрытием");
        temporary.endMonitor();
    }
    panel.addEvent("После закрытия");
    QTRY_COMPARE(stored.size(), 6);
    QCOMPARE(stored.at(4), "Сохранено перед закрытием");
    QCOMPARE(stored.at(5), "После закрытия");
}

void DiagnosticsTest::liveLanguageChange()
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
    LogPanel panel;
    panel.reset("org.demo");
    panel.setPids({"101"});
    QSignalSpy stored(&panel, &LogPanel::recordsReady);
    QSignalSpy alerts(&panel, &LogPanel::issueFound);
    auto *table = panel.findChild<QTableView *>("logTable");
    auto *tabs = panel.findChild<QTabBar *>("logTabs");
    auto *pause = panel.findChild<QPushButton *>("logPause");
    auto *search = panel.findChild<QLineEdit *>("logSearch");
    auto *pid = panel.findChild<QLineEdit *>("logPid");
    auto *severity = panel.findChild<QPushButton *>("logSeverity");
    auto *levels = panel.findChild<Diagnostics::LogLevelPicker *>("logLevels");
    auto *details = panel.findChild<QPlainTextEdit *>("logDetails");
    QVERIFY(table && tabs && pause && search && pid && severity && levels && details);
    const QString raw = "java.lang.SecurityException: Первое сообщение";
    panel.appendLine(line(101,raw));
    panel.flush();
    tabs->setCurrentIndex(2);
    pid->setText("101");
    search->setText("сообщение");
    levels->setLevels(2 | 16);
    auto *model = table->model();
    QCOMPARE(model->rowCount(), 1);
    table->setCurrentIndex(model->index(0,0));
    table->clicked(table->currentIndex());
    QVERIFY(details->toPlainText().contains("Отказ в доступе"));
    pause->click();
    panel.appendLine(line(101,"java.lang.SecurityException: Второе сообщение"));
    panel.flush();
    QVERIFY(Lab::setLanguage("en"));
    QTRY_COMPARE(tabs->tabText(2), "Errors");
    // Первый показ на английском. Русские подписи длиннее.
    panel.resize(980,460);
    panel.show();
    QTRY_VERIFY(tabs->tabRect(3).right() < tabs->width());
    QCOMPARE(tabs->currentIndex(), 2);
    QCOMPARE(pid->text(), "101");
    QCOMPARE(search->text(), "сообщение");
    QCOMPARE(levels->levels(), 2 | 16);
    QTRY_VERIFY(severity->accessibleDescription().contains("D · Debug"));
    QVERIFY(severity->accessibleDescription().contains("E · Errors"));
    QVERIFY(severity->toolTip().isEmpty());
    for (int i = 0; i < tabs->count(); ++i)
        QVERIFY(tabs->tabToolTip(i).isEmpty());
    QVERIFY(pause->isChecked());
    QCOMPARE(pause->accessibleName(), "Resume display");
    QVERIFY(pause->toolTip().isEmpty());
    QCOMPARE(table->currentIndex().row(), 0);
    QCOMPARE(model->rowCount(), 1);
    QCOMPARE(model->headerData(0, Qt::Horizontal).toString(), "Time");
    QCOMPARE(model->index(0,4).data().toString(), raw);
    QVERIFY(!table->currentIndex().data(Qt::ToolTipRole).isValid());
    QCOMPARE(model->index(0,4).data(Qt::AccessibleDescriptionRole).toString(), "Access denied");
    QVERIFY(details->toPlainText().contains("Access denied"));
    QVERIFY(details->toPlainText().contains(raw));
    pause->click();
    QCOMPARE(model->rowCount(), 2);
    QVERIFY(pause->accessibleName().startsWith("Pause display"));
    QVERIFY(pause->toolTip().isEmpty());
    search->setText("Access denied");
    QCOMPARE(model->rowCount(), 2);
    QVERIFY(Lab::setLanguage("ru"));
    QTRY_COMPARE(tabs->tabText(2), "Ошибки");
    QTRY_VERIFY(tabs->tabRect(3).right() < tabs->width());
    QCOMPARE(levels->levels(), 2 | 16);
    QTRY_VERIFY(severity->accessibleDescription().contains("D · Отладка"));
    QVERIFY(severity->toolTip().isEmpty());
    levels->setLevels(Lab::LogLevels::all);
    QVERIFY(severity->text().startsWith("Все уровни"));
    QTRY_VERIFY(severity->width() >= severity->sizeHint().width());
    QCOMPARE(search->text(), "Access denied");
    QCOMPARE(model->rowCount(), 0);
    search->setText("Отказ в доступе");
    QCOMPARE(model->rowCount(), 2);
    QCOMPARE(stored.size(), 2);
    QCOMPARE(alerts.size(), 1);
}

QTEST_MAIN(DiagnosticsTest)
