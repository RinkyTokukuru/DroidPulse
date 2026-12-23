/** @file
 * @ingroup tests
 * @brief Форматы отчёта, конфиденциальность и сохранность экспорта.
 */
#pragma once

#include <QObject>

/**
 * @brief Форматы отчёта, конфиденциальность и сохранность экспорта.
 * @ingroup tests
 *
 * Набор CTest — `report_exporter`.
 */
class ReportExporterTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Проверяет скрытие секретов в экспортируемых строках. */
    void secrets();
    /** @brief Сверяет снимок среды во всех форматах и в архиве, в том числе маскирование и экранирование HTML. */
    void exportFormats();
    /** @brief Чтение старого или неизвестного образа сохраняет журнал и исходный снимок SQLite. */
    void legacyImages();
    /** @brief Экспортирует 50 001 запись, выходя за пределы выборки для окна. */
    void largeSessionRetainsFullJournal();
    /** @brief При ошибочном идентификаторе сеанса сохраняет предыдущий отчёт. */
    void invalidSessionKeepsExistingExport();
    /** @brief Проверяет смену языка диагностики и отчёта без изменения журнала, заметок и базы. */
    void localizedReportsPreserveRawData();
};
