/** @file
 * @ingroup core
 * @brief Общая маска независимых уровней Logcat для просмотра, профилей и истории.
 */
#pragma once

/** @brief Биты от младшего к старшему соответствуют V, D, I, W, E и F.
 * @ingroup core
 */
namespace Lab::LogLevels {
/** @brief Все уровни, включая Verbose. */
inline constexpr int all = 63;

/** @brief Переводит порог старого профиля в маску, при неверном пороге возвращает ноль. */
constexpr int fromThreshold(int old)
{
    return old >= 0 && old <= 5 ? all & ~((1 << old) - 1) : 0;
}

/** @brief Выбран хотя бы один уровень, посторонних битов нет. */
constexpr bool valid(int mask)
{
    return mask > 0 && mask <= all;
}
}
