/** @file
 * @ingroup android
 * @brief Диапазоны параметров виртуального устройства.
 */
#pragma once

#include <QSize>

/** @brief Границы для явно заданных значений. Нулевые значения отдельно обрабатывает Config.
 * @ingroup android
 */
namespace Lab::Android::HardwareLimits {
inline constexpr int minRamMiB = 1536;   /**< Минимальный объём памяти в МиБ. */
inline constexpr int maxRamMiB = 8192;   /**< Максимальный объём памяти в МиБ. */
inline constexpr int minCores = 1;       /**< Минимальное число виртуальных ядер. */
inline constexpr int maxCores = 8;       /**< Максимальное число виртуальных ядер. */
inline constexpr int minDimension = 320; /**< Минимальная длина стороны экрана в пикселях. */
inline constexpr int maxDimension = 3840; /**< Максимальная длина стороны экрана в пикселях. */
inline constexpr int minDpi = 120;       /**< Минимальная плотность пикселей на дюйм. */
inline constexpr int maxDpi = 640;       /**< Максимальная плотность пикселей на дюйм. */
inline constexpr QSize defaultScreen{720, 1280}; /**< Размер экрана при отсутствии данных AVD. */
inline constexpr int defaultDpi = 320;   /**< Плотность экрана нового AVD. */

/** @brief Проверяет диапазон и чётность ширины или высоты экрана. */
constexpr bool validDimension(int pixels)
{
    return pixels >= minDimension && pixels <= maxDimension && pixels % 2 == 0;
}
}
