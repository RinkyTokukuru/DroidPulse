/** @file
 * @ingroup tests
 * @brief Определение путей, отображение данных и маскирование чувствительных значений.
 */
#pragma once

#include <QObject>

/**
 * @brief Определение путей, отображение данных и маскирование чувствительных значений.
 * @ingroup tests
 *
 * Набор CTest — `core`.
 */
class CoreTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Сравнивает пути для build и dist в тестовой копии проекта и при заданном APKLAB_DATA. */
    void projectDataLocation();
    /** @brief Проверяет пути инструментов внешнего SDK и обработку пустого пути. */
    void sdkTools();
    /** @brief Сверяет имена настроек и групп с форматом прежних сборок. */
    void settingsKeys();
    /** @brief Проверяет формат локального времени и размера файла. */
    void formatting();
    /** @brief Проверяет маскирование токена, заголовка авторизации и пароля в URL. */
    void redaction();
};
