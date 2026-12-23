#include "window/inc/profiles_page_test.hpp"
#include "window/inc/window_fixture.hpp"
#include "window/inc/profiles_page.hpp"
#include "window/inc/window.hpp"
#include "diagnostics/inc/log_level_picker.hpp"
#include "android/inc/packages.hpp"
#include "profiles/inc/profile_manager.hpp"
#include "core/inc/localization.hpp"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QTreeWidget>

namespace {
void snapshot(QWidget &widget, const QString &name)
{
    const auto path = qEnvironmentVariable("DROIDPULSE_PROFILE_VIEWS");
    if (path.isEmpty()) return;
    const QDir folder(path);
    QVERIFY(folder.isAbsolute() && folder.exists());
    QTest::qWait(100);
    QVERIFY(widget.grab().save(folder.filePath("profiles-" + name + ".png")));
}

void answer(QMessageBox::StandardButton choice)
{
    QTimer::singleShot(0, [choice] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(box && box->button(choice));
        box->button(choice)->click();
    });
}

QPushButton *button(QWidget &page, const QString &name)
{
    return page.findChild<QPushButton *>(name);
}

QComboBox *picker(QWidget &page, const QString &name)
{
    return page.findChild<QComboBox *>(name);
}

QSpinBox *dimension(QWidget &page, const QString &name)
{
    return page.findChild<QSpinBox *>(name);
}

/** @brief Выбирает последний пункт с клавиатуры и проверяет доступность ручного ввода. */
bool chooseCustomSize(QWidget &page)
{
    auto *resolution = picker(page, "kitResolution");
    auto *width = dimension(page, "kitWidth");
    auto *height = dimension(page, "kitHeight");
    auto *separator = page.findChild<QLabel *>("screenSeparator");
    if (!resolution || !resolution->isEnabled() || !resolution->isVisible()) return false;
    QTest::keyClick(resolution, Qt::Key_End);
    return resolution->currentIndex() == resolution->count() - 1 && !resolution->currentData().isValid()
        && width && height && separator && width->isVisible() && height->isVisible() && separator->isVisible()
        && width->isEnabled() && height->isEnabled() && separator->text() == "×";
}

/** @brief Проверяет раскладку в минимальном окне и снимает раскрытый список как отдельное окно Qt. */
void narrowResolution(LabWindow &window, ProfilesPage &page, const QString &prefix, bool landscape)
{
    auto *scroll = page.findChild<QScrollArea *>("profileDeviceScroll");
    auto *resolution = picker(page, "kitResolution");
    auto *swap = button(page, "kitSwapResolution");
    auto *width = dimension(page, "kitWidth");
    auto *height = dimension(page, "kitHeight");
    QVERIFY(scroll && resolution && swap && width && height);
    const auto normal = window.size();
    window.resize(window.minimumSize());
    if (landscape) swap->click();
    QCoreApplication::processEvents();
    scroll->ensureWidgetVisible(resolution, 0, 0);
    QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
    QVERIFY(resolution->width() >= resolution->minimumSizeHint().width());
    snapshot(window, prefix + "narrow-preset");
    if (!qEnvironmentVariableIsEmpty("DROIDPULSE_PROFILE_VIEWS")) {
        resolution->showPopup();
        QTRY_VERIFY(resolution->view()->isVisible());
        snapshot(*resolution->view()->window(), prefix + "resolution-list");
        resolution->hidePopup();
    }
    QVERIFY(chooseCustomSize(page));
    QCoreApplication::processEvents();
    const auto fullyVisible = [scroll](QWidget *widget) {
        auto *viewport = scroll->viewport();
        return viewport->rect().contains(QRect(widget->mapTo(viewport, QPoint()), widget->size()));
    };
    QTRY_VERIFY(fullyVisible(width) && fullyVisible(height));
    QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
    snapshot(window, prefix + "narrow-custom");
    if (landscape) swap->click();
    resolution->setCurrentIndex(resolution->findData(QSize(1080, 1920)));
    window.resize(normal);
    scroll->verticalScrollBar()->setValue(0);
    QCoreApplication::processEvents();
}

QCheckBox *condition(QWidget &page, const QString &key)
{
    return page.findChild<QCheckBox *>("kitSwitch_" + key);
}
}

void ProfilesPageTest::initTestCase()
{
    initWindowTest(tmp);
    QSettings prefs(tmp.filePath("settings.ini"), QSettings::IniFormat);
    prefs.setValue("sdk", tmp.filePath("sdk"));
    prefs.setValue("updates/repo", "");
    Lab::installTranslations(*qApp);
    QVERIFY(Lab::setLanguage("ru"));
}

void ProfilesPageTest::lifecycle()
{
    Lab::ProfileManager manager(Lab::Config::read());
    ProfilesPage page(manager);
    page.resize(1020, 620);
    page.show();
    page.selectProfile("standard");
    auto *tree = page.findChild<QTreeWidget *>("profileList");
    auto *title = page.findChild<QLineEdit *>("kitName");
    auto *avd = picker(page, "kitAvd");
    auto *save = button(page, "saveProfile");
    auto *remove = button(page, "removeProfile");
    auto *activate = button(page, "activateProfile");
    auto *cold = page.findChild<QCheckBox *>("kitColdBoot");
    auto *resolution = picker(page, "kitResolution");
    auto *swap = button(page, "kitSwapResolution");
    QVERIFY(tree && title && avd && save && remove && activate && cold);
    QCOMPARE(tree->topLevelItemCount(), 2);
    QCOMPARE(tree->topLevelItem(0)->childCount(), 4);
    QVERIFY(!title->isEnabled() && !remove->isEnabled() && !save->isEnabled());
    QVERIFY(resolution && swap && !resolution->isEnabled() && !swap->isEnabled());
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
    QCOMPARE(activate->property("styleRole").toString(), "primary");
    QCOMPARE(avd->currentText(), manager.find("standard").avd);
    QSignalSpy activation(&page, &ProfilesPage::activationRequested);
    page.setLocked(true);
    QVERIFY(!activate->isEnabled());
    button(page, "cloneProfile")->click();
    QVERIFY(title->isEnabled() && save->isEnabled() && !activate->isEnabled());
    QVERIFY(resolution->isEnabled() && swap->isEnabled());
    QCOMPARE(save->property("styleRole").toString(), "primary");
    QVERIFY(activate->property("styleRole").toString().isEmpty());
    QVERIFY(avd->currentText() != manager.find("standard").avd);
    title->setText("Test A");
    picker(page, "kitCores")->setEditText("2");
    picker(page, "kitRam")->setEditText("2048");
    picker(page, "kitDpi")->setEditText("320");
    QVERIFY(chooseCustomSize(page));
    dimension(page, "kitWidth")->setValue(721);
    QVERIFY(!save->isEnabled());
    QVERIFY(page.findChild<QLabel *>("profileStatus")->text().contains("320"));
    cold->setChecked(true);
    auto *levels = page.findChild<Diagnostics::LogLevelPicker *>("kitLogLevels");
    QVERIFY(levels && condition(page, "wifi") && condition(page, "location"));
    condition(page, "wifi")->setChecked(false);
    condition(page, "location")->setChecked(true);
    button(*levels, "errorLevels")->click();
    levels->findChild<QCheckBox *>("levelDebug")->click();
    save->click();
    QVERIFY(page.dirty());
    QCOMPARE(tree->topLevelItem(1)->childCount(), 1);
    QCOMPARE(manager.profiles().size(), 5);
    QTest::keyClick(resolution, Qt::Key_Home);
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
    QVERIFY(save->isEnabled());
    auto *input = page.findChild<QLineEdit *>("kitPackage");
    auto *table = page.findChild<QTableWidget *>("kitPackages");
    QVERIFY(input && table);
    QVERIFY(table->horizontalHeader()->defaultAlignment().testFlag(Qt::AlignLeft));
    input->setText("wrong package");
    button(page, "addPackage")->click();
    QCOMPARE(table->rowCount(), 0);
    QVERIFY(!save->isEnabled());
    input->setText("org.example.dependency");
    button(page, "addPackage")->click();
    QCOMPARE(table->rowCount(), 1);
    qobject_cast<QComboBox *>(table->cellWidget(0, 1))->setCurrentIndex(2);
    save->click();
    QVERIFY(!page.dirty());
    QCOMPARE(manager.profiles().size(), 6);
    const auto id = tree->currentItem()->data(0, Qt::UserRole).toString();
    const auto saved = manager.find(id);
    QVERIFY(!saved.uuid.isEmpty());
    QCOMPARE(saved.title, "Test A");
    QCOMPARE(saved.imageId, Lab::ImageCatalog::google34Id());
    QCOMPARE(saved.cores, 2);
    QCOMPARE(saved.ramMiB, 2048);
    QCOMPARE(saved.width, 720);
    QCOMPARE(saved.height, 1280);
    QCOMPARE(saved.dpi, 320);
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
    QCOMPARE(saved.logLevels, 2 | 16 | 32);
    QVERIFY(saved.coldBoot);
    QCOMPARE(saved.options.value("wifi"), QVariant(false));
    QVERIFY(saved.options.value("location").toBool());
    QCOMPARE(saved.options.value("mobile"), QVariant(true));
    QCOMPARE(saved.options.value("services").toMap().value("com.google.android.gms"), QVariant(true));
    QCOMPARE(saved.options.value("apps").toMap().value("org.example.dependency"), QVariant(false));
    QVERIFY(!activate->isEnabled());
    QVERIFY(activation.isEmpty());
    page.setLocked(false);
    button(page, "defaultProfile")->click();
    QCOMPARE(manager.defaultId(), id);
    activate->click();
    QCOMPARE(activation.size(), 1);
    QCOMPARE(activation.first().first().toString(), id);
    title->setText("Test renamed");
    condition(page, "wifi")->setChecked(true);
    qobject_cast<QComboBox *>(table->cellWidget(0, 1))->setCurrentIndex(0);
    save->click();
    QCOMPARE(manager.find(id).title, "Test renamed");
    QCOMPARE(manager.find(id).options.value("wifi"), QVariant(true));
    QVERIFY(!manager.find(id).options.contains("apps"));
    QCOMPARE(Lab::ProfileManager(manager.config()).defaultId(), id);
    answer(QMessageBox::Cancel);
    remove->click();
    QCOMPARE(manager.find(id).uuid, id);
    answer(QMessageBox::Yes);
    remove->click();
    QVERIFY(manager.find(id).uuid.isEmpty());
    QVERIFY(manager.defaultId() != id);
    QCOMPARE(tree->topLevelItem(1)->childCount(), 0);
    QVERIFY(!page.dirty());
}

void ProfilesPageTest::defaultsAndScreenSize()
{
    auto cfg = Lab::Config::read();
    cfg.avd = tmp.filePath("devices");
    const auto makeDevice = [&](const QString &name, const QByteArray &dimensions) {
        const auto path = cfg.avd + "/" + name;
        QVERIFY(QDir().mkpath(path + ".avd"));
        QFile index(path + ".ini");
        QVERIFY(index.open(QIODevice::WriteOnly));
        index.write("target=android-34\n");
        QFile device(path + ".avd/config.ini");
        QVERIFY(device.open(QIODevice::WriteOnly));
        device.write("tag.id=default\n" + dimensions);
    };
    makeDevice("Tall", "hw.lcd.width=1080\nhw.lcd.height=1920\n");
    makeDevice("Wide", "hw.lcd.width=1664\nhw.lcd.height=960\n");
    Lab::ProfileManager manager(cfg);
    ProfilesPage page(manager);
    page.resize(1020, 620);
    page.show();
    auto *tree = page.findChild<QTreeWidget *>("profileList");
    auto *save = button(page, "saveProfile");
    auto *width = dimension(page, "kitWidth");
    auto *height = dimension(page, "kitHeight");
    auto *avd = picker(page, "kitAvd");
    auto *resolution = picker(page, "kitResolution");
    auto *levels = page.findChild<Diagnostics::LogLevelPicker *>("kitLogLevels");
    QVERIFY(tree && save && width && height && avd && resolution && levels);
    button(page, "addProfile")->click();
    QVERIFY(save->isEnabled());
    QCOMPARE(levels->levels(), Lab::LogLevels::all);
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
    QVERIFY(chooseCustomSize(page));
    QCOMPARE(width->cleanText(), "720");
    QCOMPARE(height->cleanText(), "1280");
    for (auto *box : {width, height}) {
        QCOMPARE(box->minimum(), 320);
        QCOMPARE(box->maximum(), 3840);
        QCOMPARE(box->singleStep(), 2);
        QVERIFY(!box->accessibleName().isEmpty());
        const auto initial=box->value();
        box->stepUp();
        QCOMPARE(box->value(), initial+2);
        box->stepDown();
    }
    for (const auto *name : {"kitCores","kitRam","kitDpi"}) {
        QCOMPARE(picker(page, name)->currentText(), "Авто");
        QCOMPARE(picker(page, name)->findData(0), 0);
    }
    const auto presets = [](const QComboBox *box) {
        QList<int> values;
        for (int i = 0; i < box->count(); ++i) values.append(box->itemData(i).toInt());
        return values;
    };
    QCOMPARE(presets(picker(page, "kitCores")), QList<int>({0, 1, 2, 4, 6, 8}));
    QCOMPARE(presets(picker(page, "kitRam")), QList<int>({0, 1536, 2048, 3072, 4096, 6144, 8192}));
    QCOMPARE(presets(picker(page, "kitDpi")), QList<int>({0, 160, 240, 320, 420, 480, 560, 640}));
    const auto keys = QStringList{"wifi", "mobile", "location"} + Lab::Android::Packages::services();
    for (const auto &key : keys) {
        auto *box = condition(page, key);
        QVERIFY(box && box->isChecked() && !box->isTristate());
    }
    save->click();
    QVERIFY(!page.dirty());
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
    const auto first = tree->currentItem()->data(0, Qt::UserRole).toString();
    const auto preset = manager.find(first);
    QCOMPARE(preset.width, 720);
    QCOMPARE(preset.height, 1280);
    QCOMPARE(preset.logLevels, Lab::LogLevels::all);
    for (const auto &key : keys)
        QCOMPARE((key.contains('.') ? preset.options.value("services").toMap() : preset.options).value(key),
                 QVariant(true));
    condition(page, "wifi")->click();
    QVERIFY(page.dirty());
    condition(page, "wifi")->click();
    QVERIFY(!page.dirty());
    button(*levels, "warningLevels")->click();
    QVERIFY(page.dirty());
    button(*levels, "allLevels")->click();
    QVERIFY(!page.dirty());
    const auto selectAvd = [&](const QString &name) {
        const int row = avd->findText(name);
        QVERIFY(row >= 0);
        avd->setCurrentIndex(row);
        emit avd->activated(row);
    };
    selectAvd("Tall");
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280)); // Приоритет сохранённого размера.
    button(page, "resetProfile")->click();
    button(page, "cloneProfile")->click();
    selectAvd("Tall");
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
    button(page, "resetProfile")->click();
    button(page, "addProfile")->click();
    QVERIFY(chooseCustomSize(page)); // Просмотр полей сам по себе не отменяет подсказки AVD.
    selectAvd("Wide");
    QVERIFY(!resolution->currentData().isValid() && width->isVisible() && height->isVisible());
    QCOMPARE(width->cleanText(), "1664");
    QCOMPARE(height->cleanText(), "960");
    selectAvd("Tall");
    QCOMPARE(resolution->currentData().toSize(), QSize(1080, 1920));
    QVERIFY(!width->isVisible() && !height->isVisible());
    auto *image = picker(page, "kitImage");
    QVERIFY(image);
    QCOMPARE(image->currentData().toString(), Lab::ImageCatalog::aosp34Id());
    QVERIFY(avd->findText(manager.find("minimal").avd) >= 0);
    QCOMPARE(avd->findText(manager.find("standard").avd), -1);
    image->setCurrentIndex(image->findData(Lab::ImageCatalog::google34Id()));
    QCOMPARE(avd->findText("Tall"), -1);
    QCOMPARE(avd->findText(manager.find("minimal").avd), -1);
    QVERIFY(avd->findText(manager.find("standard").avd) >= 0);
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
    avd->setEditText("Personal_Google");
    image->setCurrentIndex(image->findData(Lab::ImageCatalog::aosp34Id()));
    QCOMPARE(avd->currentText(), "Tall");
    QCOMPARE(resolution->currentData().toSize(), QSize(1080, 1920));
    image->setCurrentIndex(image->findData(Lab::ImageCatalog::google34Id()));
    QCOMPARE(avd->currentText(), "Personal_Google");
    image->setCurrentIndex(image->findData(Lab::ImageCatalog::aosp34Id()));
    button(page, "newAvd")->click();
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
    QVERIFY(chooseCustomSize(page));
    width->selectAll();
    QTest::keyClick(width, Qt::Key_Backspace);
    QVERIFY(!save->isEnabled());
    const auto draft = tree->currentItem()->data(0, Qt::UserRole).toString();
    page.selectProfile(first);
    page.selectProfile(draft);
    QVERIFY(width->isVisible() && height->isVisible());
    QVERIFY(width->cleanText().isEmpty());
    QVERIFY(!save->isEnabled());
    for (bool leaveField : {false, true}) {
        width->setFocus();
        QTRY_VERIFY(width->hasFocus());
        width->selectAll();
        QTest::keyClicks(width, "91");
        QCOMPARE(width->cleanText(), "91");
        QVERIFY(!save->isEnabled());
        if (leaveField) {
            tree->setFocus(Qt::MouseFocusReason);
            QTRY_VERIFY(tree->hasFocus());
            QCOMPARE(width->cleanText(), "91");
            QVERIFY(!save->isEnabled());
        }
        page.selectProfile(first);
        QCOMPARE(resolution->currentData().toSize(), QSize(720, 1280));
        page.selectProfile(draft);
        QCOMPARE(width->cleanText(), "91");
        QVERIFY(!save->isEnabled());
    }
    auto *tabs = page.findChild<QTabWidget *>("profileTabs");
    QVERIFY(tabs && tabs->count() > 1);
    tabs->setCurrentIndex(1);
    QVERIFY(!width->isVisible());
    tabs->setCurrentIndex(0);
    QVERIFY(width->isVisible());
    QCOMPARE(width->cleanText(), "91");
    QVERIFY(!save->isEnabled());
    width->setValue(900);
    height->selectAll();
    QTest::keyClick(height, Qt::Key_Backspace);
    QVERIFY(!save->isEnabled());
    height->setValue(1600);
    selectAvd("Tall");
    QCOMPARE(width->cleanText(), "900");
    QCOMPARE(height->cleanText(), "1600");
    QVERIFY(save->isEnabled());
    button(page, "resetProfile")->click();
    button(page, "addProfile")->click();
    QTest::keyClick(resolution, Qt::Key_Down);
    selectAvd("Tall");
    QCOMPARE(resolution->currentData().toSize(), QSize(720, 1600));
    button(page, "resetProfile")->click();
    button(page, "addProfile")->click();
    button(page, "kitSwapResolution")->click();
    selectAvd("Tall");
    QCOMPARE(resolution->currentData().toSize(), QSize(1280, 720));
    button(page, "resetProfile")->click();
    QVERIFY(!page.dirty());
    QVERIFY(manager.remove(first).isEmpty());
    auto snapshotProfile = manager.find("minimal");
    snapshotProfile.options.insert("apps", QVariantMap{});
    page.editDraft(snapshotProfile);
    save->click();
    QVERIFY(!page.dirty());
    condition(page, "location")->click();
    condition(page, "location")->click();
    QVERIFY(!page.dirty());
    QVERIFY(manager.remove(tree->currentItem()->data(0, Qt::UserRole).toString()).isEmpty());
}

void ProfilesPageTest::resolutionPresets()
{
    Lab::ProfileManager manager(Lab::Config::read());
    ProfilesPage page(manager);
    page.resize(1020, 620);
    page.show();
    button(page, "addProfile")->click();
    auto *resolution = picker(page, "kitResolution");
    auto *swap = button(page, "kitSwapResolution");
    auto *dpi = picker(page, "kitDpi");
    auto *save = button(page, "saveProfile");
    auto *tree = page.findChild<QTreeWidget *>("profileList");
    auto *separator = page.findChild<QLabel *>("screenSeparator");
    auto *width = dimension(page, "kitWidth");
    auto *height = dimension(page, "kitHeight");
    QVERIFY(resolution && swap && dpi && save && tree && separator && width && height);
    QVERIFY(!resolution->isEditable());
    QCOMPARE(swap->text(), "⇄");
    const QList<QPair<QSize, QString>> presets{
        {{720, 1280}, "16:9"}, {{720, 1600}, "20:9"}, {{1080, 1920}, "16:9"},
        {{1080, 2340}, "19.5:9"}, {{1080, 2400}, "20:9"}, {{1440, 2560}, "16:9"},
        {{1440, 3200}, "20:9"}
    };
    dpi->setEditText("333");
    for (bool landscape : {false, true}) {
        if (landscape) swap->click();
        QCOMPARE(resolution->count(), presets.size() + 1);
        QCOMPARE(resolution->itemText(presets.size()), "Пользовательское…");
        QVERIFY(!resolution->itemData(presets.size()).isValid());
        for (int i = 0; i < presets.size(); ++i) {
            const auto &[portrait, ratio] = presets.at(i);
            const auto size = landscape ? portrait.transposed() : portrait;
            QCOMPARE(resolution->itemData(i), QVariant(size));
            QCOMPARE(resolution->itemText(i), QString("%1 × %2 · %3").arg(size.width()).arg(size.height()).arg(ratio));
            QTest::keyClick(resolution, i ? Qt::Key_Down : Qt::Key_Home);
            QCOMPARE(resolution->currentData().toSize(), size);
            QVERIFY(!width->isVisible() && !height->isVisible() && !separator->isVisible());
            QCOMPARE(dpi->currentText(), "333");
            QVERIFY(save->isEnabled());
            save->click();
            QVERIFY(!page.dirty());
            const auto id = tree->currentItem()->data(0, Qt::UserRole).toString();
            const auto stored = Lab::ProfileManager(manager.config()).find(id);
            QCOMPARE(QSize(stored.width, stored.height), size);
            QCOMPARE(stored.dpi, 333);
            QCOMPARE(resolution->currentData().toSize(), size);
            swap->click();
            QCOMPARE(resolution->currentData().toSize(), size.transposed());
            QVERIFY(page.dirty() && save->isEnabled());
            swap->click();
            QCOMPARE(resolution->currentData().toSize(), size);
            QVERIFY(!page.dirty() && !save->isEnabled());
        }
    }
    const auto id = tree->currentItem()->data(0, Qt::UserRole).toString();
    page.selectProfile("standard");
    page.selectProfile(id);
    QCOMPARE(resolution->currentData().toSize(), QSize(3200, 1440));
    swap->click();
    button(page, "resetProfile")->click();
    QCOMPARE(resolution->currentData().toSize(), QSize(3200, 1440));
    QVERIFY(!page.dirty());
    QVERIFY(manager.remove(id).isEmpty());
}

void ProfilesPageTest::customResolution()
{
    Lab::ProfileManager manager(Lab::Config::read());
    ProfilesPage page(manager);
    page.resize(1020, 620);
    page.show();
    button(page, "addProfile")->click();
    auto *resolution = picker(page, "kitResolution");
    auto *label = page.findChild<QLabel *>("kitResolutionLabel");
    auto *swap = button(page, "kitSwapResolution");
    auto *save = button(page, "saveProfile");
    auto *tree = page.findChild<QTreeWidget *>("profileList");
    auto *width = dimension(page, "kitWidth");
    auto *height = dimension(page, "kitHeight");
    QVERIFY(resolution && label && swap && save && tree && width && height);
    QCOMPARE(label->buddy(), resolution);
    save->click();
    const auto id = tree->currentItem()->data(0, Qt::UserRole).toString();
    QVERIFY(chooseCustomSize(page));
    QVERIFY(!page.dirty() && !save->isEnabled());
    QCOMPARE(width->cleanText(), "720");
    QCOMPARE(height->cleanText(), "1280");
    height->selectAll();
    QTest::keyClicks(height, "1600"); // Получился готовый вариант, но ввод ещё не завершён.
    QVERIFY(page.dirty() && save->isEnabled());
    QVERIFY(width->isVisible() && height->isVisible() && !resolution->currentData().isValid());
    page.selectProfile("minimal");
    page.selectProfile(id);
    for (bool en : {true, false}) {
        QVERIFY(Lab::setLanguage(en ? "en" : "ru"));
        QTRY_COMPARE(label->text(), en ? "Screen resolution" : "Разрешение экрана");
        QCOMPARE(resolution->accessibleName(), label->text());
        QCOMPARE(swap->accessibleName(), en ? "Swap width and height" : "Поменять ширину и высоту местами");
        QVERIFY(swap->toolTip().isEmpty());
        QCOMPARE(resolution->currentText(), en ? "Custom…" : "Пользовательское…");
        QCOMPARE(width->accessibleName(), en ? "Width, px" : "Ширина, px");
        QCOMPARE(height->accessibleName(), en ? "Height, px" : "Высота, px");
        QVERIFY(width->isVisible() && height->isVisible());
        QCOMPARE(width->cleanText(), "720");
        QCOMPARE(height->cleanText(), "1600");
    }
    width->setValue(912);
    swap->click();
    QCOMPARE(width->cleanText(), "1600");
    QCOMPARE(height->cleanText(), "912");
    QVERIFY(width->isVisible() && height->isVisible());
    save->click();
    QVERIFY(!page.dirty());
    const auto stored = Lab::ProfileManager(manager.config()).find(id);
    QCOMPARE(QSize(stored.width, stored.height), QSize(1600, 912));
    QCOMPARE(stored.dpi, 0);
    page.selectProfile("minimal");
    page.selectProfile(id);
    QCOMPARE(resolution->currentText(), "Пользовательское…");
    QVERIFY(width->isVisible() && height->isVisible());
    QCOMPARE(width->cleanText(), "1600");
    QCOMPARE(height->cleanText(), "912");
    swap->click();
    QCOMPARE(width->cleanText(), "912");
    QCOMPARE(height->cleanText(), "1600");
    swap->click();
    QVERIFY(!page.dirty());
    QTest::keyClick(resolution, Qt::Key_Home);
    QCOMPARE(resolution->currentData().toSize(), QSize(1280, 720));
    QVERIFY(!width->isVisible() && !height->isVisible());
    QVERIFY(chooseCustomSize(page));
    QCOMPARE(width->cleanText(), "1280");
    QCOMPARE(height->cleanText(), "720");
    save->click();
    QCOMPARE(resolution->currentData().toSize(), QSize(1280, 720));
    QVERIFY(!page.dirty() && !width->isVisible() && !height->isVisible());
    QVERIFY(manager.remove(id).isEmpty());
}

void ProfilesPageTest::images()
{
    auto cfg = Lab::Config::read();
    cfg.avd = tmp.filePath("image-devices");
    QVERIFY(QDir().mkpath(cfg.avd + "/DroidPulse_36_AOSP.avd"));
    Lab::ProfileManager manager(cfg);
    ProfilesPage page(manager);
    page.resize(1020, 620);
    page.show();
    page.selectProfile("isolated");
    QVERIFY(!picker(page, "kitVersion"));
    auto *image = picker(page, "kitImage");
    auto *avd = picker(page, "kitAvd");
    auto *status = page.findChild<QLabel *>("kitImageStatus");
    auto *levels = page.findChild<Diagnostics::LogLevelPicker *>("kitLogLevels");
    auto *tree = page.findChild<QTreeWidget *>("profileList");
    auto *save = button(page, "saveProfile");
    QVERIFY(image && avd && status && levels && tree && save);
    QVERIFY(!image->isEnabled());
    QCOMPARE(image->count(), 10);
    QCOMPARE(image->count(), Lab::ImageCatalog::all().size());
    QCOMPARE(image->currentData().toString(), Lab::ImageCatalog::aosp34Id());
    QCOMPARE(image->accessibleName(), "Образ Android");
    for (const auto &entry : Lab::ImageCatalog::all()) {
        const auto row = image->findData(entry.id);
        QVERIFY(row >= 0);
        QCOMPARE(image->itemText(row), entry.label());
    }
    button(page, "cloneProfile")->click();
    QVERIFY(image->isEnabled());
    const auto original = avd->currentText();
    QVERIFY(!page.findChild<QLineEdit *>("kitPackage")->isEnabled());
    QVERIFY(!page.findChild<QTableWidget *>("kitPackages")->isEnabled());
    QVERIFY(!button(page, "addPackage")->isEnabled());
    QVERIFY(page.findChild<QCheckBox *>("kitColdBoot")->isHidden());
    avd->setEditText("Bad Name");
    QCOMPARE(status->text(),"Недопустимое имя AVD");
    QVERIFY(status->accessibleDescription().contains("63"));
    QVERIFY(status->toolTip().isEmpty());
    avd->setEditText(manager.find("minimal").avd);
    QVERIFY(status->text().contains("AVD") && status->accessibleDescription().contains("изолированного"));
    QVERIFY(status->toolTip().isEmpty());
    avd->setEditText(original);
    QVERIFY(chooseCustomSize(page));
    dimension(page, "kitWidth")->setValue(900);
    dimension(page, "kitHeight")->setValue(1600);
    condition(page, "wifi")->setChecked(false);
    levels->setLevels(2 | 16);
    const auto aosp36 = QStringLiteral("system-images;android-36;default;x86_64");
    const auto google36 = QStringLiteral("system-images;android-36;google_apis;x86_64");
    const auto google31 = QStringLiteral("system-images;android-31;google_apis;x86_64");
    image->setCurrentIndex(image->findData(aosp36));
    QCOMPARE(avd->currentText(), "DroidPulse_36_AOSP_2");
    QCOMPARE(status->text(), "Образ отсутствует");
    image->setCurrentIndex(image->findData(google36));
    QCOMPARE(avd->currentText(), "DroidPulse_36_Google");
    avd->setEditText("ChosenGooglePhone");
    image->setCurrentIndex(image->findData(Lab::ImageCatalog::aosp34Id()));
    QCOMPARE(avd->currentText(), original);
    image->setCurrentIndex(image->findData(aosp36));
    QVERIFY(Lab::setLanguage("en"));
    QTRY_COMPARE(status->text(), "Image missing");
    QCOMPARE(avd->currentText(), "DroidPulse_36_AOSP_2");
    QCOMPARE(image->currentData().toString(), aosp36);
    QCOMPARE(image->currentText(), Lab::ImageCatalog::get(aosp36).label());
    QCOMPARE(image->accessibleName(), "Android image");
    image->setCurrentIndex(image->findData(google36));
    QCOMPARE(avd->currentText(), "ChosenGooglePhone");
    image->setCurrentIndex(image->findData(aosp36));
    snapshot(page, "android-16-en");
    QVERIFY(Lab::setLanguage("ru"));
    QTRY_COMPARE(status->text(), "Образ отсутствует");
    snapshot(page, "android-16-ru");
    save->click();
    QVERIFY(!page.dirty());
    const auto id = tree->currentItem()->data(0, Qt::UserRole).toString();
    const auto saved = manager.find(id);
    QCOMPARE(saved.imageId, aosp36);
    QVERIFY(saved.isolated && saved.target(cfg).isIsolated());
    QCOMPARE(saved.width, 900);
    QCOMPARE(saved.height, 1600);
    QCOMPARE(saved.logLevels, 2 | 16);
    QCOMPARE(saved.options.value("wifi"), QVariant(false));
    image->setCurrentIndex(image->findData(google31));
    QCOMPARE(avd->currentText(), "DroidPulse_31_Google");
    save->click();
    QVERIFY(!page.dirty());
    QCOMPARE(manager.find(id).imageId, google31);
    QVERIFY(manager.find(id).isolated);
    QCOMPARE(manager.find("isolated").imageId, Lab::ImageCatalog::aosp34Id());
    QVERIFY(manager.remove(id).isEmpty());
}

void ProfilesPageTest::drafts()
{
    Lab::ProfileManager manager(Lab::Config::read());
    ProfilesPage page(manager);
    page.resize(1020, 620);
    page.show();
    auto source = manager.find("minimal");
    source.options = {{"wifi", false}, {"services", QVariantMap{{"com.google.android.gms", false}}}};
    source.logLevels = 2 | 8 | 32;
    page.editDraft(source);
    auto *tree = page.findChild<QTreeWidget *>("profileList");
    auto *title = page.findChild<QLineEdit *>("kitName");
    auto *shared = page.findChild<QLabel *>("sharedDeviceNote");
    auto *input = page.findChild<QLineEdit *>("kitPackage");
    auto *tabs = page.findChild<QTabWidget *>("profileTabs");
    QVERIFY(tree && title && shared && input && tabs);
    title->setText("Проверка offline");
    QVERIFY(chooseCustomSize(page));
    dimension(page, "kitWidth")->setValue(1092);
    auto *levels = page.findChild<Diagnostics::LogLevelPicker *>("kitLogLevels");
    QVERIFY(levels && condition(page, "mobile") && condition(page, "com.google.android.gms"));
    QCOMPARE(levels->levels(), source.logLevels);
    QVERIFY(!condition(page, "wifi")->isChecked());
    QVERIFY(!condition(page, "com.google.android.gms")->isChecked());
    QVERIFY(condition(page, "mobile")->isChecked());
    condition(page, "mobile")->click();
    tabs->setCurrentIndex(2);
    input->setText("org.example.partial");
    const auto first = tree->currentItem()->data(0, Qt::UserRole).toString();
    QVERIFY(page.dirty());
    QCOMPARE(picker(page, "kitAvd")->currentText(), source.avd);
    QVERIFY(shared->text().contains("Общий AVD"));
    QVERIFY(Lab::setLanguage("en"));
    QVERIFY(UiLab::setTheme(UiLab::Theme::Dark));
    QTRY_COMPARE(button(page, "addProfile")->text(), "Add");
    QCOMPARE(tabs->currentIndex(), 2);
    QCOMPARE(title->text(), "Проверка offline");
    QCOMPARE(dimension(page, "kitWidth")->cleanText(), "1092");
    QVERIFY(!condition(page, "mobile")->isChecked());
    QCOMPARE(condition(page, "mobile")->text(), "Mobile data");
    QCOMPARE(levels->levels(), source.logLevels);
    QCOMPARE(input->text(), "org.example.partial");
    QVERIFY(shared->text().contains("shared"));
    button(page, "addProfile")->click();
    QCOMPARE(tree->topLevelItem(1)->childCount(), 2);
    QVERIFY(picker(page, "kitAvd")->currentText() != source.avd);
    title->setText("Second draft");
    const auto second = tree->currentItem()->data(0, Qt::UserRole).toString();
    page.selectProfile("standard");
    QVERIFY(!title->isEnabled());
    QCOMPARE(title->text(), "Standard");
    page.selectProfile(first);
    QCOMPARE(title->text(), "Проверка offline");
    QCOMPARE(input->text(), "org.example.partial");
    QCOMPARE(dimension(page, "kitWidth")->cleanText(), "1092");
    QVERIFY(!condition(page, "mobile")->isChecked());
    QCOMPARE(levels->levels(), source.logLevels);
    answer(QMessageBox::Cancel);
    QVERIFY(!page.confirmDiscard());
    button(page, "resetProfile")->click();
    QVERIFY(page.dirty());
    page.selectProfile(second);
    QCOMPARE(title->text(), "Second draft");
    button(page, "resetProfile")->click();
    QVERIFY(!page.dirty());
    QVERIFY(page.confirmDiscard());
    QVERIFY(Lab::setLanguage("ru"));
    QVERIFY(UiLab::setTheme(UiLab::Theme::Light));
}

void ProfilesPageTest::layout()
{
    Lab::ProfileManager manager(Lab::Config::read());
    auto shared = manager.find("standard");
    shared.id = "custom";
    shared.uuid.clear();
    shared.title = QString(64, 'W');
    QVERIFY(manager.save(shared).isEmpty());
    LabWindow w;
    w.resize(1150,750);
    w.show();
    w.showPage(5);
    auto *page = w.findChild<ProfilesPage *>();
    QVERIFY(page && page->isVisible());
    auto *tabs = page->findChild<QTabWidget *>("profileTabs");
    auto *title = page->findChild<QLineEdit *>("kitName");
    QVERIFY(title && tabs);
    page->selectProfile("standard");
    QCoreApplication::processEvents();
    QVERIFY(!title->isEnabled());
    auto *tree = page->findChild<QTreeWidget *>("profileList");
    QVERIFY(tree && tree->currentItem());
    QVERIFY(tree->visualItemRect(tree->currentItem()).height() >= tree->fontMetrics().height() + 12);
    auto *details = page->findChild<QLabel *>("sharedDeviceNote");
    QVERIFY(details && details->accessibleDescription().contains(shared.title));
    QVERIFY(details->toolTip().isEmpty());
    QVERIFY(tree->currentItem()->toolTip(0).isEmpty());
    snapshot(w, "ru-built-in");
    QVERIFY(UiLab::setTheme(UiLab::Theme::Dark));
    snapshot(w, "ru-built-in-dark");
    QVERIFY(UiLab::setTheme(UiLab::Theme::Light));
    button(*page, "cloneProfile")->click();
    title->setText("Google Maps");
    picker(*page, "kitAvd")->setEditText(Lab::Config::read().compatibleName);
    picker(*page, "kitCores")->setEditText("4");
    picker(*page, "kitRam")->setEditText("4096");
    picker(*page, "kitDpi")->setEditText("320");
    auto *resolution = picker(*page, "kitResolution");
    QVERIFY(resolution && resolution->findData(QSize(1080, 1920)) >= 0);
    resolution->setCurrentIndex(resolution->findData(QSize(1080, 1920)));
    condition(*page, "location")->setChecked(false);
    condition(*page, "com.google.android.tts")->setChecked(false);
    page->findChild<Diagnostics::LogLevelPicker *>("kitLogLevels")->setLevels(2 | 4 | 16 | 32);
    page->findChild<QLineEdit *>("kitPackage")->setText("org.example.maps");
    button(*page, "addPackage")->click();
    for (const auto &code : {QStringLiteral("en"),QStringLiteral("ru")}) {
        QVERIFY(Lab::setLanguage(code));
        QTRY_COMPARE(button(*page, "activateProfile")->text(), code == "en" ? "Select for launch" : "Выбрать для запуска");
        for (bool dark : {false,true}) {
            QVERIFY(UiLab::setTheme(dark ? UiLab::Theme::Dark : UiLab::Theme::Light));
            for (int i = 0; i < tabs->count(); ++i) {
                tabs->setCurrentIndex(i);
                QCoreApplication::processEvents();
                QCOMPARE(title->text(), "Google Maps");
                QCOMPARE(resolution->currentData().toSize(), QSize(1080, 1920));
                const auto prefix = code + (dark ? "-dark-" : "-light-");
                snapshot(w, prefix + QString::number(i));
                if (i == 0) narrowResolution(w, *page, prefix, dark);
                QVERIFY(w.width() <= 1150 && w.height() <= 750);
                for (auto *scroll : page->findChildren<QScrollArea *>()) {
                    if (!scroll->isVisible()) continue;
                    QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
                    if (i == 1) QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
                }
                for (auto *box : page->findChildren<QCheckBox *>())
                    if (box->isVisible()) QVERIFY2(box->width() >= box->minimumSizeHint().width(),
                                                   qPrintable(box->objectName()));
                for (auto *action : page->findChildren<QPushButton *>())
                    if (action->isVisible()) QVERIFY2(action->width() >= action->minimumSizeHint().width(),
                                                      qPrintable(action->objectName()));
            }
        }
    }
    button(*page, "resetProfile")->click();
    QVERIFY(!page->dirty());
    QVERIFY(manager.remove(shared.uuid).isEmpty());
}

QTEST_MAIN(ProfilesPageTest)
