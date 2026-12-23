#include "diagnostics/inc/log_model.hpp"

#include <QCoreApplication>
#include <QColor>
#include <QGuiApplication>
#include <QPalette>
#include <algorithm>
#include <utility>

namespace Diagnostics {

int LogModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : rows.size();
}

int LogModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : 5;
}

void LogModel::setGrouped(bool enabled)
{
    if (collapseRepeats == enabled) return;
    collapseRepeats = enabled;
    if (!rows.isEmpty()) emit dataChanged(index(0, 4), index(rowCount() - 1, 4), {Qt::DisplayRole});
}

QVariant LogModel::headerData(int i, Qt::Orientation o, int role) const
{
    if (o == Qt::Horizontal && role == Qt::TextAlignmentRole && i >= 0 && i < columnCount())
        return i == 1 || i == 2 ? int(Qt::AlignCenter) : int(Qt::AlignLeft | Qt::AlignVCenter);
    if (o != Qt::Horizontal || role != Qt::DisplayRole) return {};
    switch (i) {
    case 0: return QCoreApplication::translate("LogModel", "Время");
    case 1: return QCoreApplication::translate("LogModel", "Тип");
    case 2: return QStringLiteral("PID");
    case 3: return QCoreApplication::translate("LogModel", "Тег");
    case 4: return QCoreApplication::translate("LogModel", "Сообщение");
    default: return {};
    }
}

QVariant LogModel::data(const QModelIndex &i, int role) const
{
    if (!i.isValid()) return {};
    const auto &r = rows.at(i.row());
    if (role == Qt::ForegroundRole) {
        const auto palette = QGuiApplication::palette();
        const bool dark = palette.color(QPalette::Base).lightness() < 128;
        if (i.column() == 0 || i.column() == 2) return QColor(dark ? "#bcaec6" : "#746777");
        if (r.error()) return QColor(dark ? "#ff9c93" : "#a52c20");
        if (r.level == "W" || r.skipped) return QColor(dark ? "#f7c37a" : "#814809");
        if (r.event || i.column() == 3) return QColor(dark ? "#dbbbf4" : "#562f63");
        return severity(r.level) < 2 ? QColor(dark ? "#c8bbd0" : "#675b6b") : palette.color(QPalette::Text);
    }
    if (role == Qt::TextAlignmentRole && (i.column() == 1 || i.column() == 2))
        return int(Qt::AlignCenter);
    if (role == Qt::AccessibleDescriptionRole && i.column() == 4) return r.adviceTitle();
    if (role != Qt::DisplayRole) return {};
    switch (i.column()) {
    case 0: return r.time.section(' ', -1);
    case 1: return r.level;
    case 2: return r.pid;
    case 3: return r.tag;
    default: return grouped() && r.count > 1 ? QString("×%1   %2").arg(r.count).arg(r.text) : r.text;
    }
}

void LogModel::clear()
{
    beginResetModel();
    rows.clear();
    tail = 0;
    endResetModel();
}

void LogModel::append(const QList<LogEntry> &incoming)
{
    if (incoming.isEmpty()) return;
    const int offset = std::max(0, int(incoming.size()) - capacity);
    const int size = int(incoming.size()) - offset;
    const int excess = rowCount() + size - capacity;
    if (excess > 0) {
        const int trim = std::min(rowCount(), std::max(1024, excess));
        beginRemoveRows({}, 0, trim - 1);
        rows.remove(0, trim);
        tail = std::max(0, tail - trim);
        if (!rows.isEmpty() && !rows.first().count) {
            int n = 1;
            while (n < rowCount() && !rows.at(n).count) ++n;
            rows.first().count = n;
        }
        endRemoveRows();
        if (!rows.isEmpty()) emit dataChanged(index(0,0), index(0,4));
    }
    const int oldTail = tail;
    const bool updateTail = !rows.isEmpty() && rows.last().same(incoming.at(offset));
    beginInsertRows({}, rowCount(), rowCount() + size - 1);
    for (int i = offset; i < incoming.size(); ++i) {
        LogEntry r = incoming.at(i);
        if (!rows.isEmpty() && rows.last().same(r)) {
            ++rows[tail].count;
            r.count = 0;
        } else {
            tail = rowCount();
        }
        rows.append(std::move(r));
    }
    endInsertRows();
    if (updateTail) emit dataChanged(index(oldTail,4), index(oldTail,4));
}

} // namespace Diagnostics
