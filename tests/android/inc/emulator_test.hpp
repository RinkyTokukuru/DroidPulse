/** @file
 * @ingroup tests
 * @brief Запуск виртуального телефона с имитацией ADB и Emulator.
 */
#pragma once

#include <QObject>

/**
 * @brief Запуск виртуального телефона с имитацией ADB и Emulator.
 * @ingroup tests
 *
 * Набор CTest — `emulator`.
 */
class EmulatorTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Задаёт варианты запуска, повторного подключения и недоступного ускорения. */
    void simulatedBoot_data();
    /** @brief Проверяет этапы запуска, аргументы процесса и защиту от повторной команды во время загрузки. */
    void simulatedBoot();
    /** @brief Проверяет смену режима, повторное сканирование и подмену процесса на прежнем порту. */
    void isolatedRouting();
    /** @brief Отменяет незавершённый поиск, проверяет ошибку профиля и повторяет запуск с теми же настройками. */
    void cancelSearchAndRetry();
    /** @brief Выбирает этапы запуска для синхронной смены профиля из обработчика сигнала. */
    void changeDuringSignal_data();
    /** @brief Проверяет, что после смены профиля старая попытка больше не запускает процесс и не публикует результат. */
    void changeDuringSignal();
};
