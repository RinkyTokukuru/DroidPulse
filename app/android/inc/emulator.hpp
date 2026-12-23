/** @file
 * @ingroup android
 * @brief Подключение к нужному профилю AVD и ожидание загрузки Android.
 */
#pragma once

#include "core/inc/process_runner.hpp"
#include "android/inc/platform.hpp"
#include <QTimer>
#include <QTcpServer>

class Adb;

/**
 * @brief Ищет работающий профиль по имени AVD и при необходимости запускает Android Emulator.
 * @ingroup android
 * Процесс эмулятора запускается отдельно и может работать после закрытия DroidPulse.
 * Обработчики запросов через общий Adb должны завершиться или быть отключены до удаления объекта.
 */
class Emulator final : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Этап запуска выбранного профиля AVD.
     * Состояние описывает попытку подключения, без дальнейшего наблюдения за процессом эмулятора.
     */
    enum class State {
        Idle,                 /**< Для текущих настроек ещё нет результата запуска. */
        Searching,            /**< ADB ищет уже открытый профиль по имени. */
        CheckingAcceleration, /**< Перед запуском нового процесса проверяется аппаратное ускорение. */
        Launching,            /**< Создаётся отдельный процесс Android Emulator. */
        WaitingForDevice,     /**< Процесс запущен, ожидается появление целевого AVD в ADB. */
        Booting,              /**< Профиль найден, ожидается значение 1 свойства sys.boot_completed. */
        Ready,                /**< Загрузка Android подтверждена. */
        Failed                /**< Запуск завершился ошибкой или отменён при смене настроек. */
    };
    Q_ENUM(State)

    /**
     * @brief Создаёт наблюдатель загрузки с интервалом опроса три секунды.
     * @param adb Общий клиент ADB. Владение остаётся у вызывающего кода.
     * @param parent Родитель QObject.
     * @param observer Фасад, которому даётся возможность отменить запуск из обработчика этапа.
     * Должен жить до завершения рабочего потока. При отсутствии фасада уведомления синхронные.
     */
    explicit Emulator(Adb &adb, QObject *parent = nullptr, QObject *observer = nullptr);
    /**
     * @brief Меняет параметры эмулятора и отменяет устаревшие проверки.
     * Если во время загрузки меняются параметры, ожидание завершается сигналом emulatorFailed().
     * @param executable Путь к emulator.exe.
     * @param avdHome Каталог профилей для `ANDROID_AVD_HOME`.
     * @param avdName Имя целевого виртуального устройства.
     * @param adbChanged Признак смены пути к ADB даже при прежнем профиле.
     * @param isolated Требует подтверждённого изолированного запуска выбранного AVD.
     */
    void configure(const QString &executable, const QString &avdHome, const QString &avdName,
                   bool adbChanged, bool isolated = false);
    /** @brief Проверяет соответствие устройства выбранному режиму по последнему опросу ADB. */
    bool acceptsDevice(const QString &serial) const;
    /** @brief Выбран режим запуска без записи изменений. */
    bool isolated() const { return m_launchMode == LaunchMode::Isolated; }
    /**
     * @brief Начинает поиск профиля и ожидание готовности Android в течение примерно трёх минут.
     * Повторный вызов во время ожидания только сообщает о ходе запуска.
     * Уже открытый профиль используется только при совпадении режима запуска.
     * @param cold При значении true новый процесс пропускает загрузку снимка.
     * @param isolated Запускает отдельный AVD без записи изменений и без снимков, имеет приоритет над cold.
     * @param profile Снимок параметров запуска. Они применяются только перед созданием нового процесса.
     */
    void startEmulator(bool cold, bool isolated = false, const Lab::Config &profile = {});
    /** @brief Проверяет ускорение отдельно от запуска и передаёт результат через message() без смены state(). */
    void checkAcceleration();
    /** @brief Возвращает текущий этап запуска или результат последней попытки. */
    State state() const { return m_state; }
    /**
     * @brief Проверяет, идёт ли запуск эмулятора.
     * @return true от начала поиска AVD до подтверждения загрузки или ошибки.
     */
    bool booting() const { return m_state != State::Idle && m_state != State::Ready && m_state != State::Failed; }

signals:
    /** @brief Сообщает о смене этапа запуска после обновления state(). Повторные опросы сигнал не вызывают. */
    void stateChanged(State state);
    /** @brief Публикует список устройств из успешного опроса перед сигналом emulatorReady(). */
    void devicesChanged(QStringList serials);
    /** @brief Передаёт серийный номер загруженного эмулятора, если профиль всё ещё актуален. */
    void emulatorReady(QString serial);
    /** @brief Сообщает о срыве или отмене запуска после передачи причины через message(). */
    void emulatorFailed();
    /** @brief Передаёт этап запуска или причину ошибки. При ошибке флаг error равен true. */
    void message(QString text, bool error);

private:
    /** @brief Параметры нового процесса для текущей попытки. */
    enum class LaunchMode {
        Quick,   /**< Восстановление из снимка, если он доступен. */
        Cold,    /**< Пропуск загрузки снимка без запрета его сохранения. */
        Isolated /**< Временные изменения диска и полное отключение снимков. */
    };

    /**
     * @brief Меняет этап запуска и уведомляет наблюдателей при переходе в новое состояние.
     * @return false, если обработчик stateChanged() сменил настройки или начал другую попытку.
     */
    bool setState(State state);
    /** @brief Возвращает продолжение в поток эмулятора после обработки состояния в потоке фасада. */
    void afterState(std::function<void()> resume);
    /**
     * @brief Запускает `-accel-check` и проверяет код завершения и объединённый вывод.
     * @param done Получает признак доступности ускорения и текст отчёта. При отсутствии пути
     * к эмулятору вызывается сразу.
     */
    void probeAcceleration(std::function<void(bool, QString)> done);
    /**
     * @brief Начинает опрос ADB, если предыдущая проверка завершилась.
     * После запуска эмулятора при ошибке ADB следующая проверка повторяет запрос до истечения срока ожидания.
     */
    void pollBoot();
    /**
     * @brief Проверяет загрузку только у устройства с заданным именем AVD.
     * Если профиль ещё не обнаружен и не запускался, проверяет ускорение перед запуском.
     */
    void findAvd(const QStringList &devices);
    /** @brief Проверяет загрузку найденного AVD после возможной отмены из обработчика Booting. */
    void checkBoot(const QStringList &devices, const QString &serial);
    /**
     * @brief Запускает отдельный процесс с заданными путями SDK и AVD и перенаправляет вывод в `emulator.log`.
     */
    void launchEmulator();
    /** @brief Принимает номер консоли от нового процесса на одноразовом локальном порту. */
    bool listenForConsole();
    /** @brief Запоминает только подтверждённое соответствие консоли, AVD и загрузки Android. */
    bool rememberLaunch(const QString &serial, const QString &bootId);
    /** @brief Останавливает ожидание, отменяет публикацию старых ответов и сообщает причину ошибки. */
    void failBoot(const QString &reason);

    /** @brief Общий клиент для поиска устройств и проверки готовности Android. */
    Adb &m_adb;
    QObject *const m_observer; /**< Очередь фасада для согласования смены этапов без блокировки потоков. */
    /** @brief Управляет кратковременными процессами проверки ускорения. */
    ProcessRunner m_runner{this};
    QString m_emulator, /**< Путь к процессу эмулятора. */
            m_avdHome,  /**< Значение ANDROID_AVD_HOME для дочернего процесса. */
            m_avdName;  /**< Имя AVD, которое должно совпасть с ответом консоли. */
    /** @brief Определяет этап опроса и необходимость запуска нового процесса. */
    State m_state = State::Idle;
    /** @brief Задаёт частоту проверки загрузки и ограничивает длительность ожидания. */
    QTimer m_bootTimer;
    /** @brief Количество срабатываний таймера, включая тики во время незавершённых запросов. */
    int m_bootAttempts = 0;
    /** @brief Идентификатор попытки запуска для отбрасывания устаревших ответов и проверок после сигналов. */
    quint64 m_bootGeneration = 0;
    /** @brief Исключает одновременное выполнение нескольких опросов загрузки. */
    bool m_bootBusy = false;
    /** @brief Режим старта, выбранный до начала поиска профиля. */
    LaunchMode m_launchMode = LaunchMode::Quick;
    bool m_isolated = false; /**< Режим профиля для поиска до явного запуска. */
    QTcpServer m_console{this}; /**< Приём номера консоли через -report-console. */
    QString m_reportedSerial; /**< Серийный номер, полученный только от запущенного процесса. */
    QString m_reportedBoot; /**< Первая подтверждённая загрузка на этом порту. */
    Lab::Config m_launchProfile; /**< Параметры только текущей попытки старта. */
};
