/** @file
 * @ingroup tests
 * @brief Распознавание проблем в потоке событий без создания окна.
 */
#pragma once

#include <QObject>

/**
 * @brief Распознавание проблем в потоке событий без создания окна.
 * @ingroup tests
 *
 * Набор CTest — `analyzer`.
 */
class AnalyzerTest : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Связывает ошибки с выбранным пакетом. */
    void errorsForSelectedPackage();
    /** @brief Проверяет позднее появление PID и подавление повторных оповещений. */
    void latePidAndDeduplication();
    /** @brief Разделяет заголовок сбоя и продолжение стека границей порций. */
    void fatalHeaderAtBatchBoundary();
    /** @brief Восстанавливает подсказку о пропущенных кадрах. */
    void restoreFrameAdvice();
    /** @brief Объединяет повторяющиеся строки из соседних порций. */
    void groupRepeatsAcrossBatches();
    /** @brief Сверяет порядок и содержимое порций после синхронного завершения и следующего запуска таймера. */
    void streamDrainsWithoutDuplicates();
    /** @brief Проверяет повторную синхронизацию из обработчика порции без потерь и взаимных блокировок. */
    void streamNestedFlush();
    /** @brief Проверяет порядок сообщений об ошибке запуска и подавление подтверждений отменённого сеанса. */
    void streamStartFailureAndCancel();
};
