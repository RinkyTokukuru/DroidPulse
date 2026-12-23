#include "window/inc/theme_test.hpp"
#include "window/inc/window_fixture.hpp"
#include "window/inc/window.hpp"
#include "window/inc/settings_page.hpp"
#include "window/inc/session_review.hpp"

#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QTableView>
#include <QTableWidget>
#include <QTabWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {
double luminance(const QColor &color)
{
    const auto linear=[](double c) {
        return c<=0.04045 ? c/12.92 : std::pow((c+0.055)/1.055,2.4);
    };
    return 0.2126*linear(color.redF())+0.7152*linear(color.greenF())+0.0722*linear(color.blueF());
}

bool readable(QColor ink,QColor paper)
{
    if (!ink.isValid() || !paper.isValid()) return false;
    const double a=luminance(ink),b=luminance(paper);
    return (std::max(a,b)+0.05)/(std::min(a,b)+0.05)>=4.5;
}

void saveView(QWidget *widget,const QString &name)
{
    const auto path=qEnvironmentVariable("APKLAB_THEME_VIEWS");
    if (path.isEmpty()) return;
    const QDir folder(path);
    QVERIFY(folder.isAbsolute() && folder.exists());
    QTest::qWait(50);
    QVERIFY(widget->grab().save(folder.filePath(name+".png")));
}
}

void ThemeTest::initTestCase()
{
    initWindowTest(tmp);
    QSettings prefs(tmp.filePath("settings.ini"),QSettings::IniFormat);
    prefs.setValue("sdk",tmp.filePath("sdk"));
}

void ThemeTest::startup()
{
    QSettings prefs(tmp.filePath("settings.ini"),QSettings::IniFormat);
    QVERIFY(!prefs.contains("ui/theme"));
    QCOMPARE(UiLab::currentTheme(),UiLab::Theme::Light);
    prefs.setValue("ui/theme","dark");
    UiLab::applyTheme(*qApp);
    QCOMPARE(UiLab::currentTheme(),UiLab::Theme::Dark);
    {
        LabWindow w;
        auto *picker=w.findChild<QComboBox *>("themePicker");
        QVERIFY(picker);
        QCOMPARE(picker->currentText(),"Тёмная");
    }
    prefs.setValue("ui/theme","unknown");
    UiLab::applyTheme(*qApp);
    QCOMPARE(UiLab::currentTheme(),UiLab::Theme::Light);
    prefs.remove("ui/theme");
}

void ThemeTest::controls()
{
    LabWindow window;
    window.show();
    auto *manage=window.findChild<QPushButton *>("manageProfiles");
    auto *reload=window.findChild<QPushButton *>("reloadBtn");
    auto *launch=window.findChild<QComboBox *>("launchProfile");
    auto *devices=window.findChild<QComboBox *>("devices");
    auto *nav=window.findChild<QPushButton *>("navLibrary");
    auto *header=window.findChild<QLabel *>("metricsHeader");
    QVERIFY(manage && reload && launch && devices && nav && header);
    QCOMPARE(nav->property("styleRole").toString(),"nav");
    QCOMPARE(header->property("styleRole").toString(),"railOverline");

    QWidget fields;
    QVBoxLayout layout(&fields);
    QComboBox editable;
    editable.setEditable(true);
    editable.setEditText("MyDevice");
    layout.addWidget(&editable);
    QSpinBox size;
    size.setRange(100,4096);
    size.setValue(1080);
    layout.addWidget(&size);
    QTableWidget table(1,1);
    auto *disabled=new QComboBox;
    disabled->addItem("Default");
    disabled->setEnabled(false);
    table.setCellWidget(0,0,disabled);
    table.horizontalHeader()->setStretchLastSection(true);
    table.setRowHeight(0,36);
    layout.addWidget(&table);
    QPushButton action;
    action.setObjectName("testAction");
    UiLab::setButtonIcon(&action,"play",true);
    layout.addWidget(&action);
    fields.show();
    for (bool dark : {false,true,false}) {
        QVERIFY(UiLab::setTheme(dark ? UiLab::Theme::Dark : UiLab::Theme::Light));
        QCoreApplication::processEvents();
        QCOMPARE(manage->property("styleRole").toString(),"iconButton");
        QCOMPARE(reload->property("styleRole").toString(),"iconButton");
        QCOMPARE(manage->size(),reload->size());
        QCOMPARE(manage->width(),manage->height());
        QCOMPARE(launch->width(),devices->width());
        for (auto *combo : {launch,devices,&editable,disabled}) {
            QStyleOptionComboBox option;
            option.initFrom(combo);
            option.editable=combo->isEditable();
            const auto arrow=combo->style()->subControlRect(QStyle::CC_ComboBox,&option,QStyle::SC_ComboBoxArrow,combo);
            QVERIFY2(arrow.width()>=20 && arrow.right()<=combo->rect().right(),qPrintable(combo->objectName()));
            QVERIFY(qAbs(arrow.center().y()-combo->rect().center().y())<=1);
            if (combo->isEditable()) QVERIFY(combo->lineEdit()->geometry().right()<arrow.left());
        }
        QCOMPARE(editable.currentText(),"MyDevice");
        QCOMPARE(size.value(),1080);
        QCOMPARE(action.objectName(),"testAction");
        const auto primary=UiLab::icon("play",dark ? "#351b1c" : "#ffffff").pixmap(32,32).toImage();
        QCOMPARE(action.icon().pixmap(32,32).toImage(),primary);
        UiLab::setRole(&action,{});
        QVERIFY(action.icon().pixmap(32,32).toImage()!=primary);
        UiLab::setRole(&action,"primary");
        QCOMPARE(action.objectName(),"testAction");
        QCOMPARE(action.icon().pixmap(32,32).toImage(),primary);
        saveView(&fields,dark ? "dark-fields" : "light-fields");
    }
}

void ThemeTest::liveSwitch()
{
    LabWindow w;
    w.resize(1240,840);
    w.show();
    w.showPage(3);
    auto *page=w.findChild<SettingsPage *>();
    auto *picker=w.findChild<QComboBox *>("themePicker");
    auto *avd=w.findChild<QLineEdit *>("avdPath");
    auto *open=w.findChild<QPushButton *>("openBtn");
    QVERIFY(page && picker && avd && open && picker->isVisible());
    QCOMPARE(picker->currentText(),"Светлая");
    const auto lightIcon=open->icon().pixmap(32,32).toImage();
    QVERIFY(!lightIcon.isNull());
    QSignalSpy config(page,&SettingsPage::configChanged);
    avd->setText("unsaved-avd");
    page->setLocked(true);
    QVERIFY(picker->isEnabled());
    saveView(&w,"light-settings");

    QVariantList logs,samples;
    const QStringList levels{"V","D","I","W","E","F"};
    const QStringList messages{"Получено событие","MainActivity.onResume","Пользователь открыл экран",
                               "Пропущен кадр","Ошибка загрузки данных","Тестовый сбой приложения"};
    for (int i=0;i<levels.size();++i) {
        logs << QVariantMap{{"app",true},{"pid","4200"},{"time",QString("12:30:0%1.000").arg(i)},
                            {"tag","DroidPulse Demo"},{"level",levels[i]},{"text",messages[i]}};
        samples << QVariantMap{{"ts",1700000000000LL+1000*i},{"ram",19+i*2},{"cpu",i%3+4},{"activity","MainActivity"}};
    }
    auto *review=new SessionReview("demo",logs,samples,{},&w);
    review->show();
    auto *table=review->findChild<QTableView *>("logTable");
    auto *details=review->findChild<QPlainTextEdit *>("logDetails");
    auto *tabs=review->findChild<QTabWidget *>("tabs");
    auto *copy=review->findChild<QPushButton *>("logCopy");
    QVERIFY(table && details && tabs && copy);
    const auto lightCopy=copy->icon().pixmap(16,16).toImage();
    QCOMPARE(table->model()->rowCount(),6);
    const auto index=table->model()->index(4,4);
    table->setCurrentIndex(index);
    emit table->clicked(index);
    const auto text=details->toPlainText();
    QVERIFY(details->isVisible() && text.contains(messages[4]));

    for (bool dark : {true,false}) {
        picker->setCurrentIndex(dark ? 1 : 0);
        QCoreApplication::processEvents();
        QCOMPARE(UiLab::currentTheme(),dark ? UiLab::Theme::Dark : UiLab::Theme::Light);
        QSettings prefs(tmp.filePath("settings.ini"),QSettings::IniFormat);
        const QString name=dark ? "dark" : "light";
        QCOMPARE(prefs.value("ui/theme").toString(),name);
        QCOMPARE(config.size(),0);
        QCOMPARE(avd->text(),"unsaved-avd");
        QCOMPARE(open->icon().pixmap(32,32).toImage()!=lightIcon,dark);
        QCOMPARE(copy->icon().pixmap(16,16).toImage()!=lightCopy,dark);
        QCOMPARE(details->toPlainText(),text);
        QCOMPARE(table->currentIndex(),index);
        const auto palette=qApp->palette();
        QVERIFY(readable(palette.windowText().color(),palette.window().color()));
        QVERIFY(readable(palette.highlightedText().color(),palette.highlight().color()));
        const auto base=table->palette().base().color();
        QCOMPARE(base.lightness()<128,dark);
        for (int row=0;row<levels.size();++row) {
            for (int col : {0,2,3,4}) {
                const auto color=table->model()->index(row,col).data(Qt::ForegroundRole).value<QColor>();
                QVERIFY2(readable(color,base),qPrintable(color.name()+" on "+base.name()));
            }
        }
        const auto heading=QTextCursor(details->document()).charFormat().foreground().color();
        QVERIFY(readable(heading,details->palette().base().color()));
        saveView(review,name+"-logs");
        tabs->setCurrentIndex(1);
        saveView(review,name+"-metrics");
        tabs->setCurrentIndex(0);
        saveView(&w,name+(dark ? "-settings" : "-settings-restored"));
        if (qEnvironmentVariableIsSet("APKLAB_THEME_VIEWS")) {
            for (int i : {0,1,2,4}) {
                w.showPage(i);
                saveView(&w,name+"-page-"+QString::number(i));
            }
            w.showPage(3);
        }
    }
}

QTEST_MAIN(ThemeTest)
