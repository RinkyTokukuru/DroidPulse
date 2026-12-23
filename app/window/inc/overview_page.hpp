/** @file
 * @ingroup window
 * @brief Страница запуска APK и наблюдения за сеансом.
 */

#pragma once

#include <QElapsedTimer>
#include <QVariantMap>
#include <QWidget>
#include <memory>

namespace Lab { struct Config; }
namespace Lab { struct Profile; }
namespace Ui { class Overview; }

/**
 * @ingroup window
 * @brief Показывает сведения об APK и устройстве, отправляет команды пользователя главному окну.
 */
class OverviewPage final : public QWidget {
    Q_OBJECT
public:
    /**
     * @ingroup window
     * @brief Состояние устройства и операций в момент обновления страницы.
     */
    struct State {
        QString serial, /**< Серийный номер ADB. Пустой, если устройство не выбрано. */
                avd,    /**< Имя виртуального устройства. */
                abi;    /**< Поддерживаемые архитектуры процессора. */
        /** Уровень API Android или ноль до получения сведений об устройстве. */
        int api;
        bool booting,    /**< Ожидается загрузка Android. */
             installing, /**< Идёт установка APK. */
             recording;  /**< Сеанс записывается. */
        QString bootStep = {}; /**< Название этапа автомата загрузки эмулятора. */
    };

    /** Создаёт форму, меню команд и таймер обновления длительности сеанса. */
    explicit OverviewPage(QWidget *parent=nullptr);
    /** Освобождает обёртку формы. Дочерние виджеты и таймер удаляет Qt. */
    ~OverviewPage() override;

    /**
     * Обновляет доступность команд, состояние записи и предупреждения о совместимости.
     * @param cfg Конфигурация выбранного профиля эмулятора.
     * @param apk Метаданные APK или пустой набор, если файл не выбран.
     * @param state Текущее состояние устройства и операций.
     */
    void refresh(const Lab::Config &cfg,const QVariantMap &apk,const State &state);
    /** Обновляет только подписи, оставляя блокировки и выбор без изменений. */
    void showLabels(const Lab::Config &cfg,const QVariantMap &apk,const State &state);

    /** Заменяет список недавних APK первыми четырьмя записями библиотеки. */
    void showRecent(const QVariantList &items);
    /** Заполняет карточку приложения метаданными и значком из результатов анализа APK. */
    void showAnalysis(const QVariantMap &info);

    /**
     * Обновляет список без сигнала deviceSelected().
     * @param items Пары серийного номера ADB и имени AVD.
     * @param selected Серийный номер для выбора. При отсутствии совпадения выбор сбрасывается.
     */
    void setDevices(const QList<QPair<QString,QString>> &items,const QString &selected);

    /** Выбирает известное устройство по серийному номеру. При смене выбора вызывает deviceSelected(). */
    void activateDevice(const QString &id);
    /** Обновляет список профилей, сохраняя выбор по UUID. */
    void setProfiles(const QList<Lab::Profile> &profiles,const QString &selected,const QString &preferred);

    /**
     * Встраивает и показывает существующую панель журнала, скрывая кнопку возврата.
     * @param panel Виджет, который переходит во владение контейнера страницы через макет Qt.
     */
    void dockLog(QWidget *panel);

    /** Показывает кнопку возврата после переноса журнала в отдельное окно. */
    void logDetached();
    /** Очищает показания, график и пик PSS, затем запускает отсчёт времени нового сеанса. */
    void resetMetrics();
    /** Обновляет данные процессов, загрузку CPU, память и график последних 60 измерений. */
    void updateMetrics(const QVariantMap &data);

protected:
    /** Обновляет форму и подписи текущих показаний без сброса таймера. */
    void changeEvent(QEvent *event) override;

signals:
    /** Явный выбор сохранённого профиля запуска. */
    void profileRequested(const QString &uuid);
    /** Открывает текущий профиль в редакторе. */
    void profilesRequested();
    /** Запрашивает актуальные подписи устройства и состояния записи. */
    void labelsRequested();
    /** Запрашивает диалог выбора файла APK. */
    void browseRequested();
    /** Запрашивает переход в библиотеку приложений. */
    void libraryRequested();
    /** Запрашивает подробные сведения о выбранном APK. */
    void detailsRequested();
    /** Запрашивает снятие выбора APK на странице запуска. */
    void dismissRequested();
    /** Запрашивает обновление списка устройств ADB. */
    void reloadRequested();
    /** Запрашивает установку выбранного APK и запуск при успехе. */
    void installRequested();
    /** Запрашивает перезапуск приложения на выбранном устройстве. */
    void restartRequested();
    /** Запрашивает остановку приложения с продолжением записи сеанса. */
    void stopRequested();
    /** Запрашивает поворот экрана выбранного устройства. */
    void rotateRequested();
    /** Запрашивает завершение записи текущего сеанса. */
    void endRequested();
    /** Запрашивает экспорт отчёта текущего сеанса. */
    void exportRequested();
    /** Запрашивает возврат журнала из отдельного окна. */
    void restoreLogRequested();
    /** Передаёт путь к APK, выбранному из недавних файлов. */
    void apkRequested(const QString &path);

    /**
     * Сообщает об изменении выбора в списке устройств.
     * @param id Серийный номер ADB или пустая строка при снятии выбора.
     */
    void deviceSelected(const QString &id);

    /**
     * Запрашивает запуск эмулятора.
     * @param cold При true запрашивается холодный запуск.
     */
    void startRequested(bool cold);

    /**
     * Запрашивает отметку со снимком экрана.
     * @param prompt При true нужно предложить пользователю ввести комментарий.
     */
    void markRequested(bool prompt);

    /** Запрашивает запуск уже установленного приложения. */
    void launchRequested();
    /** Запрашивает подтверждение очистки данных приложения на выбранном устройстве. */
    void clearDataRequested();

private:
    void showFileSummary();
    void showMetrics(const QVariantMap &data);
    QVariantMap analysis; /**< Данные выбранного APK для повторного форматирования размера. */
    bool showSetup=false; /**< Последний результат проверки доступности компонентов SDK. */
    /** Страница владеет обёрткой формы, виджеты принадлежат иерархии Qt. */
    std::unique_ptr<Ui::Overview> ui;
    /** Отсчёт длительности сеанса. При прекращении записи refresh() останавливает отсчёт. */
    QElapsedTimer elapsed;
    /** До 60 последних измерений для графика. */
    QVariantList samples;
    /** Пик PSS за весь сеанс в МиБ. До первого измерения равен −1. */
    double maxRam=-1;
};
