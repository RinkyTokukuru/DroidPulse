/** @file
 * @ingroup history
 * @brief Фоновая запись, чтение и экспорт истории DroidPulse.
 */
#pragma once

#include <QObject>
#include <QThread>
#include <QVariant>

/**
 * @brief Ставит операции с историей в очередь рабочего потока.
 * @ingroup history
 * Экспорт выполняется отдельно, по одному отчёту за раз.
 * Результаты чтения и ошибки передаются сигналами.
 */
class SessionStore final : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Запускает поток истории. База открывается при первой операции.
     * @param dataDir Каталог для файла history.sqlite.
     * @param parent Родитель объекта в Qt.
     */
    explicit SessionStore(const QString &dataDir, QObject *parent = nullptr);
    /** @brief Дожидается выполнения очереди и экспорта, закрывает базу и останавливает поток. */
    ~SessionStore() override;

    /**
     * @brief Сохраняет APK и запрашивает обновлённую библиотеку.
     * @param path Путь к APK, по которому обновляется запись.
     * @param info Сведения о пакете, названии и версии приложения.
     */
    void saveApk(const QString &path, const QVariantMap &info);
    /**
     * @brief Ставит в очередь удаление записи и запрашивает обновлённую библиотеку.
     * @param path Сохранённый путь к APK, даже если файла уже нет на диске.
     */
    void removeApk(const QString &path);
    /** @brief Запрашивает список APK для сигнала libraryReady(). */
    void refreshLibrary();
    /** @brief Запрашивает список сеансов для сигнала sessionsReady(). */
    void refreshSessions();
    /**
     * @brief Назначает идентификатор и ставит запись о начале сеанса в очередь.
     * @param packageName Имя пакета Android.
     * @param label Отображаемое название приложения.
     * @param version Версия приложения.
     * @param device Обозначение устройства.
     * @param environment Фактические условия на момент запуска. При отсутствии снимка передайте пустой словарь.
     * @return Идентификатор сеанса. Его можно использовать сразу, не дожидаясь записи в базу.
     */
    QString startSession(const QString &packageName, const QString &label,
                         const QString &version, const QString &device, const QVariantMap &environment = {});
    /** @brief Запоминает время завершения сеанса и запрашивает обновлённый список сеансов. */
    void finishSession(const QString &id);
    /** @brief Ставит непустой пакет строк журнала в очередь записи для указанного сеанса. */
    void addLogs(const QString &id, const QVariantList &logs);
    /** @brief Ставит один замер ресурсов в очередь записи для указанного сеанса. */
    void addMetrics(const QString &id, const QVariantMap &metrics);
    /**
     * @brief Сохраняет отметку вместе с замером и путём к снимку экрана.
     * @param id Идентификатор сеанса.
     * @param ts Момент отметки в миллисекундах от эпохи Unix.
     * @param note Текст заметки.
     * @param screenshot Путь к снимку, который будет прочитан при экспорте.
     * @param metrics Показатели ресурсов в момент отметки.
     */
    void addMark(const QString &id, qint64 ts, const QString &note,
                 const QString &screenshot, const QVariantMap &metrics);
    /** @brief Запрашивает данные для sessionReady(). Об усечении журнала сообщает через message(). */
    void loadSession(const QString &id);
    /**
     * @brief Ставит экспорт в очередь после ранее запрошенных операций с базой.
     * Все части отчёта используют язык, выбранный на момент запроса.
     * @param id Идентификатор сеанса.
     * @param filePath Путь к файлу HTML, TXT, JSON или ZIP. Результат передаётся через message().
     */
    void exportSession(const QString &id, const QString &filePath);

signals:
    /** @brief Передаёт список APK от последнего сохранённого к первому. */
    void libraryReady(QVariantList items);
    /** @brief Передаёт сведения о сеансах от самого нового к самому старому. */
    void sessionsReady(QVariantList sessions);
    /**
     * @brief Передаёт данные для просмотра сеанса.
     * @param id Идентификатор загруженного сеанса.
     * @param logs До 50 000 последних строк для контекста отметок. Таблица берёт из них до Diagnostics::LogModel::capacity.
     * @param metrics Все замеры ресурсов.
     * @param marks Все пользовательские отметки.
     * @param environment Снимок среды при запуске или пустой словарь для сеанса без снимка.
     * @param truncated В начале журнала есть строки, не вошедшие даже в выборку для отметок.
     */
    void sessionReady(QString id, QVariantList logs, QVariantList metrics, QVariantList marks,
                      QVariantMap environment, bool truncated);
    /** @brief Ошибка самой базы. Показывается без повторной записи в это же хранилище. */
    void storageError(QString text);
    /**
     * @brief Сообщает об усечении журнала или результате экспорта.
     * @param text Сообщение для пользователя.
     * @param error Истина при ошибке операции.
     */
    void message(QString text, bool error);

private:
    /**
     * @brief Обрабатывает очередь, владеет соединением SQLite и пулом экспорта.
     * @ingroup history
     */
    struct Worker;
    /** @brief Рабочий объект удаляется при завершении потока. */
    Worker *worker;
    /** @brief Поток последовательной обработки запросов к истории. */
    QThread thread;
};
