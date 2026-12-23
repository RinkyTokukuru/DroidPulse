#include "window/inc/profiles_page.hpp"
#include "android/inc/android_parsers.hpp"
#include "android/inc/hardware_limits.hpp"
#include "android/inc/packages.hpp"
#include "profiles/inc/profile_manager.hpp"
#include "profiles/inc/profile_validator.hpp"
#include "window/inc/appearance.hpp"
#include "window/inc/profile_labels.hpp"
#include "ui_profiles.h"

#include <QDir>
#include <QEvent>
#include <QRegularExpressionValidator>
#include <QMessageBox>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QTimer>
#include <QUuid>
#include <utility>

using Lab::Profile;
namespace Limits = Lab::Android::HardwareLimits;
namespace Packages = Lab::Android::Packages;

namespace {
constexpr struct { QSize portrait; double ratio; } screenPresets[] = {
    {{720, 1280}, 16}, {{720, 1600}, 20}, {{1080, 1920}, 16},
    {{1080, 2340}, 19.5}, {{1080, 2400}, 20}, {{1440, 2560}, 16}, {{1440, 3200}, 20}
};

QString displayName(const Profile &p)
{
    return p.editable() ? p.title : Profile::builtinTitle(p.id);
}

QString treeLabel(const Profile &p, bool modified, bool preferred)
{
    auto title = displayName(p).trimmed();
    if (title.isEmpty()) title = ProfilesPage::tr("Без названия");
    return (preferred ? QStringLiteral("★  ") : QString{}) + title + (modified ? QStringLiteral("  •") : QString{});
}

void translatePackageSwitch(QComboBox *box)
{
    box->setItemText(0, ProfilesPage::tr("Без изменений"));
    box->setItemText(1, ProfilesPage::tr("Вкл."));
    box->setItemText(2, ProfilesPage::tr("Выкл."));
}

void setNumber(QComboBox *box, int value)
{
    const int i = box->findData(value);
    box->setCurrentIndex(i);
    box->setEditText(i >= 0 ? box->itemText(i) : value > 0 ? QString::number(value) : QString{});
}

void setDimension(QSpinBox *box, int value)
{
    if (!value) box->clear();
    else if (value < box->minimum() || value > box->maximum())
        box->findChild<QLineEdit *>()->setText(QString::number(value)); // Незавершённый ввод в черновике.
    else box->setValue(value);
}

bool sameValues(const Profile &p, const Profile &q)
{
    // У снимка из «Среды» пустой список приложений может быть записан явно.
    const auto options = [](QVariantMap values) {
        if (values.value("apps") == QVariantMap{}) values.remove("apps");
        return values;
    };
    return p.title == q.title && p.avd == q.avd && p.imageId == q.imageId &&
           p.isolated == q.isolated && options(p.options) == options(q.options) &&
           p.cores == q.cores && p.ramMiB == q.ramMiB && p.width == q.width && p.height == q.height &&
           p.dpi == q.dpi && p.coldBoot == q.coldBoot && p.logLevels == q.logLevels;
}
}

ProfilesPage::ProfilesPage(Lab::ProfileManager &owner, QWidget *parent)
    : QWidget(parent), ui(std::make_unique<Ui::ProfilesPage>()), manager(owner)
{
    ui->setupUi(this);
    for (const auto &image : Lab::ImageCatalog::all())
        ui->kitImage->addItem(image.label(), image.id);
    ui->profileList->setTextElideMode(Qt::ElideRight);
    ui->profileList->setUniformRowHeights(true);
    ui->profileList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui->kitPackages->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui->kitPackages->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    ui->kitPackages->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    ui->kitPackages->setColumnWidth(1, 190);
    ui->kitPackages->verticalHeader()->hide();
    ui->kitPackages->verticalHeader()->setDefaultSectionSize(39);
    UiLab::setButtonIcon(ui->saveProfile, "save");

    const auto number = [this](QComboBox *box, std::initializer_list<int> values) {
        for (auto v : values) box->addItem(v == 0 ? tr("Авто") : QString::number(v), v);
        box->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9]{0,5}"), box));
        connect(box, &QComboBox::currentTextChanged, this, &ProfilesPage::changed);
    };
    number(ui->kitCores, {0, Limits::minCores, 2, 4, 6, Limits::maxCores});
    number(ui->kitRam, {0, Limits::minRamMiB, 2048, 3072, 4096, 6144, Limits::maxRamMiB});
    number(ui->kitDpi, {0, 160, 240, 320, 420, 480, 560, Limits::maxDpi});
    UiLab::setRole(ui->kitSwapResolution, "iconButton");
    connect(ui->kitResolution, &QComboBox::currentIndexChanged, this, [this] {
        const auto preset = ui->kitResolution->currentData();
        if (!preset.isValid()) {
            const auto p = selected();
            showResolution({p.width, p.height}, true);
            // Сначала сетка должна выделить место для открывшейся строки.
            QTimer::singleShot(0, this, [this, key = current] {
                auto *width = ui->kitWidth;
                if (current != key || !width->isVisible()) return;
                // У QSpinBox область курсора меньше поля. Показываем всю строку.
                const auto center = width->mapTo(ui->profileDeviceContent, width->rect().center());
                ui->profileDeviceScroll->ensureVisible(center.x(), center.y(), 0, width->height() / 2 + 8);
            });
            return;
        }
        setScreenSize(preset.toSize());
        changed();
    });
    connect(ui->kitSwapResolution, &QPushButton::clicked, this, [this] {
        const auto p = selected();
        setScreenSize({p.height, p.width}, manualScreen.contains(current));
        changed();
    });
    ui->profileDeviceContent->installEventFilter(this);
    for (auto *box : {ui->kitWidth, ui->kitHeight}) {
        box->setRange(Limits::minDimension, Limits::maxDimension);
        connect(box, &QSpinBox::valueChanged, this, &ProfilesPage::changed);
        // valueChanged не сообщит о пустом поле во время ручного ввода.
        connect(box->findChild<QLineEdit *>(), &QLineEdit::textChanged, this, &ProfilesPage::changed);
        connect(box, &QSpinBox::editingFinished, this, &ProfilesPage::restoreScreenInput);
    }
    const auto keys = QStringList{"wifi", "mobile", "location"} + Packages::services();
    int rows[] = {0, 0};
    for (const auto &key : keys) {
        const int group = key.startsWith("com.google.") ? 1 : 0;
        const int row = rows[group]++;
        auto *box = new QCheckBox(this);
        box->setObjectName("kitSwitch_" + key);
        if (key.contains('.')) box->setAccessibleDescription(key);
        connect(box, &QCheckBox::toggled, this, &ProfilesPage::changed);
        switches.append({key, box});
        ui->servicesGrid->addWidget(box, row, group);
    }
    translateOptions();

    connect(&manager, &Lab::ProfileManager::profilesChanged, this, [this] {
        if (!filling) rebuild(current);
    });
    connect(ui->profileList, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        const auto key = item ? item->data(0, Qt::UserRole).toString() : QString{};
        if (!key.isEmpty() && key != current) showProfile(key);
    });
    connect(ui->kitName, &QLineEdit::textChanged, this, &ProfilesPage::changed);
    connect(ui->kitAvd, &QComboBox::currentTextChanged, this, &ProfilesPage::changed);
    connect(ui->kitImage, &QComboBox::currentIndexChanged, this, &ProfilesPage::imageChanged);
    connect(ui->kitAvd, &QComboBox::activated, this, &ProfilesPage::suggestScreenSize);
    connect(ui->kitAvd->lineEdit(), &QLineEdit::editingFinished, this, &ProfilesPage::suggestScreenSize);
    connect(ui->kitLogLevels, &Diagnostics::LogLevelPicker::levelsChanged, this, &ProfilesPage::changed);
    connect(ui->kitColdBoot, &QCheckBox::toggled, this, &ProfilesPage::changed);
    connect(ui->newAvd, &QPushButton::clicked, this, [this] {
        ui->kitAvd->setEditText(freeAvd(selected()));
        suggestScreenSize();
        ui->kitAvd->lineEdit()->selectAll();
        ui->kitAvd->setFocus();
    });
    connect(ui->addProfile, &QPushButton::clicked, this, [this] {
        Profile p;
        p.title = tr("Новый профиль");
        create(p, true);
        followScreen.insert(current);
    });
    connect(ui->cloneProfile, &QPushButton::clicked, this, [this] {
        auto p = selected();
        p.title = tr("Копия — %1").arg(displayName(p));
        create(p, true);
    });
    connect(ui->saveProfile, &QPushButton::clicked, this, &ProfilesPage::save);
    connect(ui->resetProfile, &QPushButton::clicked, this, &ProfilesPage::reset);
    connect(ui->removeProfile, &QPushButton::clicked, this, &ProfilesPage::remove);
    connect(ui->defaultProfile, &QPushButton::clicked, this, [this] {
        const auto error = manager.setDefault(current);
        report(error.isEmpty() ? tr("Профиль выбран по умолчанию.") : error, !error.isEmpty());
    });
    connect(ui->checkProfile, &QPushButton::clicked, this, [this] {
        const auto p = selected();
        auto error = manager.validate(p);
        if (error.isEmpty()) {
            const auto issue = p.target(manager.config()).profileError();
            if (!issue.isEmpty()) error = tr("Профиль можно сохранить. Для запуска требуется настройка. %1").arg(issue);
        }
        report(error.isEmpty() ? tr("Параметры профиля и компоненты Android проверены.") : error, !error.isEmpty());
    });
    connect(ui->activateProfile, &QPushButton::clicked, this, [this] {
        if (locked || drafts.contains(current)) return;
        const auto error = manager.validate(selected());
        if (!error.isEmpty()) return report(error, true);
        emit activationRequested(current);
    });
    connect(ui->kitPackage, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (filling) return;
        if (text.isEmpty()) packageInputs.remove(current);
        else packageInputs.insert(current, text);
        changed();
    });
    connect(ui->kitPackage, &QLineEdit::returnPressed, ui->addPackage, &QPushButton::click);
    connect(ui->addPackage, &QPushButton::clicked, this, [this] {
        const auto name = ui->kitPackage->text().trimmed();
        if (!AndroidParsers::validPackage(name) || Packages::services().contains(name))
            return report(tr("Введите идентификатор стороннего приложения."), true);
        for (int row = 0; row < ui->kitPackages->rowCount(); ++row) {
            if (ui->kitPackages->item(row, 0)->text() == name) {
                ui->kitPackages->selectRow(row);
                return report(tr("Пакет уже добавлен."), true);
            }
        }
        addPackage(name, true);
        ui->kitPackages->selectRow(ui->kitPackages->rowCount() - 1);
        ui->kitPackage->clear();
    });
    connect(ui->removePackage, &QPushButton::clicked, this, [this] {
        ui->kitPackages->removeRow(ui->kitPackages->currentRow());
        changed();
    });
    connect(ui->kitPackages, &QTableWidget::itemSelectionChanged, this, [this] {
        ui->removePackage->setEnabled(ui->kitPackages->isEnabled() && ui->kitPackages->currentRow() >= 0);
    });
    rebuild(manager.defaultId());
}

ProfilesPage::~ProfilesPage() = default;

void ProfilesPage::addPackage(const QString &name, const QVariant &value)
{
    const int row = ui->kitPackages->rowCount();
    ui->kitPackages->insertRow(row);
    ui->kitPackages->setItem(row, 0, new QTableWidgetItem(name));
    auto *box = new QComboBox(this);
    box->setObjectName("kitSwitch_" + name);
    box->setAccessibleName(name);
    box->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    box->setMinimumWidth(148);
    box->addItem(QString{});
    box->addItem(QString{}, true);
    box->addItem(QString{}, false);
    translatePackageSwitch(box);
    box->setCurrentIndex(box->findData(value));
    connect(box, &QComboBox::currentIndexChanged, this, &ProfilesPage::changed);
    ui->kitPackages->setCellWidget(row, 1, box);
}

void ProfilesPage::translateOptions()
{
    if (const int count = ui->kitResolution->count())
        ui->kitResolution->setItemText(count - 1, tr("Пользовательское…"));
    for (const auto &[key, box] : std::as_const(switches)) box->setText(UiLab::serviceTitle(key));
    for (int row = 0; row < ui->kitPackages->rowCount(); ++row)
        translatePackageSwitch(qobject_cast<QComboBox *>(ui->kitPackages->cellWidget(row, 1)));
    for (auto *box : {ui->kitCores, ui->kitRam, ui->kitDpi}) {
        const auto number = box->currentText().toInt();
        box->setItemText(0, tr("Авто"));
        box->lineEdit()->setPlaceholderText(tr("Авто"));
        if (number > 0 && box->currentText().toInt() != number) setNumber(box, number);
    }
}

void ProfilesPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::LanguageChange) return;
    const QScopedValueRollback guard(filling, true);
    ui->retranslateUi(this);
    translateOptions();
    rebuild(current);
}

void ProfilesPage::setLocked(bool value)
{
    if (locked == value) return;
    locked = value;
    refresh();
}

bool ProfilesPage::dirty() const
{
    return !drafts.isEmpty();
}

bool ProfilesPage::confirmDiscard()
{
    return !dirty() || QMessageBox::question(this, tr("Несохранённые профили"),
        tr("Есть изменения в профилях. Закрыть окно без сохранения?"),
        QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Discard;
}

Profile ProfilesPage::selected() const
{
    const auto it = drafts.constFind(current);
    return it != drafts.cend() ? *it : manager.find(current);
}

void ProfilesPage::rebuild(const QString &preferred)
{
    const QScopedValueRollback guard(filling, true);
    const QSignalBlocker block(ui->profileList);
    ui->profileList->clear();
    const auto group = [this](const QString &title) {
        auto *item = new QTreeWidgetItem(ui->profileList, {title});
        item->setFlags(Qt::ItemIsEnabled);
        // При первом открытии дерево может измерить первую строку до применения QSS.
        // Её высоту Qt использует и для остальных строк при uniformRowHeights.
        item->setSizeHint(0, QSize(180, qMax(36, ui->profileList->fontMetrics().height() + 16)));
        auto font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
        item->setExpanded(true);
        return item;
    };
    auto *builtins = group(tr("Встроенные"));
    auto *custom = group(tr("Мои профили"));
    QTreeWidgetItem *next = nullptr, *fallback = nullptr;
    const auto defaultId = manager.defaultId();
    auto add = [&](const QString &key, const Profile &p) {
        auto *entry = new QTreeWidgetItem(p.editable() ? custom : builtins);
        entry->setData(0, Qt::UserRole, key);
        entry->setText(0, treeLabel(p, drafts.contains(key), key == defaultId));
        entry->setData(0, Qt::AccessibleDescriptionRole, p.avd);
        if (key == preferred) next = entry;
        if (!fallback || key == defaultId) fallback = entry;
    };
    QSet<QString> stored;
    for (const auto &p : manager.profiles()) {
        if (p.id == "current" || p.id == "history") continue;
        stored.insert(p.uuid);
        add(p.uuid, drafts.value(p.uuid, p));
    }
    for (auto it = drafts.begin(); it != drafts.end(); ++it) {
        if (stored.contains(it.key())) continue;
        // Если запись удалена извне, черновик всё ещё можно сохранить как новый.
        it->uuid.clear();
        add(it.key(), *it);
    }
    if (!next) next = fallback;
    if (!next) return;
    ui->profileList->setCurrentItem(next);
    const auto key = next->data(0, Qt::UserRole).toString();
    if (key == current && drafts.contains(key)) {
        refresh();
        return;
    }
    showProfile(key);
}

void ProfilesPage::selectProfile(const QString &uuid)
{
    for (int i = 0; i < ui->profileList->topLevelItemCount(); ++i) {
        auto *parent = ui->profileList->topLevelItem(i);
        for (int row = 0; row < parent->childCount(); ++row) {
            auto *item = parent->child(row);
            if (item->data(0, Qt::UserRole).toString() != uuid) continue;
            ui->profileList->setCurrentItem(item);
            return;
        }
    }
}

void ProfilesPage::reloadDevices()
{
    const auto cfg = manager.config();
    QStringList names;
    const auto profiles = manager.profiles();
    auto candidate = selected();
    candidate.imageId = ui->kitImage->currentData().toString();
    for (const auto &p : profiles)
        if (!p.avd.isEmpty() && p.imageId == candidate.imageId) names.append(p.avd);
    const auto files = QDir(cfg.avd).entryList({"*.ini"}, QDir::Files, QDir::Name);
    for (const auto &file : files) names.append(file.chopped(4));
    names.removeDuplicates();
    names.removeIf([&](const QString &name) {
        candidate.avd = name;
        return !Lab::ProfileValidator::avdError(candidate, cfg, profiles).isEmpty();
    });
    ui->kitAvd->clear();
    ui->kitAvd->addItems(names);
}

void ProfilesPage::showProfile(const QString &key)
{
    const QScopedValueRollback guard(filling, true);
    if (key != current && !drafts.contains(current)) manualScreen.remove(current);
    current = key;
    const auto p = selected();
    ui->kitName->setText(displayName(p));
    ui->kitImage->setCurrentIndex(ui->kitImage->findData(p.imageId));
    reloadDevices();
    ui->kitAvd->setEditText(p.avd);
    setNumber(ui->kitCores, p.cores);
    setNumber(ui->kitRam, p.ramMiB);
    setNumber(ui->kitDpi, p.dpi);
    setScreenSize({p.width, p.height}, manualScreen.contains(key));
    ui->kitColdBoot->setChecked(p.coldBoot);
    ui->kitLogLevels->setLevels(p.logLevels);
    const auto services = p.options.value("services").toMap();
    for (const auto &item : std::as_const(switches)) {
        const auto value = item.key.contains('.') ? services.value(item.key) : p.options.value(item.key);
        item.box->setChecked(!value.isValid() || value.toBool());
    }
    ui->kitPackage->setText(packageInputs.value(current));
    ui->kitPackages->setRowCount(0);
    const auto apps = p.options.value("apps").toMap();
    for (auto it = apps.cbegin(); it != apps.cend(); ++it) addPackage(it.key(), *it);
    for (auto *tab : {ui->profileDeviceContent, ui->profileConditionsContent})
        tab->setEnabled(p.editable());
    refresh();
}

QString ProfilesPage::freeAvd(const Profile &p) const
{
    QSet<QString> used;
    for (const auto &p : manager.profiles()) used.insert(p.avd.toLower());
    for (const auto &p : std::as_const(drafts)) used.insert(p.avd.toLower());
    const QDir folder(manager.config().avd);
    const auto &image = p.image();
    const auto prefix = QStringLiteral("DroidPulse_%1_%2").arg(image.apiLevel).arg(image.name.section(' ', 0, 0));
    for (int i = 1; ; ++i) {
        const auto name = i == 1 ? prefix : prefix + "_" + QString::number(i);
        if (!used.contains(name.toLower()) && !folder.exists(name + ".ini") && !folder.exists(name + ".avd"))
            return name;
    }
}

void ProfilesPage::imageChanged()
{
    if (filling) return;
    auto p = selected();
    if (!p.editable()) return;
    auto &choices = avdChoices[current];
    choices.insert(p.imageId, p.avd);
    p.imageId = ui->kitImage->currentData().toString();
    const auto name = choices.contains(p.imageId) ? choices.value(p.imageId) : freeAvd(p);
    {
        const QSignalBlocker block(ui->kitAvd);
        reloadDevices();
        ui->kitAvd->setEditText(name);
    }
    changed();
    suggestScreenSize();
}

void ProfilesPage::create(Profile p, bool independent)
{
    p.id = "custom";
    p.uuid.clear();
    if (independent || p.avd.isEmpty()) p.avd = freeAvd(p);
    if (p.target(manager.config()).isIsolated()) p.options.remove("apps");
    p.applyDefaults(manager.config());
    QSet<QString> titles;
    for (const auto &saved : manager.profiles()) titles.insert(displayName(saved).toCaseFolded());
    for (const auto &draft : std::as_const(drafts)) titles.insert(draft.title.toCaseFolded());
    const auto title = p.title.trimmed().isEmpty() ? tr("Новый профиль") : p.title.trimmed().left(64);
    p.title = title;
    for (int i = 2; titles.contains(p.title.toCaseFolded()) || Profile::reservedTitle(p.title); ++i) {
        const auto suffix = " " + QString::number(i);
        p.title = title.left(64 - suffix.size()) + suffix;
    }
    const auto key = QUuid::createUuid().toString(QUuid::WithoutBraces);
    drafts.insert(key, p);
    rebuild(key);
    ui->profileTabs->setCurrentIndex(0);
    ui->kitName->setFocus();
    ui->kitName->selectAll();
}

void ProfilesPage::editDraft(const Profile &p)
{
    create(p, false);
}

void ProfilesPage::suggestScreenSize()
{
    if (filling || !followScreen.contains(current)) return;
    const QScopedValueRollback guard(filling, true);
    auto &p = drafts[current];
    const auto size = p.target(manager.config()).screenSize();
    p.width = size.width();
    p.height = size.height();
    setScreenSize(size);
    refresh();
}

void ProfilesPage::setScreenSize(QSize size, bool manual)
{
    const QScopedValueRollback guard(filling, true);
    // При показе QSpinBox восстанавливает последнее допустимое число.
    // Введённую часть размера из черновика возвращаем после показа.
    showResolution(size, manual);
    setDimension(ui->kitWidth, size.width());
    setDimension(ui->kitHeight, size.height());
}

bool ProfilesPage::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->profileDeviceContent && event->type() == QEvent::Show)
        restoreScreenInput();
    return QWidget::eventFilter(watched, event);
}

void ProfilesPage::restoreScreenInput()
{
    // При показе вкладки и потере фокуса Qt подставляет прежнее допустимое число.
    if (filling || !manualScreen.contains(current)) return;
    const auto p = selected();
    const QScopedValueRollback guard(filling, true);
    if (p.width < ui->kitWidth->minimum()) setDimension(ui->kitWidth, p.width);
    if (p.height < ui->kitHeight->minimum()) setDimension(ui->kitHeight, p.height);
}

void ProfilesPage::showResolution(QSize size, bool manual)
{
    auto *box = ui->kitResolution;
    const QSignalBlocker block(box);
    const auto first = box->itemData(0).toSize();
    const bool landscape = size.width() > size.height();
    if (!box->count() || (first.width() > first.height()) != landscape) {
        box->clear();
        for (const auto &[portrait, ratio] : screenPresets) {
            const auto preset = landscape ? portrait.transposed() : portrait;
            box->addItem(QStringLiteral("%1 × %2 · %3:9").arg(preset.width()).arg(preset.height()).arg(ratio), preset);
        }
        box->addItem(tr("Пользовательское…"));
    }
    const int index = manual ? -1 : box->findData(size);
    box->setCurrentIndex(index < 0 ? box->count() - 1 : index);
    if (index < 0) manualScreen.insert(current);
    else manualScreen.remove(current);
    ui->kitWidth->setVisible(index < 0);
    ui->screenSeparator->setVisible(index < 0);
    ui->kitHeight->setVisible(index < 0);
}

void ProfilesPage::changed()
{
    if (filling) return;
    auto p = selected();
    if (!p.editable()) return;
    p.title = ui->kitName->text();
    p.avd = ui->kitAvd->currentText().trimmed();
    p.imageId = ui->kitImage->currentData().toString();
    p.cores = ui->kitCores->currentText().toInt();
    p.ramMiB = ui->kitRam->currentText().toInt();
    const int width = ui->kitWidth->cleanText().toInt();
    const int height = ui->kitHeight->cleanText().toInt();
    if (p.width != width || p.height != height) {
        followScreen.remove(current);
        const QSize size(width, height);
        if (ui->kitResolution->currentData().toSize() != size) showResolution(size, true);
    }
    p.width = width;
    p.height = height;
    p.dpi = ui->kitDpi->currentText().toInt();
    p.coldBoot = ui->kitColdBoot->isChecked();
    p.logLevels = ui->kitLogLevels->levels();
    p.options.clear();
    QVariantMap services, apps;
    for (const auto &[key, box] : std::as_const(switches))
        (key.contains('.') ? services : p.options).insert(key, box->isChecked());
    for (int row = 0; row < ui->kitPackages->rowCount(); ++row) {
        auto *box = qobject_cast<QComboBox *>(ui->kitPackages->cellWidget(row, 1));
        if (box->currentData().isValid()) apps.insert(ui->kitPackages->item(row, 0)->text(), box->currentData());
    }
    if (!services.isEmpty()) p.options.insert("services", services);
    if (!apps.isEmpty()) p.options.insert("apps", apps);
    if (!p.uuid.isEmpty() && !packageInputs.contains(current) && sameValues(p, manager.find(p.uuid)))
        drafts.remove(current);
    else drafts.insert(current, p);
    if (auto *entry = ui->profileList->currentItem(); entry && entry->data(0, Qt::UserRole).toString() == current) {
        entry->setText(0, treeLabel(p, drafts.contains(current), current == manager.defaultId()));
        entry->setData(0, Qt::AccessibleDescriptionRole, p.avd);
    }
    refresh();
}

void ProfilesPage::refreshImageStatus()
{
    const auto p = selected();
    const auto cfg = p.target(manager.config());
    ui->kitImage->setAccessibleDescription(p.imageId);
    const auto error = Lab::ProfileValidator::avdError(p, manager.config(), manager.profiles());
    if (!error.isEmpty()) {
        ui->kitImageStatus->setText(Lab::Config::validAvdName(p.avd) ? tr("Конфликт AVD") : tr("Недопустимое имя AVD"));
        ui->kitImageStatus->setAccessibleDescription(error);
        report(error, true);
        return;
    }
    ui->kitImageStatus->setText(cfg.imageInstalled() ? tr("Образ установлен") :
        tr("Образ отсутствует"));
    ui->kitImageStatus->setAccessibleDescription(QDir::toNativeSeparators(cfg.imageDir()));
}

void ProfilesPage::refresh()
{
    const auto p = selected();
    const bool modified = drafts.contains(current);
    const bool writable = manager.error().isEmpty();
    const bool pending = !ui->kitPackage->text().isEmpty();
    const bool sized = Limits::validDimension(p.width) && Limits::validDimension(p.height);
    const bool isolated = p.target(manager.config()).isIsolated();
    const bool packages = p.editable() && !isolated;
    UiLab::setRole(ui->saveProfile, modified ? "primary" : "");
    UiLab::setRole(ui->activateProfile, modified ? "" : "primary");
    ui->saveProfile->setEnabled(modified && writable && !pending && sized);
    ui->resetProfile->setEnabled(modified);
    ui->removeProfile->setEnabled(p.editable() && !p.uuid.isEmpty() && writable);
    ui->defaultProfile->setEnabled(!modified && !p.uuid.isEmpty() && writable &&
                                   (!manager.hasDefault() || manager.defaultId() != current));
    ui->activateProfile->setEnabled(!modified && !locked && !p.uuid.isEmpty());
    ui->kitColdBoot->setVisible(!isolated);
    ui->kitPackage->setEnabled(packages || pending);
    ui->kitPackages->setEnabled(packages);
    ui->removePackage->setEnabled(packages && ui->kitPackages->currentRow() >= 0);
    ui->addPackage->setEnabled(packages && pending);
    ui->profilePackagesNote->setText(isolated
        ? tr("Дополнительные APK недоступны. Ранее сохранённые правила не применяются.") : QString());
    ui->profilePackagesNote->setVisible(isolated);
    ui->profileHint->setText(isolated
        ? tr("Изолированный профиль. Изменения на устройстве не сохраняются при закрытии эмулятора.") : QString());
    ui->profileHint->setVisible(isolated);
    QStringList shared;
    for (const auto &other : manager.profiles()) {
        if (other.id == "current" || other.uuid == p.uuid || other.avd.compare(p.avd, Qt::CaseInsensitive)) continue;
        shared.append(displayName(other));
    }
    ui->sharedDeviceNote->setAccessibleDescription(shared.join("\n"));
    ui->sharedDeviceNote->setVisible(!shared.isEmpty());
    if (shared.isEmpty()) {
        ui->sharedDeviceNote->clear();
    } else {
        const auto first = ui->sharedDeviceNote->fontMetrics().elidedText(shared.first(), Qt::ElideRight, 220);
        const auto names = shared.size() == 1 ? tr("«%1»").arg(first) : tr("«%1» и ещё %2").arg(first).arg(shared.size() - 1);
        ui->sharedDeviceNote->setText(tr("Общий AVD — %1. Приложения, данные и оборудование общие.").arg(names));
    }
    if (!writable) report(manager.error(), true);
    else if (pending) report(tr("Добавьте введённый пакет в список или очистите поле."), true);
    else if (!sized) report(Lab::Config::dimensionError(), true);
    else if (locked) report(tr("Сеанс или операция продолжается."), false);
    else report(modified ? tr("Есть несохранённые изменения.") :
        current == manager.defaultId() ? tr("Профиль по умолчанию.") : tr("Профиль сохранён."), false);
    refreshImageStatus();
}

void ProfilesPage::save()
{
    if (!drafts.contains(current) || packageInputs.contains(current)) return;
    auto p = selected();
    const QScopedValueRollback guard(filling, true);
    const auto error = manager.save(p);
    if (!error.isEmpty()) return report(error, true);
    manualScreen.remove(current);
    followScreen.remove(current);
    avdChoices.remove(current);
    drafts.remove(current);
    rebuild(p.uuid);
    emit message(tr("Профиль «%1» сохранён.").arg(p.title));
}

void ProfilesPage::remove()
{
    const auto p = selected();
    if (!p.editable() || p.uuid.isEmpty()) return;
    if (QMessageBox::question(this, tr("Удаление профиля"),
            tr("Удалить профиль «%1»? Устройство, приложения и история сохранятся.").arg(p.title),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    const QScopedValueRollback guard(filling, true);
    const auto error = manager.remove(p.uuid);
    if (!error.isEmpty()) return report(error, true);
    manualScreen.remove(current);
    avdChoices.remove(current);
    drafts.remove(current);
    packageInputs.remove(current);
    rebuild(manager.defaultId());
    emit message(tr("Профиль удалён."));
}

void ProfilesPage::reset()
{
    if (!drafts.contains(current)) return;
    const bool fresh = drafts.value(current).uuid.isEmpty();
    manualScreen.remove(current);
    followScreen.remove(current);
    avdChoices.remove(current);
    drafts.remove(current);
    packageInputs.remove(current);
    rebuild(fresh ? manager.defaultId() : current);
}

void ProfilesPage::report(const QString &text, bool error)
{
    UiLab::setTone(ui->profileStatus, error ? "error" : "notice");
    ui->profileStatus->setText(text);
    ui->profileStatus->setAccessibleDescription(text);
}
