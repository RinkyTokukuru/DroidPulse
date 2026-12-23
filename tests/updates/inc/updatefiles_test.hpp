/** @file
 * @ingroup tests
 * @brief Замена файлов установленного приложения и восстановление после ошибки.
 */
#pragma once

#include <QObject>

/**
 * @brief Замена файлов установленного приложения и восстановление после ошибки.
 * @ingroup tests
 *
 * Набор CTest — `updatefiles`.
 */
class UpdateFilesTest : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Проверяет успешную замену комплекта. */
    void successfulReplacement();
    /** @brief Имитирует ошибку перезапуска и проверяет откат. */
    void restartFailure();
    /** @brief Задаёт конфликтующие и недопустимые входные данные. */
    void refusesUnsafeInputs_data();
    /** @brief Проверяет отказ до небезопасной замены файлов. */
    void refusesUnsafeInputs();
    /** @brief Проверяет отказ при наличии жёстких ссылок. */
    void rejectsHardLinkedFiles();
};
