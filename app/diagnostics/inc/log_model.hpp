/** @file
 * @ingroup diagnostics
 * @brief Табличная модель последних записей журнала.
 */

#pragma once

#include "diagnostics/inc/log_entry.hpp"

#include <QAbstractTableModel>

namespace Diagnostics {

/**
 * @ingroup diagnostics
 * @brief Хранит исходные строки и длины серий, чтобы повторы можно было раскрывать без перезагрузки.
 */
class LogModel final : public QAbstractTableModel {
public:
    /** Максимум строк в модели до фильтрации и группировки. */
    static constexpr int capacity = 20000;

    /** @return Число исходных строк в корне модели или ноль для дочернего индекса. */
    int rowCount(const QModelIndex &parent = {}) const override;
    /** @return Пять столбцов в корне модели или ноль для дочернего индекса. */
    int columnCount(const QModelIndex &parent = {}) const override;
    /** @return Заголовок горизонтального столбца для показа или пустое значение. */
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    /** @return Значение ячейки, цвет, выравнивание или описание проблемы для экранного диктора. */
    QVariant data(const QModelIndex &index, int role) const override;

    /** Очищает строки и сбрасывает сведения о последней серии. */
    void clear();

    /**
     * Добавляет записи, при необходимости удаляя старые строки блоками и пересчитывая крайние серии.
     * @param incoming Записи в порядке поступления, включая повторы.
     */
    void append(const QList<LogEntry> &incoming);

    /** @return Ссылка на принадлежащий модели список. После изменения модели индексы могут сместиться. */
    const QList<LogEntry> &entries() const { return rows; }
    /** @return true, если фильтр скрывает продолжения серий, а модель показывает счётчик. */
    bool grouped() const { return collapseRepeats; }
    /** Переключает показ повторов с сохранением всех строк. */
    void setGrouped(bool enabled);

private:
    /** Записи в исходном порядке, в том числе скрытые фильтром. */
    QList<LogEntry> rows;
    /** Признак сворачивания одинаковых соседних сообщений. */
    bool collapseRepeats{true};
    /** Индекс первой записи последней серии, если список непуст. */
    int tail{};
};

} // namespace Diagnostics
