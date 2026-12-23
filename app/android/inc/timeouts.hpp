/** @file
 * @ingroup android
 * @brief Время ожидания команд Android и интервалы опроса.
 */
#pragma once

/** @brief Таймауты и интервалы Android в миллисекундах.
 * @ingroup android
 */
namespace Lab::Android::Timeouts {
inline constexpr int commandMs = 15000;          /**< Обычная команда ADB. */
inline constexpr int probeMs = 5000;             /**< Короткая проверка AVD, загрузки или версии пакета. */
inline constexpr int deviceInfoMs = 10000;       /**< Чтение API и ABI устройства. */
inline constexpr int installMs = 180000;         /**< Установка APK. */
inline constexpr int launchMs = 40000;           /**< Запуск приложения с ожиданием результата. */
inline constexpr int clearOrUninstallMs = 60000; /**< Очистка или удаление пакета в редакторе среды. */

inline constexpr int consoleMs = 5000;           /**< Получение порта консоли эмулятора. */
inline constexpr int accelerationMs = 15000;     /**< Проверка аппаратного ускорения. */
inline constexpr int bootPollMs = 3000;          /**< Период проверки загрузки Android. */
inline constexpr int bootMs = 180000;            /**< Общий срок ожидания загрузки. */
inline constexpr int sampleIntervalMs = 3000;    /**< Период сбора показателей. */
inline constexpr int detailIntervalMs = 5500;    /**< Минимальный интервал подробных измерений. */
inline constexpr int sampleMs = 8500;            /**< Ожидание ответа ADB с показателями. */
inline constexpr int logStopMs = 1000;           /**< Завершение процесса Logcat. */
inline constexpr int apkBadgingMs = 30000;       /**< Чтение сведений об APK с помощью AAPT2. */
inline constexpr int apkIconMs = 5000;           /**< Извлечение значка из архива APK. */
}
