/** @file
 * @ingroup history
 * @brief Запросы к библиотеке APK и записям сеансов.
 */
#pragma once

#include "history/inc/mark_context.hpp"

#include <QVariant>
#include <functional>
#include <optional>

class QSqlDatabase;

namespace History {
class Database;

/**
 * @brief Тип записи в столбце @c items.kind базы истории.
 * @ingroup history
 * Числовые значения входят в формат базы.
 */
enum class ItemKind {
    Log = 0,    /**< Строка журнала. */
    Metric = 1, /**< Измерение ресурсов. */
    Mark = 2    /**< Отметка пользователя. */
};

/**
 * @brief Данные для просмотра одного сеанса в порядке добавления.
 * @ingroup history
 */
struct SessionView {
    /** @brief Последние 50 000 строк журнала или весь журнал, если он короче. */
    QVariantList logs;
    /** @brief Все замеры ресурсов за сеанс. */
    QVariantList metrics;
    /** @brief Все пользовательские отметки за сеанс. */
    QVariantList marks;
    /** @brief Истина, если более ранние строки журнала остались за пределами выборки. */
    bool truncated = false;
    /** @brief Условия запуска, пустой словарь для сеанса без снимка среды. */
    QVariantMap environment;
};

/**
 * @brief Синхронно выполняет запросы в потоке соединения.
 * @ingroup history
 * Соединение остаётся у владельца. Ошибки SQL и повреждённые записи
 * передаются вызывающему коду как исключения типа QString.
 */
class Repository final {
public:
    /**
     * @brief Связывает запросы с открытой базой.
     * @param database Владелец соединения, который должен существовать дольше репозитория.
     */
    explicit Repository(Database &database);

    /**
     * @brief Добавляет APK или обновляет запись по пути без учёта регистра.
     * @param path Путь к APK.
     * @param info Метаданные с полями package, label и version.
     */
    void saveApk(const QString &path, const QVariantMap &info);
    /**
     * @brief Удаляет одну запись библиотеки, сохраняя файл APK и историю сеансов.
     * @param path Путь из библиотеки. Если записи уже нет, запрос ничего не меняет.
     */
    void removeApk(const QString &path);
    /** @brief Возвращает библиотеку APK в порядке от последнего сохранения к первому. */
    QVariantList library() const;
    /** @brief Возвращает список сеансов от самого нового к самому старому. */
    QVariantList sessions() const;
    /**
     * @brief Вставляет запись о начале сеанса.
     * @param id Уникальный идентификатор сеанса.
     * @param packageName Имя пакета Android.
     * @param label Отображаемое название приложения.
     * @param version Версия приложения.
     * @param device Обозначение устройства.
     * @param start Начало сеанса в миллисекундах от эпохи Unix.
     * @param environment Снимок среды. В базу попадают только известные параметры без путей к APK.
     */
    void startSession(const QString &id, const QString &packageName, const QString &label,
                      const QString &version, const QString &device, qint64 start,
                      const QVariantMap &environment = {});
    /**
     * @brief Записывает время завершения только для открытого сеанса.
     * @param id Идентификатор сеанса.
     * @param end Время завершения в миллисекундах от эпохи Unix.
     */
    void finishSession(const QString &id, qint64 end);
    /**
     * @brief Сохраняет пакет однотипных записей в одной транзакции.
     * @param id Идентификатор существующего сеанса.
     * @param kind Вид всех записей в пакете.
     * @param values Список словарей. Если поля ts нет, подставляется текущее время в миллисекундах от эпохи Unix.
     */
    void insertRecords(const QString &id, ItemKind kind, const QVariantList &values);
    /**
     * @brief Загружает данные сеанса для просмотра с ограничением длины журнала.
     * @param id Идентификатор сеанса.
     * @return Записи, снимок среды и признак усечения журнала.
     * @throws QString Если сеанс отсутствует или данные не удалось прочитать.
     */
    SessionView loadSession(const QString &id) const;

    /** @brief Обработчик одной записи, вызываемый синхронно при чтении результата запроса. */
    using Visitor = std::function<void(QVariantMap)>;
    /**
     * @brief Возвращает сведения о сеансе без журнала, замеров и отметок. При наличии снимка добавляет словарь @c environment.
     * @throws QString Если сеанс отсутствует или запрос завершился ошибкой.
     */
    QVariantMap session(const QString &id) const;
    /** @brief Возвращает все отметки сеанса в порядке добавления. */
    QVariantList marks(const QString &id) const;
    /**
     * @brief Читает строки журнала по одной без ограничения просмотра.
     * @param id Идентификатор сеанса.
     * @param visit Обработчик очередной строки.
     * @param range При наличии интервала строки идут по времени, иначе по порядку добавления.
     */
    void forEachLog(const QString &id, const Visitor &visit,
                    std::optional<LogRange> range = std::nullopt) const;
    /**
     * @brief Читает замеры ресурсов по одному в порядке добавления.
     * @param id Идентификатор сеанса.
     * @param visit Обработчик очередного замера.
     */
    void forEachMetric(const QString &id, const Visitor &visit) const;

private:
    QSqlDatabase &db; /**< Заимствованное соединение. Его владелец должен пережить объект запросов. */
};
} // namespace History
