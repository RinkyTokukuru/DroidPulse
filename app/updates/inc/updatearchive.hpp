/** @file
 * @ingroup updates
 * @brief Проверка структуры и распаковка архива обновления.
 */
#pragma once

#include <QString>

namespace Updates {
/**
 * @brief Распаковывает комплект в подкаталог DroidPulse без запуска программы.
 * @ingroup updates
 * Выполняется синхронно в рабочем потоке после проверки SHA-256 архива.
 * Переносит файлы в итоговый каталог только после проверки путей, размеров, CRC и версии.
 * @param archivePath Абсолютный путь к загруженному ZIP.
 * @param stageDir Абсолютный путь к отдельному пустому каталогу или каталогу только с этим ZIP.
 * @param version Ожидаемая версия вида 1.2.3 из описания выпуска.
 * @return Пустая строка при успехе или текст ошибки.
 */
QString unpack(const QString &archivePath, const QString &stageDir, const QString &version);
}
