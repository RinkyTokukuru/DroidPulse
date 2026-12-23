/** @file
 * @ingroup tests
 * @brief Выполнение команд и завершение дочерних процессов.
 */
#pragma once

#include <QObject>

/**
 * @brief Выполнение команд и завершение дочерних процессов.
 * @ingroup tests
 *
 * Набор CTest — `process_runner`.
 */
class ProcessRunnerTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Задаёт успешный запуск, ошибки и превышение ограничений времени и объёма вывода. */
    void run_data();
    /** @brief Запускает копию тестового EXE и проверяет однократное завершение и освобождение процесса. */
    void run();
};
