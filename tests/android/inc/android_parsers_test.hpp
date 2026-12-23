/** @file
 * @ingroup tests
 * @brief Разбор текстовых ответов ADB, AAPT2 и Android Emulator без запуска инструментов.
 */
#pragma once

#include <QObject>

/**
 * @brief Разбор текстовых ответов ADB, AAPT2 и Android Emulator без запуска инструментов.
 * @ingroup tests
 *
 * Набор CTest — `android_parsers`.
 */
class AndroidParsersTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Отсекает некорректные имена пакетов до вызова команд. */
    void validPackageNames();
    /** @brief Оставляет только доступные устройства без повторов. */
    void deviceDiscovery();
    /** @brief Проверяет извлечение полей манифеста, разрешений и иконки. */
    void manifestFields();
    /** @brief Отличает версию установленного пакета от соседних и скрытых системных пакетов. */
    void installedVersion();
    /** @brief Сверяет имена компонентов во вложенных узлах манифеста. */
    void nestedComponents();
    /** @brief Суммирует ресурсы основного и дочерних процессов приложения. */
    void multiProcess();
    /** @brief Отличает измерения одного процесса от отсутствия пакета. */
    void singleProcess();
    /** @brief Проверяет ответ консоли AVD, доступность ускорения, поворот и время запуска. */
    void commandReplies();
    /** @brief Различает PID основного процесса, дочернего процесса и постороннего пакета. */
    void logcatProcesses();
};
