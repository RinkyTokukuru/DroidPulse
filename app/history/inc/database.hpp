/** @file
 * @ingroup history
 * @brief Соединение с SQLite и создание схемы истории.
 */
#pragma once

#include <QSqlDatabase>

/**
 * @brief Хранение сеансов DroidPulse и формирование отчётов.
 * @ingroup history
 */
namespace History {
/**
 * @brief Владеет одним именованным соединением SQLite.
 * @ingroup history
 * Создавайте, используйте и уничтожайте объект в одном потоке.
 */
class Database final {
public:
    /**
     * @brief Режим соединения с историей.
     */
    enum class Mode {
        ReadWrite,    /**< Подготавливает схему, добавляет поле снимка среды в старые базы и включает WAL. */
        ReadSnapshot  /**< Первый запрос фиксирует снимок в транзакции только для чтения. */
    };

    /**
     * @brief Открывает базу в вызывающем потоке.
     * @param path Путь к файлу SQLite.
     * @param mode Режим работы с базой.
     * @throws QString Если не удалось подготовить каталог, соединение, схему или транзакцию.
     */
    explicit Database(const QString &path, Mode mode = Mode::ReadWrite);
    /** @brief Завершает чтение снимка, закрывает соединение и удаляет его из реестра Qt. */
    ~Database();
    Q_DISABLE_COPY_MOVE(Database)

    /**
     * @brief Даёт доступ к соединению в потоке владельца.
     * @return Ссылка, действительная до уничтожения объекта. Запросы нужно завершить раньше.
     */
    QSqlDatabase &connection() { return db; }

private:
    QSqlDatabase db; /**< Именованное соединение текущего потока. */
    const Mode mode; /**< Определяет, нужно ли завершить транзакцию чтения при закрытии. */
};
} // namespace History
