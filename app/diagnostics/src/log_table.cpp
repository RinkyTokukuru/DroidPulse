#include "diagnostics/inc/log_table.hpp"

#include <QPainter>

void LogTable::setEmptyText(const QString &text)
{
    emptyText = text;
    viewport()->update();
}

void LogTable::paintEvent(QPaintEvent *event)
{
    QTableView::paintEvent(event);
    if (emptyText.isEmpty() || !model() || model()->rowCount()) return;
    QPainter p(viewport());
    p.setPen(palette().color(QPalette::PlaceholderText));
    p.drawText(viewport()->rect().adjusted(6,0,-6,0), Qt::AlignCenter | Qt::TextWordWrap, emptyText);
}
