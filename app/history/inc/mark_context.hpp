/** @file
 * @ingroup history
 * @brief Общий интервал журнала для просмотра и экспорта отметки.
 */
#pragma once

#include <QtGlobal>

namespace History {
/**
 * @brief Интервал журнала с включёнными границами в миллисекундах от эпохи Unix.
 * @ingroup history
 */
struct LogRange {
    /** @brief Начало интервала. */
    qint64 from;
    /** @brief Конец интервала. */
    qint64 to;
};

/** @brief Границы контекста отметки в журнале сеанса.
 * @ingroup history
 */
namespace MarkContext {
inline constexpr int beforeSeconds = 30; /**< Продолжительность до отметки в секундах. */
inline constexpr int afterSeconds = 10;  /**< Продолжительность после отметки в секундах. */

/** @brief Возвращает интервал с включёнными границами для отметки в миллисекундах от эпохи Unix. */
constexpr LogRange range(qint64 timestampMs)
{
    return {timestampMs - beforeSeconds * 1000, timestampMs + afterSeconds * 1000};
}
} // namespace MarkContext
} // namespace History
