/** @file
 * @ingroup updates
 * @brief Ограничения проверки выпуска, получения и установки обновления.
 */
#pragma once

#include <QtGlobal>

/** @brief Пределы размеров включительны. Время указано в миллисекундах, кроме интервала проверки.
 * @ingroup updates
 */
namespace Updates::Limits {
inline constexpr qint64 MiB = 1024 * 1024;             /**< Число байтов в мебибайте. */
inline constexpr qint64 maxArchiveBytes = 128 * MiB;   /**< Предел ZIP при выборе выпуска и перед распаковкой. */
inline constexpr qint64 maxMetadataBytes = 2 * MiB;    /**< Описание выпуска. */
inline constexpr int maxOtherBodyBytes = 64 * 1024;   /**< Тело ответа HTTP с кодом, отличным от 200. */
inline constexpr int maxRedirects = 4;                 /**< Переходы при загрузке ZIP. */
inline constexpr int readBufferBytes = 512 * 1024;     /**< Буфер сетевого ответа. */
inline constexpr int transferBlockBytes = 64 * 1024;   /**< Блок чтения сетевого ответа. */
inline constexpr int metadataDeadlineMs = 30000;       /**< Общее время получения описания. */
inline constexpr int archiveDeadlineMs = 300000;       /**< Общее время загрузки с перенаправлениями. */
inline constexpr int metadataIdleMs = 15000;           /**< Ожидание данных описания. */
inline constexpr int archiveIdleMs = 60000;            /**< Ожидание данных архива. */
inline constexpr int cancelPollMs = 100;               /**< Период проверки отмены и общего срока. */
inline constexpr int progressIntervalMs = 100;         /**< Минимальный интервал промежуточных уведомлений. */
inline constexpr int checkIntervalSeconds = 24 * 60 * 60; /**< Интервал фоновых проверок в секундах. */

inline constexpr qint64 maxFileBytes = 96 * MiB;       /**< Один распакованный файл. */
inline constexpr qint64 maxTotalBytes = 256 * MiB;     /**< Сумма размеров распакованных файлов. */
inline constexpr int maxEntries = 1024;                /**< Записи ZIP, включая папки. */
inline constexpr int maxNameLength = 180;              /**< Длина пути внутри ZIP в символах. */
inline constexpr int maxSeparators = 8;                /**< Число разделителей пути внутри ZIP. */
inline constexpr int extractBlockBytes = 64 * 1024;    /**< Блок потоковой распаковки. */
inline constexpr int unpackDeadlineMs = 120000;        /**< Общее время проверки и распаковки ZIP. */
inline constexpr int maxVersionBytes = 64;             /**< Размер файла DroidPulse.version. */
inline constexpr qint64 maxManifestBytes = MiB;        /**< Размер файла DroidPulse.files. */
inline constexpr int launchTimeoutMs = 20000;          /**< Ожидание подтверждения запуска. */
inline constexpr int exitTimeoutMs = 30000;            /**< Ожидание закрытия предыдущей версии. */
inline constexpr int cleanupPollMs = 500;              /**< Период проверки завершения установщика. */
} // namespace Updates::Limits
