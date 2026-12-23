#include "diagnostics/inc/log_filter.hpp"
#include "diagnostics/inc/log_model.hpp"

namespace Diagnostics {

LogFilter::LogFilter(LogModel &model) : source(model)
{
    setSourceModel(&source);
}

void LogFilter::setCriteria(const Criteria &criteria)
{
    beginFilterChange();
    options = criteria;
    endFilterChange(Direction::Rows);
}

bool LogFilter::filterAcceptsRow(int row, const QModelIndex &) const
{
    const auto &r = source.entries().at(row);
    if (source.grouped() && !r.count) return false;
    switch (options.category) {
    case Category::Application:
        if (!r.app && !r.event) return false;
        break;
    case Category::System:
        if (r.event) return false;
        break;
    case Category::Errors:
        if (!r.error() || (options.appErrorsOnly && !r.app)) return false;
        break;
    case Category::Actions:
        if (!r.event) return false;
        break;
    }
    if (!options.pid.isEmpty() && options.pid != r.pid) return false;
    if (options.levels != Lab::LogLevels::all && !(options.levels & (1 << severity(r.level)))) return false;
    return options.query.isEmpty() || r.text.contains(options.query, Qt::CaseInsensitive)
           || r.tag.contains(options.query, Qt::CaseInsensitive)
           || r.adviceTitle().contains(options.query, Qt::CaseInsensitive);
}

QString LogFilter::render(const QModelIndex &index) const
{
    const auto &r = source.entries().at(mapToSource(index).row());
    return r.line() + (source.grouped() && r.count > 1 ? QString(" (×%1)").arg(r.count) : QString());
}

} // namespace Diagnostics
