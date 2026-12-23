/** @file
 * @ingroup tests
 * @brief Проверки панели журнала и передачи событий в хранилище.
 */
#pragma once

#include <QObject>

/**
 * @brief Проверки панели журнала и передачи событий в хранилище.
 * @ingroup tests
 *
 * Набор CTest — `diagnostics`.
 */
class DiagnosticsTest : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Воспроизводит вылет до получения PID приложения. */
    void crashBeforePid();
    /** @brief Проверяет фильтрацию, паузу, перезапуск и просмотр сохранённых записей. */
    void filterPauseRestartAndHistory();
    /** @brief Меняет произвольные уровни мышью и клавиатурой, не затрагивая запись журнала. */
    void independentLogLevels();
    /** @brief Отделяет совет о пропущенных кадрах от ошибок. */
    void frameAdviceIsNotAnError();
    /** @brief Проверяет определение запуска и зависания приложения. */
    void startupAndAnr();
    /** @brief Проверяет отображение сбоя, пересекающего границу порций. */
    void crashAcrossBatchBoundary();
    /** @brief Сверяет полноту записи при ограничении числа строк в таблице. */
    void boundedDisplayAndFullStorage();
    /** @brief Проверяет привязку живой панели, паузу, границы сеансов и возврат к автономному режиму. */
    void liveStreamBoundaries();
    /** @brief Меняет язык при паузе, сохраняя фильтры, выделение и исходный журнал. */
    void liveLanguageChange();
};
