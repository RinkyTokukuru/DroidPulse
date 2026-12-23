/** @file
 * @ingroup core
 * @brief Форматирование времени событий и размеров файлов.
 */
#pragma once

#include <QString>

/**
 * @brief Общие функции DroidPulse и параметры среды Android.
 * @ingroup core
 */
namespace Lab {
/**
 * @brief Переводит время события в местное время.
 * @ingroup core
 * @param timestamp Миллисекунды с начала эпохи Unix.
 * @return Строка `dd.MM.yyyy  HH:mm:ss` в русском интерфейсе, `yyyy-MM-dd  HH:mm:ss` в английском.
 */
QString clockText(qint64 timestamp);
/**
 * @brief Форматирует число байтов с единицей измерения на текущем языке приложения.
 * @ingroup core
 * @param bytes Размер файла в байтах.
 * @return Размер с автоматически выбранной единицей и точностью до одного десятичного знака.
 */
QString prettySize(qint64 bytes);
}
