/** @file
 * @ingroup diagnostics
 * @brief Таблица журнала с пояснением для пустой выборки.
 */
#pragma once

#include <QTableView>

/**
 * @ingroup diagnostics
 * @brief Таблица журнала со статусом пустой выборки.
 */
class LogTable final : public QTableView {
    Q_OBJECT
public:
    /** Использует конструкторы QTableView с обычным владением через родителя Qt. */
    using QTableView::QTableView;
    /** Сохраняет текст для пустой таблицы и запрашивает перерисовку. */
    void setEmptyText(const QString &text);

protected:
    /** После стандартной отрисовки показывает статус, если в модели нет строк. */
    void paintEvent(QPaintEvent *event) override;

private:
    /** Статус пустой выборки для текущей вкладки и фильтров. */
    QString emptyText;
};
