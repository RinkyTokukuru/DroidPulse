/** @file
 * @ingroup tests
 * @brief Управление средой через имитатор ADB.
 */
#pragma once

#include <QObject>

/**
 * @brief Проверяет адресацию команд и чтение состояния без подключения к Android.
 * @ingroup tests
 *
 * Набор CTest — environment.
 */
class EnvironmentTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Читает снимок, блокирует одновременный запрос и применяет выбранные изменения. */
    void inspectAndApply();
    /** @brief Проверяет прокси в GUI, отказ от запоздалого ответа и последовательность сигналов. */
    void queuedProxy();
    /** @brief Проверяет ответы образа без сервисов Google и необязательных параметров. */
    void missingSettings();
    /** @brief Отклоняет телефон и прерывает очередь при смене устройства или профиля. */
    void targetChanges();
    /** @brief Отклоняет недопустимые команды, пакеты, разрешения и типы значений. */
    void rejectInputs();
    /** @brief Проверяет установку и действия со сторонним пакетом. */
    void packageActions();
    /** @brief Проверяет остановку при ошибках Android, включая ошибку с нулевым кодом выхода. */
    void commandFailures();
};
