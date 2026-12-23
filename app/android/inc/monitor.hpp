/** @file
 * @ingroup android
 * @brief Поток Logcat и периодические измерения ресурсов приложения.
 */
#pragma once

#include <QElapsedTimer>
#include <QTimer>
#include <QUuid>
#include <QVariantMap>

class Adb;
class QProcess;

/**
 * @brief Собирает журнал устройства и метрики одного пакета за сеанс.
 * @ingroup android
 * Владеет процессом Logcat. Клиент Adb и монитор работают в одном потоке диагностики.
 */
class Monitor final : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Настраивает трёхсекундный интервал опроса без запуска наблюдения.
     * @param adb Клиент выбранного устройства в потоке диагностики. Владение остаётся у вызывающего кода.
     * @param parent Родитель QObject.
     */
    explicit Monitor(Adb &adb, QObject *parent = nullptr);
    /** @brief Отключает обработчики дочерних процессов и завершает оставшиеся процессы Logcat. */
    ~Monitor() override;
    /** @brief Возвращает причину отказа в наблюдении или пустую строку для допустимого запроса. */
    static QString validationError(const QString &packageName, const QString &adbPath, const QString &serial);
    /**
     * @brief Проверяет имя пакета и наличие выбранного устройства, затем запускает Logcat и первый опрос.
     * При ошибке проверки сохраняет текущий сеанс. Повторный запуск для активного пакета пропускается.
     */
    void beginMonitor(const QString &packageName);
    /**
     * @brief Делает прежние ответы недействительными и останавливает сбор.
     * Очищает накопленные метрики и незавершённую строку журнала.
     */
    void endMonitor();
    /** @brief Разбирает уже доступные строки процесса без ожидания новых данных от устройства. */
    void drain();
    /** @brief Запрашивает подробный опрос после изменения состояния наблюдаемого пакета. */
    void refresh(const QString &packageName);

signals:
    /** @brief Подтверждает первый запуск Logcat после проверки загрузки эмулятора. */
    void monitorStarted(bool success);
    /** @brief Сбор остановлен из-за смены boot_id на выбранном порту. */
    void launchChanged();
    /**
     * @brief Передаёт целую непустую строку Logcat без перевода строки и служебных разделителей буферов.
     * Строки могут принадлежать другим приложениям на том же устройстве.
     */
    void logLine(QString line);
    /**
     * @brief Передаёт результаты опроса или новый PID, обнаруженный в Logcat.
     * Поля `cpu` и `ram` присутствуют только при наличии соответствующего измерения.
     */
    void metrics(QVariantMap data);
    /** @brief Сообщает об ошибке запуска, потере потока Logcat или восстановлении соединения. */
    void message(QString text, bool error);

private:
    /** @brief Проверяет boot_id в том же сеансе adb shell, в котором будет выполнена команда. */
    QString launchGuard() const;
    /** @brief Сверяет первую строку ответа и останавливает сбор при смене загрузки. */
    bool acceptLaunch(const QByteArray &line);
    /** @brief Подключается к буферам main, system и crash. После разрыва следующий опрос повторит подключение. */
    void startLogcat();
    /** @brief Разрешает запуск приложения и опрос метрик после подтверждения устройства. */
    void logcatReady();
    /**
     * @brief Собирает строки UTF-8 из порций вывода, сохраняя незавершённый хвост.
     * При обнаружении нового PID публикует обновлённые метрики до соответствующей строки журнала.
     */
    void consumeLogcat();
    /**
     * @brief Проверяет PID и при необходимости запрашивает подробные отчёты dumpsys.
     * Смена PID ускоряет очередное измерение. Ответы предыдущих сеансов отбрасываются.
     */
    void sample();
    /** @brief Независимый клиент ADB для выполнения команд опроса. */
    Adb &m_adb;
    /** @brief Имя наблюдаемого пакета или пустая строка вне сеанса. */
    QString m_package;
    QUuid m_bootId; /**< Одна загрузка на весь сеанс, в том числе после разрыва Logcat. */
    bool m_emulator = false; /**< Для физических устройств проверка boot_id не нужна. */
    bool m_waitingForBootId = false; /**< До конца первой строки Logcat данные не публикуются. */
    /** @brief Запускает опрос примерно раз в три секунды. */
    QTimer m_sampleTimer;
    /** @brief Время с начала подробного опроса. Сброс заставляет запросить подробности при следующей проверке. */
    QElapsedTimer m_detailAge;
    /** @brief Текущий дочерний процесс Logcat или nullptr до подключения и после разрыва. */
    QProcess *m_logcat = nullptr;
    /** @brief Байты незавершённой строки между чтениями стандартного вывода. */
    QByteArray m_pending;
    /** @brief Последние метрики и известные сведения об API и ABI устройства. */
    QVariantMap m_lastMetrics;
    /** @brief Номер сеанса для проверки ответов ADB и обработки смены сеанса внутри сигнала. */
    quint64 m_session = 0;
    /** @brief Предотвращает параллельные опросы метрик текущего сеанса. */
    bool m_sampling = false;
    /** @brief Переподключение после обрыва не должно запускать установку APK повторно. */
    bool m_startPending = false;
    /** @brief Подавляет повторные сообщения о потере Logcat до прихода новых данных. */
    bool m_logError = false;
};
