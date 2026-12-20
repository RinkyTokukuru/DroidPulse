#include "updatespanel.h"
#include "platform.h"
#include "updateprocess.h"

#include <QtWidgets>
#include <QtConcurrent/QtConcurrentRun>

namespace {
QString current() { return QCoreApplication::applicationVersion(); }
constexpr auto noRepo = "Укажите публичный репозиторий DroidPulse, которому доверяете. Без адреса проверка отключена.";
constexpr auto busy = "Перед обновлением завершите сеанс и дождитесь окончания операций с Android.";

class InstallDialog final : public QDialog {
public:
    explicit InstallDialog(QWidget *parent) : QDialog(parent) {
        setWindowTitle("Обновление DroidPulse");
        setMinimumWidth(420);
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(text = new QLabel("Загрузка обновления с GitHub…"));
        layout->addWidget(bar = new QProgressBar);
        layout->addWidget(cancel = new QPushButton("Отменить"), 0, Qt::AlignRight);
    }
    void reject() override { if (cancel->isEnabled()) cancel->click(); }
    QLabel *text;
    QProgressBar *bar;
    QPushButton *cancel;
};
}

UpdatesPanel::UpdatesPanel(std::function<bool()> canRestart, QWidget *parent)
    : QWidget(parent), canRestart(std::move(canRestart)),
      settings(Lab::dataRoot()+"/settings.ini", QSettings::IniFormat), releases(this)
{
    settings.beginGroup("updates");
    // An explicitly empty setting disables the default source.
    repo = Updates::Releases::normalize(settings.value("repo","RinkyTokukuru/DroidPulse").toString());
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(10);
    auto *title = new QLabel("Обновления DroidPulse");
    title->setObjectName("subtitle");
    layout->addWidget(title);
    auto *row = new QHBoxLayout;
    auto *source = new QLabel("GitHub");
    address = new QLineEdit(repo);
    source->setBuddy(address);
    address->setAccessibleName("Репозиторий GitHub для обновлений");
    address->setObjectName("updateRepo");
    address->setPlaceholderText("владелец/репозиторий или ссылка на GitHub");
    save = new QPushButton("Сохранить адрес");
    probe = new QPushButton("Проверить сейчас");
    row->addWidget(source);
    row->addWidget(address, 1);
    row->addWidget(save);
    row->addWidget(probe);
    layout->addLayout(row);
    automatic = new QCheckBox("Проверять при запуске не чаще раза в сутки");
    automatic->setChecked(settings.value("auto", true).toBool());
    layout->addWidget(automatic);
    status = new QLabel;
    status->setObjectName("caption");
    status->setAccessibleName("Результат проверки обновлений");
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    layout->addWidget(status);
    action = new QPushButton("Обновить приложение", this);
    action->setObjectName("textButton");
    action->setCursor(Qt::PointingHandCursor);
    action->hide();

    const auto cached = settings.value("available").toString();
    static const QRegularExpression version(R"(\A[0-9]{1,9}\.[0-9]{1,9}\.[0-9]{1,9}\z)");
    if (!repo.isEmpty() && version.match(cached).hasMatch() &&
        QVersionNumber::fromString(cached) > QVersionNumber::fromString(current()))
        available = cached;
    status->setText(repo.isEmpty() ? QString(noRepo) :
                    available.isEmpty() ? "Установлена версия " + current() + "." :
                                          "Доступна версия " + available + ".");
    refresh();

    connect(address, &QLineEdit::textChanged, this, &UpdatesPanel::refresh);
    connect(address, &QLineEdit::returnPressed, this, &UpdatesPanel::saveAddress);
    connect(save, &QPushButton::clicked, this, &UpdatesPanel::saveAddress);
    connect(automatic, &QCheckBox::toggled, this, [this](bool on){ settings.setValue("auto",on); });
    connect(probe, &QPushButton::clicked, this, [this]{ if (saveAddress()) check(false); });
    connect(action, &QPushButton::clicked, this, [this]{
        if (!this->canRestart()) {
            QMessageBox::information(this, "Обновление DroidPulse", busy);
            return;
        }
        check(true);
    });
    connect(&releases, &Updates::Releases::checked, this, &UpdatesPanel::checked);
    connect(&releases, &Updates::Releases::failed, this, [this](const QString &error){
        if (!checking) return;
        checking = false;
        status->setText(error);
        refresh();
        if (requested) QMessageBox::warning(this, "Обновление DroidPulse", error);
    });
}

void UpdatesPanel::refresh()
{
    const bool changed = address->text().trimmed() != repo;
    address->setEnabled(!checking);
    save->setEnabled(!checking && changed);
    probe->setEnabled(!checking && !address->text().trimmed().isEmpty());
    action->setVisible(!changed && !available.isEmpty());
    action->setEnabled(!checking);
    action->setText(checking ? "Проверка…" : "Обновить приложение");
    action->setToolTip("DroidPulse " + available + " · " + repo);
}

bool UpdatesPanel::saveAddress()
{
    const auto input = address->text().trimmed();
    const auto value = Updates::Releases::normalize(input);
    if (!input.isEmpty() && value.isEmpty()) {
        status->setText("Укажите владельца и имя репозитория или ссылку https://github.com/владелец/репозиторий.");
        return false;
    }
    if (value != repo) {
        repo = value;
        available.clear();
        settings.setValue("repo",repo);
        settings.remove("available");
        settings.remove("lastCheck");
        settings.sync();
        status->setText(repo.isEmpty() ? noRepo : "Адрес сохранён. Можно проверить обновления.");
    }
    address->setText(repo);
    refresh();
    return !repo.isEmpty();
}

void UpdatesPanel::checkOnStartup()
{
    if (!automatic->isChecked() || repo.isEmpty()) return;
    const auto elapsed = QDateTime::currentSecsSinceEpoch() - settings.value("lastCheck",0).toLongLong();
    if (elapsed < 0 || elapsed >= 86400) check(false);
}

void UpdatesPanel::check(bool fromAction)
{
    if (checking || inProgress || repo.isEmpty()) return;
    checking = true;
    requested = fromAction;
    settings.setValue("lastCheck",QDateTime::currentSecsSinceEpoch());
    status->setText("Проверяем стабильные выпуски на GitHub…");
    refresh();
    releases.check(repo,current());
}

void UpdatesPanel::checked(const Updates::Release &release)
{
    checking = false;
    available = release.version;
    settings.setValue("available",available);
    settings.sync();
    status->setText(available.isEmpty() ? "Установлена последняя версия " + current() + "." :
                    "Доступна версия " + available + ". Нажмите «Обновить приложение» внизу окна.");
    refresh();
    if (!requested) return;
    if (available.isEmpty()) {
        QMessageBox::information(this, "Обновление DroidPulse", status->text());
        return;
    }
    offer(release);
}

void UpdatesPanel::offer(const Updates::Release &release)
{
    if (!canRestart()) {
        QMessageBox::information(this, "Обновление DroidPulse", busy);
        return;
    }
    const QString title = "DroidPulse " + current() + " → " + release.version;
    const QString source = "Источник выпуска на GitHub — " + repo + ".\n\n";
    QTemporaryDir stage(QCoreApplication::applicationDirPath()+"/.droidpulse-update-XXXXXX");
    const bool supported = !release.download.isEmpty() && Updates::portable() && stage.isValid();
    QMessageBox prompt(QMessageBox::Information, title, source +
        (supported ? "Скачать " + QLocale().formattedDataSize(release.size) +
                     " и установить обновление? DroidPulse перезапустится. Настройки и история сохранятся."
                   : "Для установки нужен проверяемый архив DroidPulse-Windows-x64.zip и доступная для записи папка переносимой версии. Можно открыть выпуск и обновить программу вручную."),
        QMessageBox::NoButton, this);
    QPushButton *go = supported ? prompt.addButton("Скачать и установить", QMessageBox::AcceptRole) : nullptr;
    auto *page = prompt.addButton("Открыть выпуск", QMessageBox::ActionRole);
    auto *later = prompt.addButton("Позже", QMessageBox::RejectRole);
    prompt.setDefaultButton(later);
    prompt.setEscapeButton(later);
    prompt.exec();
    if (prompt.clickedButton() == page) {
        if (!QDesktopServices::openUrl(release.page))
            QMessageBox::information(this, title, "Откройте в браузере\n" + release.page.toString());
        return;
    }
    if (!go || prompt.clickedButton() != go || !canRestart()) return;
    inProgress = true;
    const bool ready = install(release,stage.path());
    inProgress = false;
    if (ready) {
        stage.setAutoRemove(false);
        QCoreApplication::quit();
    }
}

bool UpdatesPanel::install(const Updates::Release &release, const QString &stage)
{
    InstallDialog dialog(this);
    QString error;
    bool ready = false;
    QFutureWatcher<QString> watcher;
    connect(dialog.cancel, &QPushButton::clicked, &dialog, [&] {
        dialog.cancel->setEnabled(false);
        dialog.text->setText("Отменяем загрузку…");
        releases.cancel();
    });
    connect(&releases, &Updates::Releases::progress, &dialog, [&](qint64 done, qint64 size){
        if (size > 0) dialog.bar->setValue(int(done * 100 / size));
    });
    connect(&releases, &Updates::Releases::failed, &dialog, [&](const QString &message){
        if (dialog.cancel->isEnabled()) error = message;
        dialog.done(0);
    });
    connect(&releases, &Updates::Releases::downloaded, &dialog, [&]{
        if (!dialog.cancel->isEnabled()) { dialog.done(0); return; }
        dialog.cancel->setEnabled(false);
        dialog.bar->setRange(0,0);
        dialog.text->setText("Проверяем комплект и готовим перезапуск…");
        watcher.setFuture(QtConcurrent::run(Updates::prepare, stage, release.version));
    });
    connect(&watcher, &QFutureWatcher<QString>::finished, &dialog, [&]{
        error = watcher.result();
        ready = error.isEmpty();
        dialog.done(1);
    });
    releases.download(release,stage+"/package.zip");
    dialog.exec();
    if (!error.isEmpty()) QMessageBox::warning(this, "Обновление DroidPulse", error);
    return ready;
}
