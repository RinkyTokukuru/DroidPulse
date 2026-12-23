/** @file
 * @ingroup tests
 * @brief Совместная работа служб AndroidController на временном SDK.
 */
#pragma once

#include <QObject>

/**
 * @brief Совместная работа служб AndroidController на временном SDK.
 * @ingroup tests
 *
 * Набор CTest — `android`.
 */
class AndroidTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Проверяет отказ от выполнения команд без выбранного устройства. */
    void noCommandsWithoutTarget();
    /** @brief Проходит от обнаружения устройства до установки, перезапуска, чтения Logcat и снимка экрана. */
    void simulatedAdb();
    /** @brief Возвращает ответ старой установки после успешной новой установки того же APK. */
    void staleInstall();
    /** @brief Закрывает контроллер при запуске потоков и при первой ошибке без ожидания событий GUI. */
    void immediateShutdown();
};
