/** @file
 * @ingroup tests
 * @brief Выбор нужного AVD среди нескольких устройств.
 */
#pragma once

#include <QObject>

/**
 * @brief Выбор нужного AVD среди нескольких устройств.
 * @ingroup tests
 *
 * Набор CTest — `routing`.
 */
class RoutingTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Проверяет, что соответствия серийных номеров и профилей готовы до отправки сигнала. */
    void snapshotBeforeSignal();
    /** @brief Меняет конфигурацию во время запроса имён и проверяет отбрасывание старых ответов. */
    void changeWhileResolving();
    /** @brief Находит уже запущенный профиль без повторного запуска эмулятора. */
    void runningProfile();
};
