/** @file
 * @ingroup tests
 * @brief Запись истории в рабочем потоке и согласованное чтение SQLite.
 */
#pragma once

#include <QObject>

/**
 * @brief Запись истории в рабочем потоке и согласованное чтение SQLite.
 * @ingroup tests
 *
 * Набор CTest — `history`.
 */
class HistoryTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Закрывает хранилище с непустой очередью и проверяет сохранённые записи. */
    void queuedWritesSurviveShutdown();
    /** @brief Удаляет записи по пути, проверяет сохранность APK и сеанса, перезапуск и повторное добавление. */
    void removeApkFromLibrary();
    /** @brief Ошибки хранилища не должны порождать новые записи журнала. */
    void storageErrorsAreSeparate();
    /** @brief Проверяет чтение старой схемы без записи и обновление базы с сохранением прежних данных. */
    void legacySessionMigration();
    /** @brief Сверяет условия запуска в SQLite и сигнале после перезапуска, включая типы и исключение путей к APK. */
    void environmentRoundTrip();
    /** @brief Исключает повтор неполного снимка и хранение списка приложений внешнего устройства. */
    void environmentValidation();
    /** @brief Отличает API образа в профиле от измерений устройства, включая прежние снимки. */
    void androidImages();
    /** @brief Проверяет неизменность снимка при параллельной записи и закрытие соединений. */
    void readSnapshotIsIsolated();
};
