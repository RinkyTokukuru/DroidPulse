#include "setup/inc/images_test.hpp"

#include "core/inc/localization.hpp"
#include "setup/inc/setup.hpp"
#include "setup/inc/system_image_manager.hpp"
#include "setup/inc/system_images_dialog.hpp"
#include "window/inc/appearance.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QtTest>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using Lab::ImageCatalog;
using Lab::SystemImageManager;

void ImagesTest::file(const QString &path, const QByteArray &data)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    QCOMPARE(file.write(data), data.size());
}

void ImagesTest::image(const Lab::Config &config, const QString &path, int revision, bool managed)
{
    const auto &image = config.image();
    QVERIFY(image.valid());
    for (const auto &name : ImageCatalog::requiredFiles()) file(path + "/" + name, "fixture");
    file(path + "/userdata.img", "userdata");
    file(path + "/data/sub/asset", QByteArray(2048, 'x'));
    file(path + "/source.properties", "AndroidVersion.ApiLevel=" + QByteArray::number(image.apiLevel) +
         "\nSystemImage.TagId=" + image.tag.toUtf8() + "\nSystemImage.Abi=" + image.abi.toUtf8() + "\nPkg.Revision=" +
         QByteArray::number(revision) + "\n");
    if (!managed) return;
    QVERIFY(SystemImageManager::record(path, image));
    // Воспроизводим опись прежней версии программы с тем же путём и старой ревизией.
    QFile receipt(path + "/.droidpulse-image.json");
    QVERIFY(receipt.open(QIODevice::ReadOnly));
    auto data = QJsonDocument::fromJson(receipt.readAll()).object();
    QCOMPARE(data.value("format").toInt(), 1);
    QCOMPARE(data.value("package").toString(), image.target());
    QCOMPARE(data.value("revision").toInt(), image.revision);
    if (revision == image.revision) return;
    receipt.close();
    data["revision"] = revision;
    const auto content = QJsonDocument(data).toJson(QJsonDocument::Compact);
    QVERIFY(receipt.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(receipt.write(content), content.size());
}

void ImagesTest::initTestCase()
{
    QVERIFY(tmp.isValid());
    QVERIFY(qputenv("APKLAB_DATA", tmp.path().toUtf8()));
    QVERIFY(qunsetenv("ANDROID_AVD_HOME"));
    Lab::installTranslations(*qApp);
    UiLab::applyTheme(*qApp);
}

void ImagesTest::init()
{
    const auto root = tmp.filePath(QTest::currentTestFunction());
    QVERIFY(QDir().mkpath(root));
    QVERIFY(qputenv("APKLAB_DATA", root.toUtf8()));
    cfg = {};
    cfg.avd = root + "/avd";
    cfg.sdk = root + "/sdk";
    cfg.imageId = ImageCatalog::aosp34Id();
    QVERIFY(Lab::setLanguage("ru"));
}

void ImagesTest::ownership()
{
    image(cfg, cfg.imageDir(), 2, false);
    auto info = SystemImageManager::inspect(cfg);
    QVERIFY(info.installed && !info.managed && !info.block.isEmpty());
    QCOMPARE(info.revision, 2);
    QVERIFY(!SystemImageManager::remove(cfg).isEmpty());
    auto external = cfg;
    external.sdk = tmp.filePath("external");
    image(external, external.imageDir(), 1);
    QVERIFY(!SystemImageManager::inspect(external).managed);
    QVERIFY(!SystemImageManager::remove(external).isEmpty());
    auto invalid = cfg;
    invalid.imageId = cfg.imageDir();
    QVERIFY(!SystemImageManager::inspect(invalid).block.isEmpty());
    QVERIFY(!SystemImageManager::remove(invalid).isEmpty());
    QVERIFY(QFileInfo::exists(cfg.imageDir() + "/system.img"));
    cfg.imageId = "system-images;android-35;default;x86_64";
    image(cfg, cfg.imageDir(), 2);
    QVERIFY(SystemImageManager::inspect(cfg).managed);
    file(cfg.imageDir() + "/extra.txt", "keep");
    QVERIFY(!SystemImageManager::remove(cfg).isEmpty());
    QVERIFY(QFileInfo::exists(cfg.imageDir() + "/extra.txt"));
    QVERIFY(QFileInfo::exists(external.imageDir() + "/system.img"));
    QVERIFY(QFile::remove(cfg.imageDir() + "/extra.txt"));
    QFile modified(cfg.imageDir() + "/system.img");
    QVERIFY(modified.open(QIODevice::WriteOnly | QIODevice::Append));
    modified.write("new");
    modified.close();
    QVERIFY(!SystemImageManager::remove(cfg).isEmpty());
    QVERIFY(QFileInfo::exists(cfg.imageDir() + "/system.img"));
    cfg.imageId = "system-images;android-36;default;x86_64";
    image(cfg, cfg.imageDir(), 2);
    const auto link = cfg.imageDir() + "/outside.lnk";
    QVERIFY(QFile::link(external.imageDir() + "/system.img", link));
    QVERIFY(!SystemImageManager::remove(cfg).isEmpty());
    QVERIFY(QFileInfo::exists(external.imageDir() + "/system.img"));
}

void ImagesTest::replacement()
{
    const auto dir = cfg.imageDir();
    image(cfg, dir, 2);
    const auto stage = cfg.sdk + "/.apk-lab-sdk-fixture/out/x86_64";
    QVERIFY(!SystemImageManager::replace(cfg, stage).isEmpty());
    QCOMPARE(SystemImageManager::inspect(cfg).revision, 2);
    image(cfg, stage, 4);
    const auto avd = tmp.filePath("external-phone.avd");
    file(cfg.avd + "/test.ini", "path=" + avd.toUtf8() + "\n");
    file(avd + "/config.ini", "image.sysdir.1=system-images\\android-34\\default\\x86_64\\\n");
    QVERIFY(!SystemImageManager::inspect(cfg).device.isEmpty());
    QVERIFY(!SystemImageManager::remove(cfg).isEmpty());
    for (const auto name : {"hardware-qemu.ini.lock", "snapshot.lock.123", "multiinstance.lock.tmp"}) {
        const auto lock = avd + "/" + name;
        file(lock, "busy");
        QVERIFY(!SystemImageManager::inspect(cfg).block.isEmpty());
        QVERIFY(!SystemImageManager::replace(cfg, stage).isEmpty());
        QCOMPARE(SystemImageManager::inspect(cfg).revision, 2);
        QVERIFY(QFile::remove(lock));
    }
    QFile instance(avd + "/multiinstance.lock");
    QVERIFY(QDir().mkdir(instance.fileName()));
    QVERIFY(!SystemImageManager::replace(cfg, stage).isEmpty());
    QVERIFY(QDir().rmdir(instance.fileName()));
#ifdef Q_OS_WIN
    // Установка новой папки не удаётся после переноса предыдущей в резерв.
    const auto locked = CreateFileW(QDir::toNativeSeparators(stage).toStdWString().c_str(), GENERIC_READ,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    QVERIFY(locked != INVALID_HANDLE_VALUE);
    const auto failed = SystemImageManager::replace(cfg, stage);
    CloseHandle(locked);
    QVERIFY(!failed.isEmpty());
    QCOMPARE(SystemImageManager::inspect(cfg).revision, 2);
    QVERIFY(QFileInfo::exists(stage + "/system.img"));
    // У работающего AVD открыт дескриптор. После остановки файл остаётся на месте.
    QVERIFY(instance.open(QIODevice::NewOnly | QIODevice::ReadWrite));
    QVERIFY(!SystemImageManager::inspect(cfg).block.isEmpty());
    QVERIFY(!SystemImageManager::replace(cfg, stage).isEmpty());
    QCOMPARE(SystemImageManager::inspect(cfg).revision, 2);
    instance.close();
    const auto stopped = SystemImageManager::inspect(cfg);
    QCOMPARE(stopped.block, QString{});
    QCOMPARE(stopped.device, "external-phone");
    QVERIFY(!SystemImageManager::remove(cfg).isEmpty());
#endif
    QCOMPARE(SystemImageManager::replace(cfg, stage), QString{});
    QCOMPARE(SystemImageManager::inspect(cfg).revision, 4);
#ifdef Q_OS_WIN
    QVERIFY(instance.exists());
#endif
    QVERIFY(!SystemImageManager::remove(cfg).isEmpty());
    QVERIFY(QFile::remove(cfg.avd + "/test.ini"));
    QCOMPARE(SystemImageManager::remove(cfg), QString{});
    QVERIFY(!QFileInfo::exists(dir));
    QVERIFY(QFileInfo::exists(avd + "/config.ini"));
}

void ImagesTest::deviceLocks()
{
    image(cfg, cfg.imageDir(), 2);
    const auto stage = cfg.sdk + "/.apk-lab-sdk-fixture/out/x86_64";
    image(cfg, stage, 4);
    const auto first = cfg.avd + "/First.avd";
    const auto second = cfg.avd + "/Second.avd";
    for (const auto &avd : {first, second})
        file(avd + "/config.ini", "image.sysdir.1=system-images/android-34/default/x86_64/\n");
#ifdef Q_OS_WIN
    // Указанный в .ini путь отличается от найденного каталога регистром и разделителями.
    file(cfg.avd + "/First.ini", "path=" + QDir::toNativeSeparators(cfg.avd + "/first.avd").toUtf8() + "\n");
    const auto instance = first + "/multiinstance.lock";
    const auto original = tmp.filePath("original.txt");
    file(original, "keep");
    QVERIFY(CreateHardLinkW(instance.toStdWString().c_str(), original.toStdWString().c_str(), nullptr));
    QVERIFY(!SystemImageManager::replace(cfg, stage).isEmpty());
    QVERIFY(QFile::remove(instance));
    QVERIFY(QFileInfo::exists(original));
    file(instance, "idle");
#endif
    const auto busy = second + "/hardware-qemu.ini.lock";
    file(busy, "busy");
    const auto state = SystemImageManager::inspect(cfg);
    QCOMPARE(state.device, "Second");
    QVERIFY(!state.block.isEmpty());
    QVERIFY(!SystemImageManager::replace(cfg, stage).isEmpty());
    QCOMPARE(SystemImageManager::inspect(cfg).revision, 2);
    QVERIFY(QFile::remove(busy));
    QCOMPARE(SystemImageManager::inspect(cfg).block, QString{});
    QCOMPARE(SystemImageManager::replace(cfg, stage), QString{});
    QCOMPARE(SystemImageManager::inspect(cfg).revision, 4);
    QVERIFY(!SystemImageManager::remove(cfg).isEmpty());
}

void ImagesTest::selection()
{
    SystemImagesDialog dialog(cfg);
    auto *table = dialog.findChild<QTableWidget *>("imageTable");
    auto *filter = dialog.findChild<QLineEdit *>("imageFilter");
    auto *details = dialog.findChild<QLabel *>("imageDetails");
    auto *hint = dialog.findChild<QLabel *>("imageHint");
    auto *install = dialog.findChild<QPushButton *>("primary");
    auto *remove = dialog.findChild<QPushButton *>("removeImage");
    auto *refresh = dialog.findChild<QPushButton *>("refreshImages");
    QVERIFY(table && filter && details && hint && install && remove && refresh);
    QVERIFY(table->isSortingEnabled());
    QCOMPARE(table->selectionBehavior(), QAbstractItemView::SelectRows);
    QCOMPARE(table->rowCount(), ImageCatalog::all().size());
    QCOMPARE(table->columnCount(), 7);
    auto idAt = [table](int row) { return table->item(row, 0)->data(Qt::UserRole).toString(); };
    QSet<QString> ids;
    for (int row = 0; row < table->rowCount(); ++row) {
        const auto entry = ImageCatalog::get(idAt(row));
        QVERIFY(entry.valid());
        QCOMPARE(entry.id, ImageCatalog::all().at(row).id);
        ids.insert(entry.id);
        QCOMPARE(table->item(row, 0)->text(), entry.name);
        QCOMPARE(table->item(row, 1)->text(), entry.androidLabel);
        QCOMPARE(table->item(row, 2)->text().toInt(), entry.apiLevel);
        QCOMPARE(table->item(row, 3)->text(), entry.abi);
        QCOMPARE(table->item(row, 4)->text(), "r" + QString::number(entry.revision));
        QVERIFY(table->item(row, 6)->text().contains("Загрузка"));
        for (int col = 0; col < table->columnCount(); ++col)
            QVERIFY(table->item(row, col)->toolTip().isEmpty());
    }
    QCOMPARE(ids.size(), ImageCatalog::all().size());
    for (int column : {2, 4, 6}) {
        table->sortItems(column, Qt::DescendingOrder);
        QCOMPARE(idAt(table->currentRow()), cfg.imageId);
        for (int row = 1; row < table->rowCount(); ++row) {
            const auto above = ImageCatalog::get(idAt(row - 1));
            const auto below = ImageCatalog::get(idAt(row));
            if (column == 2) QVERIFY(above.apiLevel >= below.apiLevel);
            if (column == 4) QVERIFY(above.revision >= below.revision);
            if (column == 6) QVERIFY(above.bytes >= below.bytes);
        }
    }
    filter->setText("  google   aPis   API 34   X86_64 ");
    QCOMPARE(table->rowCount(), 1);
    QVERIFY(!install->isEnabled() && !remove->isEnabled());
    table->setCurrentCell(0, 6);
    QCOMPARE(idAt(0), ImageCatalog::google34Id());
    QVERIFY(install->isEnabled() && !remove->isEnabled());
    QVERIFY(hint->text().isEmpty());
    auto google = cfg;
    google.imageId = idAt(0);
    image(google, google.imageDir(), google.image().revision);
    refresh->click();
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(idAt(table->currentRow()), google.imageId);
    QCOMPARE(table->selectionModel()->selectedRows().size(), 1);
    QCOMPARE(table->horizontalHeader()->sortIndicatorSection(), 6);
    QCOMPARE(table->horizontalHeader()->sortIndicatorOrder(), Qt::DescendingOrder);
    QVERIFY(table->item(0, 6)->text().contains("На диске"));
    QVERIFY(remove->isEnabled());
    filter->setText("unknown image");
    QCOMPARE(table->rowCount(), 0);
    QVERIFY(!install->isEnabled() && !remove->isEnabled());
    QVERIFY(details->text().isEmpty());
    QVERIFY(!hint->text().isEmpty());
    refresh->click();
    QVERIFY(Lab::setLanguage("en"));
    QTRY_COMPARE(table->rowCount(), 0);
    QVERIFY(!install->isEnabled() && !remove->isEnabled());
    filter->clear();
    QCOMPARE(idAt(table->currentRow()), google.imageId);
    QVERIFY(details->text().contains(google.image().label()));
    QVERIFY(remove->isEnabled());
    table->clearSelection();
    QVERIFY(!install->isEnabled() && !remove->isEnabled());
    QVERIFY(details->text().isEmpty());
    QVERIFY(hint->text().isEmpty());
}

void ImagesTest::dialog()
{
    image(cfg, cfg.imageDir(), 2);
    auto other = cfg;
    other.imageId = "system-images;android-35;google_apis;x86_64";
    image(other, other.imageDir(), 9);
    SystemImagesDialog dialog(cfg);
    dialog.show();
    auto *table = dialog.findChild<QTableWidget *>("imageTable");
    auto *install = dialog.findChild<QPushButton *>("primary");
    auto *remove = dialog.findChild<QPushButton *>("removeImage");
    QVERIFY(table && install && remove);
    const auto rowOf = [table](const QString &id) {
        for (int row = 0; row < table->rowCount(); ++row)
            if (table->item(row, 0)->data(Qt::UserRole).toString() == id) return row;
        return -1;
    };
    QCOMPARE(table->currentRow(), rowOf(cfg.imageId));
    QVERIFY(install->isEnabled() && remove->isEnabled());
    QCOMPARE(install->text(), "Обновить образ");
    const auto capture = [&](const QString &name) {
        const auto root = qEnvironmentVariable("DROIDPULSE_IMAGES_VIEWS");
        if (root.isEmpty()) return;
        QTest::qWait(100);
        QVERIFY(dialog.grab().save(QDir(root).filePath("images-" + name + ".png")));
    };
    QVERIFY(UiLab::setTheme(UiLab::Theme::Light));
    capture("ru-light");
    QVERIFY(UiLab::setTheme(UiLab::Theme::Dark));
    capture("ru-dark");
    table->sortItems(4, Qt::DescendingOrder);
    QCOMPARE(table->currentRow(), rowOf(cfg.imageId));
    bool consentShown = false;
    QTimer::singleShot(0, [&] {
        auto *setup = QApplication::activeModalWidget();
        QVERIFY(setup);
        const auto close = qScopeGuard([&] { setup->close(); });
        QVERIFY(!setup->findChild<QComboBox *>("androidMode"));
        auto *platform = setup->findChild<QLabel *>("platform");
        auto *consent = setup->findChild<QCheckBox *>("licenseConsent");
        auto *start = setup->findChild<QPushButton *>("primary");
        QVERIFY(platform && consent && start);
        QVERIFY(platform->text().contains("API 34") && platform->text().contains("AOSP"));
        QVERIFY(!consent->isChecked() && !start->isEnabled());
        QCOMPARE(start->text(), "Скачать и обновить");
        consent->setChecked(true);
        QVERIFY(start->isEnabled());
        consentShown = true;
    });
    install->click();
    QVERIFY(consentShown);
    QCOMPARE(SystemImageManager::inspect(cfg).revision, 2);
    const QString another = "system-images;android-36;google_apis;x86_64";
    table->setCurrentCell(rowOf(another), 2);
    QVERIFY(!remove->isEnabled());
    QVERIFY(install->isEnabled());
    QVERIFY(Lab::setLanguage("en"));
    QTRY_COMPARE(install->text(), "Install");
    QCOMPARE(table->horizontalHeaderItem(0)->text(), "Image");
    QCOMPARE(table->horizontalHeaderItem(3)->text(), "Architecture");
    QCOMPARE(table->horizontalHeaderItem(4)->text(), "Revision");
    QCOMPARE(table->horizontalHeaderItem(6)->text(), "Size");
    QCOMPARE(table->currentRow(), rowOf(another));
    capture("en-dark");
    QVERIFY(UiLab::setTheme(UiLab::Theme::Light));
    capture("en-light");
    bool installShown = false;
    QTimer::singleShot(0, [&] {
        auto *setup = QApplication::activeModalWidget();
        QVERIFY(setup);
        const auto close = qScopeGuard([&] { setup->close(); });
        const auto target = setup->findChild<QLabel *>("platform")->text();
        QVERIFY(target.contains("API 36") && target.contains("Google APIs"));
        QVERIFY(!setup->findChild<QPushButton *>("primary")->isEnabled());
        installShown = true;
    });
    install->click();
    QVERIFY(installShown);
    table->setCurrentCell(rowOf(cfg.imageId), 5);
    const auto answer = [&](QMessageBox::StandardButton choice) {
        QTimer::singleShot(0, &dialog, [&,choice] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(box && box->button(choice));
            const auto text = box->text();
            if (choice == QMessageBox::Yes) table->selectRow(rowOf(other.imageId));
            box->button(choice)->click();
            QVERIFY(text.contains(cfg.image().label()));
        });
        remove->click();
    };
    answer(QMessageBox::Cancel);
    QVERIFY(SystemImageManager::inspect(cfg).managed);
    answer(QMessageBox::Yes);
    QVERIFY(!SystemImageManager::inspect(cfg).present);
    QVERIFY(SystemImageManager::inspect(other).managed);
    QCOMPARE(table->currentRow(), rowOf(other.imageId));
}

QTEST_MAIN(ImagesTest)
