/** @file
 * @ingroup session
 * @brief Управление одним сеансом диагностики Android без зависимости от виджетов.
 */
#pragma once

#include <QObject>
#include <QVariantMap>
#include <functional>

class AndroidController;
class SessionStore;

/**
 * @ingroup session
 * @brief Согласует состояние Android, начало наблюдения, установку APK и запись истории.
 *
 * Работает в потоке владельца. AndroidController и SessionStore выполняют команды
 * в своих рабочих потоках и должны существовать до уничтожения контроллера сеанса.
 */
class SessionController final : public QObject
{
    Q_OBJECT
public:
    /** @brief Этапы сеанса. Recording означает запись диагностики, даже если APK остановлен. */
    enum class State {
        Idle,            ///< Нет текущего запроса.
        Preparing,       ///< Проверка среды и версии установленного пакета до создания записи в истории.
        StartingMonitor, ///< Запрос на запись сеанса отправлен, ожидается подтверждение запуска Logcat.
        Installing,      ///< Ожидается результат установки выбранного APK.
        Recording,       ///< Наблюдение активно, доступны команды работающего сеанса.
        Finishing        ///< Остаток журнала передаётся в очередь хранилища.
    };
    Q_ENUM(State)

    /** @brief Неизменные параметры одного запуска. */
    struct Request {
        QVariantMap apk;       ///< Метаданные APK, содержащие package, label и version.
        QString installPath;   ///< Пустой путь означает запуск уже установленного пакета.
        QString serial;        ///< Выбранное устройство ADB.
        QString avd;           ///< Имя обнаруженного AVD или пустая строка для внешнего устройства.
        QString configuredAvd; ///< Имя AVD активного профиля, для которого разрешена проверка среды.
        QString imageLabel;    ///< Полная подпись образа для записи о начале сеанса.
        int api = 0;           ///< Известный уровень Android API.
        QString abi;           ///< Известные архитектуры устройства.
        int configuredApi = 0; ///< Требуемый API для управляемого AVD, 0 без проверки.
        bool isolated = false; ///< Исключает запуск с посторонними APK в изолированном профиле.
        /** @brief Необязательное дополнение фактического снимка данными выбранного шаблона. */
        std::function<QVariantMap(QVariantMap)> describeEnvironment;
    };

    /** @brief Подписывается напрямую на журнал и измерения используемого контроллера Android. */
    SessionController(AndroidController &android, SessionStore &store, QObject *parent = nullptr);
    /** @brief Закрывает незавершённый сеанс до освобождения служб. */
    ~SessionController() override;

    /**
     * @brief Начинает сеанс в состоянии Idle для указанного пакета на выбранном устройстве.
     *
     * Пока служба среды занята или сеанс уже начат, повторный запрос игнорируется.
     * Для эмулятора активного профиля запрашивает снимок через Environment::inspect().
     * В изолированном режиме список сторонних пакетов должен быть доступен и может содержать
     * только проверяемое приложение. При отказе на этапе подготовки запись в истории не создаётся.
     */
    void start(Request request);
    /** @brief Повторяет запуск пакета, сохраняя текущую запись и мониторинг. */
    void launch();
    /**
     * @brief Синхронно принимает остаток диагностики и ставит записи в очередь SessionStore.
     *
     * Вызывайте перед просмотром или экспортом текущего сеанса. Следующий запрос в той же
     * очереди выполняется после записи этих данных. Сам flush() не ждёт завершения операций SQLite.
     */
    void flush();
    /** @brief Отменяет подготовку или завершает запись. Повторный вызов безопасен. */
    void finish();

    /** @brief Текущий этап процедуры запуска или завершения. */
    State state() const { return m_state; }
    /** @brief Можно начать другой сеанс или сменить конфигурацию. */
    bool idle() const { return m_state == State::Idle; }
    /** @brief Временная блокировка команд приложения во время перехода между этапами. */
    bool busy() const { return !idle() && m_state != State::Recording; }
    /** @brief Идентификатор сеанса от вызова SessionStore::startSession() до передачи последней порции. */
    QString id() const { return m_id; }
    /** @brief Последние измерения с отметкой времени для снимков и комментариев. */
    QVariantMap latestMetrics() const { return m_latest; }

signals:
    /** @brief Этап изменился, можно пересчитать доступность команд. */
    void stateChanged(SessionController::State state);
    /**
     * @brief Новый идентификатор уже доступен через id(), можно очистить журнал и графики.
     *
     * Сигнал приходит до подтверждения запуска Logcat. Ошибки записи в SQLite поступают
     * отдельно через SessionStore::storageError().
     */
    void recordingStarted(QString packageName);
    /** @brief Измерение с той же меткой времени, что и в хранилище. */
    void metrics(QVariantMap sample);
    /** @brief Уведомление уже отправлено в журнал, получателю достаточно показать его. */
    void message(QString text, bool error);

private:
    void setState(State next);
    void report(const QString &text, bool error = false);
    /**
     * @brief Берёт версию из устанавливаемого APK или запрашивает её у установленного пакета.
     *
     * Для асинхронного ответа сверяет номер запроса, попытку запуска, этап и серийный номер.
     * Если версию пакета прочитать не удалось, в истории она остаётся пустой.
     */
    void resolveVersion(const Request &request, QVariantMap snapshot);
    /** @brief Передаёт остаток прежнего журнала до назначения нового идентификатора и запуска Logcat. */
    void begin(const Request &request, QVariantMap snapshot, const QString &version);
    /** @brief При успехе разрешает установку или запуск APK. При отказе завершает начатую запись. */
    void monitorStarted(bool success);
    void installed(const QString &path, bool success);

    AndroidController &m_android;
    SessionStore &m_store;
    State m_state = State::Idle;
    quint64 m_attempt = 0; ///< Различает отменённые запросы к одному и тому же APK и устройству.
    QMetaObject::Connection m_inspection; ///< Ожидается ответ проверки среды или чтения версии.
    QString m_id, m_package, m_installPath;
    QVariantMap m_latest;
};
