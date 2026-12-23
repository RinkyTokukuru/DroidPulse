/** @file
 * @ingroup android
 * @brief Команды ADB для выбранного устройства и обнаружение виртуальных устройств.
 */
#pragma once

#include "android/inc/timeouts.hpp"
#include "core/inc/process_runner.hpp"
#include <QHash>
#include <optional>

/**
 * @brief Выполняет команды ADB и сопоставляет серийные номера эмуляторов с профилями AVD.
 * @ingroup android
 * Отдельно отслеживает смену устройства и устаревание результатов поиска.
 */
class Adb final : public QObject
{
    Q_OBJECT
public:
    /** @brief Создаёт клиент без выбранного устройства и настроенного пути к ADB. */
    explicit Adb(QObject *parent = nullptr) : QObject(parent) {}
    /** @brief Задаёт путь к adb.exe. Смена пути делает недействительными поиск и ответы команд. */
    void configure(const QString &executable);
    /** @brief Отклоняет ответы команд при смене профиля, даже если путь к adb и серийный номер не изменились. */
    void invalidateCommands() { ++m_deviceGeneration; }
    /**
     * @brief Предоставляет путь к ADB без копирования.
     * @return Ссылка на поле клиента. Значение может измениться при вызове configure().
     */
    const QString &executable() const { return m_adb; }
    /**
     * @brief Предоставляет серийный номер выбранного устройства.
     * @return Ссылка на поле клиента. До выбора устройства строка пуста.
     */
    const QString &serial() const { return m_serial; }
    /** @brief Меняет адресата. Для проверенного эмулятора привязывает команды к метке запуска. */
    void selectDevice(const QString &serial, std::optional<QString> launchToken = std::nullopt, bool isolated = false);
    /** @brief Ожидаемая метка выбранного устройства, независимая от последнего поиска. */
    const std::optional<QString> &selectedToken() const { return m_selectedToken; }
    /** @brief Для выбранного устройства подтверждён изолированный запуск. */
    bool isolated() const { return m_isolated; }
    /** @brief Идентификатор загрузки Android из последнего опроса, nullopt при ошибке чтения. */
    std::optional<QString> launchToken(const QString &serial) const;
    /** @brief Подсказка при смене режима запуска на том же порту. */
    static QString launchMismatch();
    /** @brief Выбор места проверки метки запуска для команды ADB. */
    enum class Check {
        VerifyLaunch, ///< Сверить режим запуска перед отправкой команды.
        SnapshotRead  ///< Продолжить проверенный снимок или сверить boot_id внутри самой команды чтения.
    };
    /**
     * @brief Передаёт команду выбранному устройству с помощью ключа `-s`.
     * @param args Аргументы ADB без ключа выбора устройства.
     * @param done Получает ошибку сразу, если путь или устройство не заданы. При смене
     * устройства или пути к ADB до завершения команды получает ошибку вместо устаревшего вывода.
     * @param timeoutMs Допустимое время работы команды в миллисекундах.
     * @param check По умолчанию предварительно сверяет метку. Для продолжения чтения снимка среды
     * или опроса Monitor со встроенной проверкой boot_id отдельный запрос не нужен.
     */
    void command(const QStringList &args, ProcessRunner::Completion done,
                 int timeoutMs = Lab::Android::Timeouts::commandMs, Check check = Check::VerifyLaunch);
    /** @brief Запрашивает версию API и список ABI. При успешном чтении обеих строк испускает deviceInfo(). */
    void checkDevice();
    /** @brief Переключает фиксированную альбомную ориентацию и автоповорот, сообщая результат через message(). */
    void rotate();
    /**
     * @brief Запрашивает снимок и сохраняет его через QSaveFile после проверки начала и конца PNG.
     * @param outputFile Путь к файлу на компьютере, который также передаётся в screenshotReady().
     */
    void screenshot(const QString &outputFile);

    /**
     * @brief Обработчик списка доступных устройств, признака наличия неавторизованных устройств и текста ошибки.
     */
    using Scan = std::function<void(QStringList devices, bool unauthorized, QString error)>;
    /**
     * @brief Запрашивает список устройств и дожидается проверки имён AVD для всех эмуляторов.
     * @param done Получает список в порядке выдачи ADB либо ошибку. После invalidateDiscovery()
     * ответы прежнего поиска отбрасываются без вызова обработчика.
     */
    void scan(Scan done);
    /** @brief Отменяет публикацию незавершённых поисков и очищает соответствия серийных номеров и AVD. */
    void invalidateDiscovery();
    /**
     * @brief Обновляет список через scan(), пропуская повторный запрос до завершения текущего.
     * Ошибка команды передаётся через message(). Если путь к ADB пуст, публикуется пустой список.
     */
    void refreshDevices();
    /**
     * @brief Ищет профиль по серийному номеру в последнем завершённом списке.
     * @return Имя AVD или пустая строка для физического устройства либо неизвестного профиля.
     */
    QString deviceAvd(const QString &serial) const;
    /**
     * @brief Проверяет загрузку конкретного эмулятора независимо от текущего выбора.
     * @param serial Серийный номер устройства ADB.
     * @param done Получает true при успешном чтении `sys.boot_completed` со значением 1.
     * @note Актуальность попытки запуска проверяет вызывающий код.
     */
    void checkBoot(const QString &serial, std::function<void(bool)> done);

signals:
    /** @brief Выбранный эмулятор перестал подтверждать режим. Адресата нужно снять до обработки ответа. */
    void launchChanged();
    /** @brief Сообщает фасаду о сбросе прежней таблицы AVD без публикации нового списка. */
    void discoveryCleared();
    /** @brief Передаёт серийные номера доступных устройств после обновления списка профилей. */
    void devicesChanged(QStringList serials);
    /** @brief Передаёт серийный номер, уровень API и список ABI устройства через запятую. */
    void deviceInfo(QString serial, int api, QString abi);
    /** @brief Сообщает запрошенный путь и признак успешной записи снимка на диск. */
    void screenshotReady(QString path, bool ok);
    /** @brief Передаёт сообщение для пользователя. Флаг error отмечает ошибку. */
    void message(QString text, bool error);

private:
    /** @brief Читает метку запуска через ADB, не используя кэш имени AVD. */
    void readLaunchToken(const QString &serial, ProcessRunner::Completion done);
    /**
     * @brief Параллельно запрашивает имена AVD и заменяет таблицу после ответа последнего эмулятора.
     * Недоступность консоли оставляет устройство в списке без имени профиля.
     */
    void resolveAvds(const QStringList &devices, std::function<void()> done);
    /** @brief Владеет процессами ADB и отключает их обработчики при уничтожении. */
    ProcessRunner m_runner{this};
    QString m_adb,    /**< Путь к adb.exe из активного SDK. */
            m_serial; /**< Серийный номер устройства для адресных команд. */
    /** @brief Имена успешно опознанных AVD по серийным номерам. */
    QHash<QString, QString> m_deviceAvds;
    QHash<QString, QString> m_launchTokens; /**< Метки запуска для успешно опрошенных эмуляторов. */
    std::optional<QString> m_selectedToken; /**< Ожидаемая метка, сохраняется до смены устройства. */
    bool m_isolated = false; /**< Режим подтверждённого запуска выбранного эмулятора. */
    /** @brief Блокирует повторный запрос refreshDevices() до ответа или отмены поиска. */
    bool m_refreshing = false;
    /** @brief Меняется при смене устройства или пути к ADB, чтобы отклонить запоздалый результат command(). */
    quint64 m_deviceGeneration = 0;
    /** @brief Номер поколения поиска устройств. Незавершённые запросы сверяют его перед публикацией. */
    quint64 m_discovery = 0;
};
