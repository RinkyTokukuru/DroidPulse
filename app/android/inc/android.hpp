/** @file
 * @ingroup android
 * @brief Интерфейс управления Android для главного окна DroidPulse.
 */
#pragma once

#include "android/inc/emulator.hpp"
#include <QHash>
#include <QObject>
#include <QThread>
#include <QVariantMap>

class DiagnosticsStream;
class Environment;

/**
 * @brief Связывает обнаружение устройств, эмулятор, анализ APK, управление пакетами и мониторинг.
 * @ingroup android
 * Фасад живёт в потоке окна. Команды и ответы передаются через очередь AndroidThread.
 * Методы чтения состояния используют последние полученные снимки, не обращаясь к рабочим объектам.
 */
class AndroidController final : public QObject
{
    Q_OBJECT
public:
    /** @brief Создаёт потоки команд Android и диагностики с независимыми клиентами ADB. */
    explicit AndroidController(QObject *parent = nullptr);
    /** @brief Дожидается освобождения процессов ADB в потоке команд. */
    ~AndroidController() override;

    /**
     * @brief Ищет инструменты сначала в указанном SDK, затем в `ANDROID_HOME` и `ANDROID_SDK_ROOT`.
     * Смена пути к ADB завершает наблюдение. Смена профиля отменяет текущее ожидание загрузки.
     * @param sdkRoot Корневой каталог Android SDK.
     * @param avdHome Каталог профилей виртуальных устройств.
     * @param avdName Имя выбранного профиля AVD.
     * @param isolated Разрешает только эмулятор с подтверждённой меткой изолированного запуска.
     */
    void configure(const QString &sdkRoot, const QString &avdHome, const QString &avdName, bool isolated = false);
    /** @brief Запрашивает список устройств, если сейчас нет ожидания загрузки эмулятора. */
    void refreshDevices();
    /**
     * @brief Ищет имя профиля в последнем списке устройств ADB.
     * @return Имя AVD или пустая строка, если профиль неизвестен.
     */
    QString deviceAvd(const QString &serial) const;
    /** @brief Завершает наблюдение перед сменой устройства. Пустая строка снимает выбор. */
    void selectDevice(const QString &serial);
    /** @brief Серийный номер, для которого принимаются следующие команды. */
    QString selectedDevice() const { return m_serial; }
    /** @brief Для выбранного устройства подтверждён изолированный запуск. */
    bool selectedIsolated() const { return m_isolated && !m_selectedToken.isEmpty(); }
    /**
     * @brief Подключается к выбранному профилю или запускает его и ожидает готовности Android.
     * @param cold При значении true пропускает загрузку снимка для нового процесса эмулятора.
     * @param isolated Для отдельного AVD запускает новый процесс без сохранения изменений и снимков.
     * @param profile Копия параметров выбранного профиля для очереди рабочего потока.
     */
    void startEmulator(bool cold = false, bool isolated = false, const Lab::Config &profile = {});
    /** @brief Возвращает текущий этап запуска эмулятора или результат последней попытки. */
    Emulator::State emulatorState() const;
    /** @brief Запрашивает проверку аппаратного ускорения. Результат поступает через message(). */
    void checkAcceleration();
    /** @brief Запрашивает уровень API и список ABI выбранного устройства. */
    void checkDevice();
    /** @brief Читает метаданные APK без установки. Возвращает номер запроса для analyzed(). */
    quint64 analyze(const QString &path);
    /** @brief Запрашивает versionName на выбранном устройстве. Возвращает номер запроса для installedVersionReady(). */
    quint64 readInstalledVersion(const QString &packageName);
    /** @brief Устанавливает APK на выбранное устройство с сохранением данных при обновлении. */
    void install(const QString &path);
    /** @brief Ищет стартовую Activity указанного пакета и запускает её на устройстве. */
    void launch(const QString &packageName);
    /** @brief Останавливает процессы пакета, сохраняя наблюдение за ним. */
    void stop(const QString &packageName);
    /** @brief Запускает пакет заново после его успешной остановки. */
    void restart(const QString &packageName);
    /** @brief Запрашивает удаление данных приложения на устройстве. Подтверждение запрашивает интерфейс. */
    void clearData(const QString &packageName);
    /** @brief Переключает выбранное устройство между альбомной ориентацией и автоповоротом. */
    void rotate();
    /** @brief Запрашивает снимок экрана в формате PNG с сохранением в указанный локальный файл. */
    void screenshot(const QString &outputFile);
    /** @brief Запускает сбор журнала устройства и метрик указанного пакета. */
    void beginMonitor(const QString &packageName);
    /** @brief Завершает сбор и отменяет ожидающие ответы поиска стартовой Activity. */
    void endMonitor();
    /** @brief Возвращает прокси настроек среды, работающий в потоке окна. */
    Environment *environment() const { return m_environment; }
    /** @brief Возвращает фасад диагностики для передачи порций журнала в окно. */
    DiagnosticsStream *diagnostics() const { return m_diagnostics; }

signals:
    /** @brief До смены устройства или конфигурации позволяет завершить сеанс на прежней цели. */
    void targetChanging();
    /** @brief Передаёт доступные серийные номера после поиска устройств или загрузки эмулятора. */
    void devicesChanged(QStringList serials);
    /** @brief Передаёт новый этап запуска выбранного профиля AVD. */
    void emulatorStateChanged(Emulator::State state);
    /** @brief Передаёт серийный номер загруженного профиля AVD. Выбор устройства выполняет получатель. */
    void emulatorReady(QString serial);
    /** @brief Сообщает об ошибке или отмене запуска. Причина передаётся через message(). */
    void emulatorFailed();
    /** @brief Передаёт серийный номер, уровень API и разделённый запятыми список ABI устройства. */
    void deviceInfo(QString serial,int api,QString abi);
    /**
     * @brief Сообщает о завершении анализа APK.
     * @param path Путь исходного запроса для сопоставления ответа с открытым файлом.
     * @param info Метаданные APK. Пустой словарь означает ошибку основного этапа анализа.
     * @param request Номер запроса, различающий повторные открытия одного пути.
     */
    void analyzed(QString path, QVariantMap info, quint64 request);
    /** @brief Передаёт версию установленного пакета. Пустая строка означает, что прочитать её не удалось. */
    void installedVersionReady(quint64 request, QString version);
    /** @brief Передаёт исходный путь к APK и результат установки без автоматического запуска. */
    void installed(QString path, bool success);
    /** @brief Для подписчиков, которым нужны исходные строки. Панель использует готовые порции. */
    void logLine(QString line);
    /** @brief Передаёт метрики пакета. В частичном результате могут отсутствовать загрузка CPU и объём памяти. */
    void metrics(QVariantMap data);
    /** @brief Передаёт локальный путь и признак успешной записи снимка. */
    void screenshotReady(QString path, bool ok);
    /** @brief Передаёт сообщение службы Android. При ошибке флаг error равен true. */
    void message(QString text, bool error);

private:
    /** @brief Владелец служб управления в потоке AndroidThread. */
    struct Worker;
    /** @brief Ставит команду в очередь рабочего потока и сразу возвращает управление окну. */
    template<typename F> void post(F command);
    /** @brief Делает недействительными запоздалые ответы текущего сеанса и отменяет поиск Activity. */
    void cancelLaunch();
    /** @brief Завершает текущий сеанс и снимает выбор после смены загрузки на том же порту. */
    void invalidateLaunch();

    QThread m_thread{this}; /**< Цикл событий AndroidThread. */
    Worker *const m_worker; /**< Удаляется в своём потоке при завершении цикла. */
    /** @brief Отправляет команды среды и хранит признак занятости для интерфейса. */
    Environment *const m_environment;
    DiagnosticsStream *const m_diagnostics; /**< Владеет отдельным потоком мониторинга. */
    QHash<QString, QString> m_deviceAvds; /**< Имена AVD в последнем списке устройств. */
    QHash<QString, QString> m_launchTokens; /**< Подтверждённые метки доступных эмуляторов. */
    QString m_selectedToken; /**< Идентификатор загрузки выбранного эмулятора. */
    bool m_isolated = false; /**< Режим профиля для подключения при поиске устройств. */
    Emulator::State m_state = Emulator::State::Idle; /**< Последний опубликованный этап загрузки. */
    QStringList m_profile; /**< Пути инструментов и параметры профиля для обнаружения смены настроек. */
    QString m_serial; /**< Выбранное устройство в потоке окна. */
    QString m_package; /**< Пакет наблюдаемого сеанса, пустой вне сеанса. */
    quint64 m_config = 0; /**< Поколение конфигурации для отклонения устаревших результатов поиска. */
    quint64 m_device = 0; /**< Поколение выбранного устройства. */
    quint64 m_session = 0; /**< Поколение сеанса для сообщений управления приложением. */
    quint64 m_request = 0; /**< Номер последнего запроса метаданных APK или установленной версии. */
};
