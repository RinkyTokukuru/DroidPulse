/** @file
 * @ingroup history
 * @brief Потоковый экспорт отчёта о сеансе.
 */
#pragma once

#include <QString>

namespace History {
/**
 * @brief Синхронно формирует отчёт по отдельному снимку базы.
 * @ingroup history
 * Читает журнал без ограничения просмотра и маскирует секреты в текстовых полях.
 * Фактические условия запуска выводятся в HTML и TXT и в поле @c session.environment
 * файла JSON. Для ZIP освобождает снимок базы до запуска системного tar.exe.
 * @param databasePath Путь к существующему файлу истории SQLite.
 * @param id Идентификатор сеанса.
 * @param filePath Выходной файл с расширением HTML, TXT, JSON или ZIP.
 * @throws QString При отсутствии сеанса, ошибке чтения, записи или упаковки.
 */
void exportReport(const QString &databasePath, const QString &id, const QString &filePath);
} // namespace History
