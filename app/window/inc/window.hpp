/** @file
 * @ingroup window
 * @brief Главное окно, управление устройством и отображение состояния сеанса.
 */

#pragma once

#include "android/inc/platform.hpp"
#include "session/inc/session_controller.hpp"
#include "window/inc/overview_page.hpp"
#include "profiles/inc/profile_manager.hpp"

#include <QFuture>
#include <QHash>
#include <QMainWindow>
#include <memory>

namespace Ui { class MainWindow; }

class AndroidController;
class EnvironmentPage;
class LibraryPage;
class HistoryPage;
class LogPanel;
class SessionStore;
class SettingsPage;
class UpdateButton;
class ProfilesPage;
class QDialog;
class QLabel;
class QPushButton;
class QStackedWidget;

/**
 * @ingroup window
 * @brief Связывает страницы DroidPulse с Android, журналом и хранилищем сеансов.
 */
class LabWindow final : public QMainWindow {
    Q_OBJECT
public:
    /**
     * Создаёт страницы и службы, запрашивает библиотеку и историю, планирует поиск устройств.
     * @param parent Родительское окно Qt или nullptr для самостоятельного окна.
     */
    explicit LabWindow(QWidget *parent=nullptr);

    /** Завершает активный сеанс до удаления дочерних служб и виджетов. */
    ~LabWindow() override;

    /**
     * Проверяет файл и запускает асинхронный анализ. Для завершения текущего сеанса запрашивает согласие.
     * @param path Путь к локальному файлу APK.
     */
    void openApk(const QString &path);

    /**
     * Обновляет данные выбранного раздела и переключает страницу.
     * @param index Номер раздела. 0 — запуск, 1 — библиотека, 2 — история, 3 — настройки, 4 — среда, 5 — профили.
     */
    void showPage(int index);

    /** Однократно предлагает подготовить Android, когда недостающие компоненты мешают первому запуску. */
    void firstLaunch();
    /** Передаёт панели обновлений запрос на автоматическую проверку с учётом настроек и интервала. */
    void checkForUpdates();
protected:
    /** Переводит существующую навигацию и строку состояния без изменения сеанса. */
    void changeEvent(QEvent *event) override;
    /** Принимает перетаскивание одного локального файла с расширением APK. */
    void dragEnterEvent(QDragEnterEvent *) override;
    /** Передаёт единственный локальный APK в openApk() для проверки и открытия. */
    void dropEvent(QDropEvent *) override;
    /** Блокирует закрытие при установке обновления или сохранении снимка. Иначе завершает сеанс. */
    void closeEvent(QCloseEvent *) override;
private:
    /** Создаёт навигацию, страницы, строку состояния и отдельное окно для общей панели журнала. */
    void buildShell();
    /** Связывает действия страниц с командами окна, контроллера Android и хранилища. */
    void bindPages();
    /** Подключает результаты фоновых операций, показ журнала и обработку снимков экрана. */
    void bindServices();
    /** Обновляет список ADB и сверяет имя AVD, поскольку серийный номер может перейти другому эмулятору. */
    void updateDevices(const QStringList &items);

    /**
     * Отображает уведомление и добавляет его в журнал, исключая служебные сообщения истории.
     * @param text Сообщение для пользователя.
     * @param error Признак ошибки для оформления и уровня записи.
     */
    void notify(const QString &text,bool error=false);
    /** Отображает сообщение, уже записанное контроллером сеанса. */
    void showStatus(const QString &text,bool error);

    /** Согласует доступность настроек и команд запуска с состоянием Android, установки и сеанса. */
    void refreshControls();
    /** Собирает текущее состояние для подписей страницы запуска. */
    OverviewPage::State overviewState() const;
    /** Применяет проверенные пути с сохранением выбранного профиля. */
    void applyConfig(const Lab::Config &next);
    /** Записывает пути SDK и AVD, оставляя прежние привязки устройств без изменений. */
    bool commitPaths(const Lab::Config &paths);
    /** Заново обнаруживает программы Android после установки или изменения комплекта. */
    void refreshSdk();
    /** Меняет цель запуска без записи её имени и оборудования в общие настройки AVD. */
    void useProfile(const Lab::Profile &selected);
    /** Выбирает сохранённый профиль только при отсутствии текущей операции. */
    void activateProfile(const QString &uuid);
    /** Обновляет оба списка, не меняя работающую конфигурацию и журнал. */
    void showProfiles(bool loadConditions);
    /** Обрабатывает правки каталога, откладывая их до конца сеанса. */
    void profilesChanged();
    /** Проверяет возможность смены профиля. */
    bool profileLocked() const;
    /** При смене серийного номера завершает сеанс, сбрасывает сведения об устройстве и переключает ADB. */
    void selectDevice(const QString &serial);
    /** Передаёт контроллеру выбранные параметры установки или запуска. */
    void startSession(bool install);

    /**
     * Запоминает время и метрики, запрашивает снимок до ввода текста и связывает результат с отметкой.
     * @param prompt При true предлагает добавить необязательный комментарий.
     */
    void mark(bool prompt);

    /**
     * Запрашивает подтверждение и путь, затем передаёт экспорт хранилищу.
     * Для активного сеанса сначала отправляет накопленные строки журнала.
     * @param id Идентификатор экспортируемого сеанса.
     */
    void exportReport(const QString &id);

    /**
     * Открывает удаляемый при закрытии диалог только для последнего запрошенного сеанса.
     * @param id Идентификатор загруженного сеанса.
     * @param logs Сохранённые строки журнала.
     * @param samples Результаты измерений.
     * @param marks Отметки со снимками и комментариями.
     * @param environment Снимок среды, если он был записан.
     * @param truncated Ранние строки не вошли в выборку для контекста отметок.
     */
    void review(const QString &id,const QVariantList &logs,const QVariantList &samples,const QVariantList &marks,
                const QVariantMap &environment,bool truncated);

    /** Предлагает выбрать APK и передаёт выбранный путь в openApk(). */
    void pickFile();

    /**
     * Проверяет готовность профиля и запрашивает запуск эмулятора, если окно свободно.
     * @param cold При true запрашивается холодный запуск.
     */
    void startAndroid(bool cold=false);

    /**
     * При необходимости открывает установку компонентов для выбранного профиля.
     * @return true после применения готовой конфигурации, false при блокировке, ошибке или отмене.
     */
    bool prepareSdk();

    /** Переносит единственную панель журнала в диалог. При закрытии диалога панель возвращается на страницу. */
    void toggleLog();
    /** Снимает выбор APK, если нет текущего сеанса и установки. */
    void clearOverview();

    Lab::ProfileManager manager{Lab::Config::read(),this}; /**< Общий каталог и базовые настройки AVD. */
    Lab::Profile active=manager.find(manager.defaultId()); /**< Копия условий текущего запуска. */
    Lab::Config cfg=active.target(manager.config()); /**< Действующая конфигурация выбранного профиля. */
    bool updatingConfig=false, deferredProfiles=false;
    std::unique_ptr<Ui::MainWindow> form; /**< Обёртка существующей формы навигации. */
    /** Дочерний контроллер команд Android и мониторинга приложения. */
    AndroidController *android;
    /** Дочерняя служба библиотеки, истории и экспорта. */
    SessionStore *store;
    /** Управляет сеансом до освобождения AndroidController и SessionStore. */
    SessionController session;
    /** Страница запуска принадлежит контейнеру страниц. */
    OverviewPage *overview;
    LibraryPage *library;  /**< Страница библиотеки APK. */
    HistoryPage *sessions; /**< Страница истории сеансов. */
    /** Страница оформления, путей и компонентов Android. */
    SettingsPage *settings;
    UpdateButton *updateButton; /**< Предложение обновления из официального репозитория в строке состояния. */
    ProfilesPage *profileEditor; /**< Редактор сохранённых наборов и черновиков. */
    /** Управление переключателями, службами и приложениями работающего Android. */
    EnvironmentPage *environment;
    /** Виджетом журнала поочерёдно владеют контейнер страницы и отдельный диалог. */
    LogPanel *log;
    /** Контейнер навигации владеет всеми шестью страницами. */
    QStackedWidget *pages;
    /** Дочерний диалог журнала, повторно используемый после закрытия. */
    QDialog *journalDialog;
    /** Кнопка переноса журнала между страницей и отдельным окном. */
    QPushButton *journalBtn;
    /** Метка уведомлений в строке состояния. */
    QLabel *status;

    /** Ожидание сигнала готовности эмулятора или ошибки его запуска. */
    bool booting=false;
    QString currentPath,    /**< Путь открытого APK для проверки ответа анализатора. */
            serial,         /**< Текущее устройство ADB. */
            selectedAvd,    /**< Имя профиля на случай повторного использования порта. */
            reviewId,       /**< Идентификатор последнего запроса просмотра истории. */
            deviceAbi;      /**< Архитектуры, поддерживаемые выбранным устройством. */
    /** Уровень API выбранного устройства. Ноль означает, что данные ещё не получены. */
    int deviceApi=0;
    QVariantMap apk;    /**< Метаданные текущего APK. */
    quint64 analysisRequest=0; /**< Номер последнего открытия, в том числе по тому же пути. */
    bool saveAnalysisToLibrary=false; /**< Сбрасывается при удалении записи во время чтения APK. */
    QFuture<QVariantMap> fingerprint; /**< Вычисление отпечатка конкретного открытия APK для диалога сведений. */
    /** Ожидающие отметки по пути PNG. Снимок и комментарий могут поступить в разном порядке. */
    QHash<QString,QVariantMap> pendingShots;
};
