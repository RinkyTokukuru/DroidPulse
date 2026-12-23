/** @file
 * @ingroup tests
 * @brief Отмена запросов ADB при смене устройства или сеанса.
 */
#pragma once

#include <QObject>

/**
 * @brief Отмена запросов ADB при смене устройства или сеанса.
 * @ingroup tests
 *
 * Набор CTest — `adb`.
 */
class AdbTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Ответ с прежнего устройства не должен записать снимок в файл. */
    void discardReplyAfterDeviceChange();
    /** @brief Закрывает сеанс между поиском Activity и командой запуска. */
    void endSessionDuringLaunch();
};
