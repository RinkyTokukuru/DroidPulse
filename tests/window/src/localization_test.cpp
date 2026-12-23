#include "window/inc/localization_test.hpp"
#include "window/inc/window_fixture.hpp"
#include "window/inc/window.hpp"
#include "window/inc/settings_page.hpp"
#include "updates/inc/update_button.hpp"
#include "core/inc/formatting.hpp"
#include "core/inc/localization.hpp"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QTableWidget>

namespace {
class LanguageEvents final : public QObject {
public:
    QStringList changes;
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == qApp && event->type() == QEvent::LanguageChange)
            changes << Lab::languageCode() + QCoreApplication::translate("MainWindow", "Открыть APK");
        return false;
    }
};
}

void LocalizationTest::initTestCase()
{
    initWindowTest(tmp);
    QSettings prefs(tmp.filePath("settings.ini"), QSettings::IniFormat);
    prefs.setValue("sdk", tmp.filePath("sdk"));
    prefs.setValue("updates/RinkyTokukuru/DroidPulse/lastCheck", QDateTime::currentSecsSinceEpoch());
}

void LocalizationTest::preference_data()
{
    QTest::addColumn<QString>("saved");
    QTest::addColumn<QString>("windows");
    QTest::addColumn<QString>("expected");
    QTest::newRow("fresh-ru") << QString{} << "ru_RU" << "ru";
    QTest::newRow("fresh-other") << QString{} << "fr_FR" << "en";
    QTest::newRow("legacy") << "system" << "ru_RU" << "ru";
    QTest::newRow("invalid") << "../unexpected" << "en_GB" << "en";
    QTest::newRow("explicit-ru") << "ru" << "en_US" << "ru";
    QTest::newRow("explicit-en") << "en" << "ru_RU" << "en";
}

void LocalizationTest::preference()
{
    QFETCH(QString, saved);
    QFETCH(QString, windows);
    QFETCH(QString, expected);
    QSettings prefs(tmp.filePath("settings.ini"), QSettings::IniFormat);
    if (saved.isNull()) prefs.remove("ui/language");
    else prefs.setValue("ui/language", saved);
    prefs.sync();
    Lab::installTranslations(*qApp, QLocale(windows));
    QCOMPARE(Lab::languageCode(), expected);
    QCOMPARE(prefs.value("ui/language").toString(), saved);
    QCOMPARE(prefs.contains("ui/language"), !saved.isNull());
    QVERIFY(Lab::initializeLanguagePreference());
    prefs.sync();
    QCOMPARE(prefs.value("ui/language").toString(), expected);
    Lab::installTranslations(*qApp, QLocale(expected == "ru" ? "en_US" : "ru_RU"));
    QVERIFY(Lab::initializeLanguagePreference());
    QCOMPARE(Lab::languageCode(), expected);
    QVERIFY(!Lab::setLanguage("system"));
    QVERIFY(!Lab::saveLanguagePreference("../unexpected"));
    QCOMPARE(Lab::languagePreference(), expected);
}

void LocalizationTest::writeFailure()
{
    Lab::installTranslations(*qApp);
    QVERIFY(Lab::setLanguage("ru"));
    SettingsPage page(Lab::Config::read());
    auto *picker = page.findChild<QComboBox *>("languagePicker");
    QVERIFY(picker);
    QSignalSpy errors(&page, &SettingsPage::message);
    const auto previous = qgetenv("APKLAB_DATA");
    const auto restore = qScopeGuard([&] { qputenv("APKLAB_DATA", previous); });
    // Обычный файл вместо папки профиля гарантированно запрещает запись даже администратору.
    QVERIFY(qputenv("APKLAB_DATA", tmp.filePath("settings.ini").toUtf8()));
    picker->setCurrentIndex(picker->findData("en"));
    QCOMPARE(errors.count(), 1);
    QCOMPARE(errors.first().at(1).toBool(), true);
    QCOMPARE(picker->currentData().toString(), "ru");
    QCOMPARE(Lab::languageCode(), "ru");
}

void LocalizationTest::liveSwitch_data()
{
    QTest::addColumn<bool>("dark");
    QTest::addColumn<bool>("startEnglish");
    QTest::newRow("light") << false << false;
    QTest::newRow("dark") << true << false;
    QTest::newRow("first-show-en") << false << true;
}

void LocalizationTest::liveSwitch()
{
    QFETCH(bool, dark);
    QFETCH(bool, startEnglish);
    Lab::installTranslations(*qApp);
    const QString initial = startEnglish ? "en" : "ru";
    QVERIFY(Lab::setLanguage(initial));
    const auto appearance = dark ? UiLab::Theme::Dark : UiLab::Theme::Light;
    QVERIFY(UiLab::setTheme(appearance));
    LabWindow w;
    w.resize(1220,820);
    w.show();
    w.showPage(3);
    auto *page = w.findChild<SettingsPage *>();
    auto *picker = w.findChild<QComboBox *>("languagePicker");
    auto *avd = w.findChild<QLineEdit *>("avdPath");
    auto *sdk = w.findChild<QLineEdit *>("sdkPath");
    auto *update = w.findChild<UpdateButton *>();
    auto *images = page->findChild<QPushButton *>("imagesBtn");
    auto *launch = w.findChild<QComboBox *>("launchProfile");
    auto *theme = w.findChild<QComboBox *>("themePicker");
    auto *open = w.findChild<QPushButton *>("openBtn");
    auto *journal = w.findChild<QPushButton *>("journalBtn");
    auto *sessions = w.findChild<QTableWidget *>("sessions");
    QVERIFY(page && picker && avd && sdk && update && launch && images && theme && open && journal && sessions);
    QVERIFY(picker->isVisible() && sessions->horizontalHeaderItem(2));
    QCOMPARE(picker->count(), 2);
    QCOMPARE(picker->itemText(picker->findData("ru")), "Русский");
    QCOMPARE(picker->itemText(picker->findData("en")), "English");
    QCOMPARE(picker->currentData().toString(), initial);
    QVERIFY(!page->findChild<QLabel *>("languageHint"));
    journal->click();
    auto *query = w.findChild<QLineEdit *>("logSearch");
    QVERIFY(query && query->isVisible());
    auto *dialog = qobject_cast<QDialog *>(query->window());
    QVERIFY(dialog && dialog->isVisible());
    QCoreApplication::processEvents();

    QSignalSpy config(page, &SettingsPage::configChanged);
    QSignalSpy profileChanges(launch, &QComboBox::currentIndexChanged);
    const auto active = launch->currentData();
    const auto originalPath = avd->text();
    avd->selectAll();
    avd->insert("unsaved-avd");
    avd->setCursorPosition(7);
    QVERIFY(avd->isUndoAvailable());
    sdk->setText("unsaved-sdk");
    query->setText("ошибка 1234");
    page->setLocked(true);
    QVERIFY(picker->isEnabled());
    LanguageEvents events;
    qApp->installEventFilter(&events);
    // У открытого журнала свой фокус. Сначала завершаем отложенную обработку ввода Qt.
    QCoreApplication::sendPostedEvents(avd, QEvent::MetaCall);
    avd->setSelection(0, 7);
    QCoreApplication::processEvents();
    const auto selected = avd->selectedText();
    const auto *focus = QApplication::focusWidget();
    const auto folder = qEnvironmentVariable("DROIDPULSE_TRANSLATION_VIEWS");
    for (bool en : {!startEnglish,startEnglish}) {
        const QString code = en ? "en" : "ru";
        picker->setCurrentIndex(picker->findData(code));
        QCOMPARE(Lab::languageCode(), code);
        QCOMPARE(Lab::languagePreference(), code);
        QTRY_COMPARE(open->text(), en ? "Open APK" : "Открыть APK");
        QTRY_COMPARE(query->placeholderText(), en ? "Search log" : "Поиск по журналу");
        QVERIFY(w.windowTitle().contains(en ? "Android diagnostics" : "Диагностика Android"));
        QCOMPARE(dialog->windowTitle(), en ? "Log  ·  DroidPulse" : "Журнал  ·  DroidPulse");
        QCOMPARE(journal->text(), en ? "Dock log" : "Вернуть журнал");
        QVERIFY(dialog->isVisible() && query->window() == dialog);
        QCOMPARE(query->text(), "ошибка 1234");
        QVERIFY(query->toolTip().isEmpty() && journal->toolTip().isEmpty());
        QVERIFY(open->toolTip().isEmpty() && launch->toolTip().isEmpty());
        QVERIFY(images->toolTip().isEmpty() && update->toolTip().isEmpty());
        QVERIFY(page->isVisible() && picker->isVisible() && picker->isEnabled());
        QCOMPARE(picker->accessibleName(), en ? "Interface language" : "Язык интерфейса");
        QCOMPARE(picker->currentData().toString(), code);
        QCOMPARE(launch->currentData(), active);
        QCOMPARE(images->text(), en ? "Android images" : "Образы Android");
        QVERIFY(!images->isEnabled());
        QCOMPARE(profileChanges.count(), 0);
        QCOMPARE(config.count(), 0);
        QCOMPARE(avd->text(), "unsaved-avd");
        QCOMPARE(QApplication::focusWidget(), focus);
        QCOMPARE(avd->selectedText(), selected);
        QCOMPARE(avd->cursorPosition(), 7);
        QVERIFY(avd->isReadOnly());
        QCOMPARE(sdk->text(), "unsaved-sdk");
        QCOMPARE(update->text(), en ? "Update app" : "Обновить приложение");
        QCOMPARE(UiLab::currentTheme(), appearance);
        QCOMPARE(theme->currentText(), en ? (dark ? "Dark" : "Light") : (dark ? "Тёмная" : "Светлая"));
        QCOMPARE(sessions->horizontalHeaderItem(2)->text(), en ? "Device" : "Устройство");
        QVERIFY(Lab::setLanguage(code));  // Повторный выбор не должен вызывать новую волну событий.
        if (!folder.isEmpty()) {
            QVERIFY(QDir::isAbsolutePath(folder) && QDir(folder).exists());
            QTest::qWait(60);
            const auto prefix = QDir(folder).filePath((startEnglish ? "from-en-" : "switch-") + code +
                                                      (dark ? "-dark-" : "-light-"));
            QVERIFY(w.grab().save(prefix + "settings.png"));
            QVERIFY(dialog->grab().save(prefix + "log.png"));
        }
    }
    QStringList expected{"enOpen APK","ruОткрыть APK"};
    if (startEnglish) expected.swapItemsAt(0,1);
    QCOMPARE(events.changes, expected);
    page->setLocked(false);
    QVERIFY(!avd->isReadOnly() && avd->isUndoAvailable());
    avd->undo();
    QCOMPARE(avd->text(), originalPath);
    QVERIFY(avd->isRedoAvailable());
    avd->redo();
    QCOMPARE(avd->text(), "unsaved-avd");
    QCOMPARE(config.count(), 0);
    dialog->close();
}

void LocalizationTest::languageScope()
{
    QVERIFY(Lab::setLanguage("en"));
    {
        const Lab::LanguageScope report("ru");
        QCOMPARE(Lab::languageCode(), "ru");
        QCOMPARE(QCoreApplication::translate("MainWindow", "Открыть APK"), "Открыть APK");
        {
            const Lab::LanguageScope nested("en");
            QCOMPARE(Lab::languageCode(), "en");
            QCOMPARE(QCoreApplication::translate("MainWindow", "Открыть APK"), "Open APK");
        }
        QCOMPARE(Lab::languageCode(), "ru");
    }
    QCOMPARE(Lab::languageCode(), "en");
}

void LocalizationTest::pages_data()
{
    QTest::addColumn<QString>("code");
    QTest::addColumn<bool>("dark");
    for (const QString &lang : {QStringLiteral("ru"), QStringLiteral("en")})
        for (bool dark : {false,true})
            QTest::newRow(qPrintable(lang+(dark ? "-dark" : "-light"))) << lang << dark;
}

void LocalizationTest::pages()
{
    QFETCH(QString, code);
    QFETCH(bool, dark);
    const bool en = code == "en";
    QVERIFY(Lab::saveLanguagePreference(code));
    Lab::installTranslations(*qApp);
    QVERIFY(UiLab::setTheme(dark ? UiLab::Theme::Dark : UiLab::Theme::Light));
    QCOMPARE(Lab::languageCode(), code);
    QCOMPARE(Lab::prettySize(1536), QLocale(en ? QLocale::English : QLocale::Russian).formattedDataSize(1536, 1));
    QDialogButtonBox buttons(QDialogButtonBox::Cancel);
    QCOMPARE(buttons.button(QDialogButtonBox::Cancel)->text().remove('&'), en ? "Cancel" : "Отмена");

    LabWindow w;
    w.resize(1220,820);
    w.show();
    auto *open = w.findChild<QPushButton *>("openBtn");
    auto *theme = w.findChild<QComboBox *>("themePicker");
    auto *sessions = w.findChild<QTableWidget *>("sessions");
    QVERIFY(open && theme && sessions && sessions->horizontalHeaderItem(2));
    QCOMPARE(open->text(), en ? "Open APK" : "Открыть APK");
    QCOMPARE(theme->currentText(), en ? (dark ? "Dark" : "Light") : (dark ? "Тёмная" : "Светлая"));
    QCOMPARE(sessions->horizontalHeaderItem(2)->text(), en ? "Device" : "Устройство");

    const QString folder = qEnvironmentVariable("DROIDPULSE_TRANSLATION_VIEWS");
    for (int page = 0; page < 6; ++page) {
        w.showPage(page);
        QCoreApplication::processEvents();
        if (folder.isEmpty()) continue;
        QVERIFY(QDir::isAbsolutePath(folder) && QDir(folder).exists());
        QTest::qWait(60);
        const auto file = QString("%1-%2-%3.png").arg(code, dark ? "dark" : "light").arg(page);
        QVERIFY(w.grab().save(QDir(folder).filePath(file)));
        const auto size = w.size();
        w.resize(w.minimumSize());
        QCoreApplication::processEvents();
        QVERIFY(w.grab().save(QDir(folder).filePath("narrow-" + file)));
        w.resize(size);
    }
}

QTEST_MAIN(LocalizationTest)
