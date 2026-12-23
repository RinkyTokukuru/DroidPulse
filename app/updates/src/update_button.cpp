#include "updates/inc/update_button.hpp"
#include "core/inc/formatting.hpp"
#include "core/inc/paths.hpp"
#include "core/inc/settings_keys.hpp"
#include "updates/inc/install_dialog.hpp"
#include "updates/inc/update_limits.hpp"
#include "updates/inc/updateprocess.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QEvent>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QVersionNumber>
#include <QtConcurrent/QtConcurrentRun>

namespace {
QString current() { return QCoreApplication::applicationVersion(); }
QString busy() { return QCoreApplication::translate("UpdateButton", "Перед обновлением завершите операции с Android, сохраните изменения и завершите сеанс."); }
}

UpdateButton::UpdateButton(std::function<bool()> canRestart, QWidget *parent)
    : QPushButton(parent), canRestart(std::move(canRestart)),
      settings(Lab::settingsPath(), QSettings::IniFormat), releases(this)
{
    setObjectName("updateButton");
    settings.beginGroup(Lab::SettingsKeys::updates);
    const auto source = Updates::Releases::repository();
    // В прежней версии отсутствие repo означало официальный источник.
    // Явно отключённый или сторонний источник не задаёт версию и время новой проверки.
    const bool official = !settings.value(Lab::SettingsKeys::repo, source).toString().compare(source, Qt::CaseInsensitive);
    const auto legacyTime = official ? settings.value(Lab::SettingsKeys::lastCheck).toLongLong() : 0;
    const auto legacyVersion = official ? settings.value(Lab::SettingsKeys::available).toString() : QString();
    settings.beginGroup(source);
    lastCheck = settings.value(Lab::SettingsKeys::lastCheck, legacyTime).toLongLong();
    const auto cached = settings.value(Lab::SettingsKeys::available, legacyVersion).toString();
    static const QRegularExpression version(R"(\A[0-9]{1,9}\.[0-9]{1,9}\.[0-9]{1,9}\z)");
    if (version.match(cached).hasMatch() &&
        QVersionNumber::fromString(cached) > QVersionNumber::fromString(current()))
        available = cached;
    refresh();
    connect(this, &QPushButton::clicked, this, [this] {
        if (!this->canRestart()) {
            QMessageBox::information(this, tr("Обновление DroidPulse"), busy());
            return;
        }
        check(true);
    });
    connect(&releases, &Updates::Releases::checked, this, &UpdateButton::checked);
    connect(&releases, &Updates::Releases::failed, this, [this](const QString &error) {
        if (!checking) return;
        checking = false;
        refresh();
        if (requested) QMessageBox::warning(this, tr("Обновление DroidPulse"), error);
    });
}

void UpdateButton::changeEvent(QEvent *event)
{
    QPushButton::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) refresh();
}

void UpdateButton::refresh()
{
    setText(checking ? tr("Проверка…") : tr("Обновить приложение"));
    setAccessibleDescription("DroidPulse " + available + " · " + Updates::Releases::repository());
    setEnabled(!checking && !inProgress);
    setVisible(!available.isEmpty());
}

void UpdateButton::checkOnStartup()
{
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (lastCheck <= 0 || lastCheck > now || now - lastCheck >= Updates::Limits::checkIntervalSeconds) check(false);
}

void UpdateButton::check(bool fromAction)
{
    if (checking || inProgress) return;
    checking = true;
    requested = fromAction;
    lastCheck = QDateTime::currentSecsSinceEpoch();
    settings.setValue(Lab::SettingsKeys::lastCheck, lastCheck);
    settings.sync();
    refresh();
    releases.check(current());
}

void UpdateButton::checked(const Updates::Release &release)
{
    checking = false;
    available = release.version;
    settings.setValue(Lab::SettingsKeys::available, available);
    settings.sync();
    refresh();
    if (!requested) return;
    if (available.isEmpty()) {
        QMessageBox::information(this, tr("Обновление DroidPulse"), tr("Установлена последняя версия %1.").arg(current()));
        return;
    }
    offer(release);
}

void UpdateButton::offer(const Updates::Release &release)
{
    if (!canRestart()) {
        QMessageBox::information(this, tr("Обновление DroidPulse"), busy());
        return;
    }
    const QString title = "DroidPulse " + current() + " → " + release.version;
    const QString source = tr("Источник выпуска на GitHub — %1.\n\n").arg(Updates::Releases::repository());
    QTemporaryDir stage(QCoreApplication::applicationDirPath()+"/.droidpulse-update-XXXXXX");
    const bool supported = !release.download.isEmpty() && Updates::portable() && stage.isValid();
    QMessageBox prompt(QMessageBox::Information, title, source +
        (supported ? tr("Скачать %1 и установить обновление? DroidPulse перезапустится. Настройки и история сохранятся.")
                        .arg(Lab::prettySize(release.size))
                   : tr("Для установки нужен проверяемый архив DroidPulse-Windows-x64.zip и доступная для записи папка переносимой версии. Можно открыть выпуск и обновить программу вручную.")),
        QMessageBox::NoButton, this);
    QPushButton *go = supported ? prompt.addButton(tr("Скачать и установить"), QMessageBox::AcceptRole) : nullptr;
    auto *page = prompt.addButton(tr("Открыть выпуск"), QMessageBox::ActionRole);
    auto *later = prompt.addButton(tr("Позже"), QMessageBox::RejectRole);
    prompt.setDefaultButton(later);
    prompt.setEscapeButton(later);
    prompt.exec();
    if (prompt.clickedButton() == page) {
        if (!QDesktopServices::openUrl(release.page))
            QMessageBox::information(this, title, tr("Откройте в браузере\n%1").arg(release.page.toString()));
        return;
    }
    if (!go || prompt.clickedButton() != go || !canRestart()) return;
    inProgress = true;
    refresh();
    const bool ready = install(release,stage.path());
    inProgress = false;
    refresh();
    if (ready) {
        stage.setAutoRemove(false);
        QCoreApplication::quit();
    }
}

bool UpdateButton::install(const Updates::Release &release, const QString &stage)
{
    InstallDialog dialog(this);
    QString error;
    bool ready = false;
    QFutureWatcher<QString> watcher;
    connect(&dialog, &InstallDialog::cancelRequested, &releases, &Updates::Releases::cancel);
    connect(&releases, &Updates::Releases::progress, &dialog, &InstallDialog::setProgress);
    connect(&releases, &Updates::Releases::failed, &dialog, [&](const QString &message){
        if (!dialog.cancelling()) error = message;
        dialog.done(0);
    });
    connect(&releases, &Updates::Releases::downloaded, &dialog, [&]{
        if (!dialog.beginPreparation()) { dialog.done(0); return; }
        watcher.setFuture(QtConcurrent::run(Updates::prepare, stage, release.version));
    });
    connect(&watcher, &QFutureWatcher<QString>::finished, &dialog, [&]{
        error = watcher.result();
        ready = error.isEmpty();
        dialog.done(1);
    });
    releases.download(release,stage+"/package.zip");
    dialog.exec();
    if (!error.isEmpty()) QMessageBox::warning(this, tr("Обновление DroidPulse"), error);
    return ready;
}
