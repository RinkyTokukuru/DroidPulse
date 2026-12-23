#include "diagnostics/inc/log_entry.hpp"
#include "diagnostics/inc/analyzer.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QRegularExpression>
#include <algorithm>

namespace Diagnostics {

int severity(const QString &level)
{
    return std::max(0, int(QStringLiteral("VDIWEF").indexOf(level)));
}

// Choreographer also reports delayed frames at INFO level. Preserve Android's
// original severity and keep this advice separate from failures and alerts.
int skippedFrames(const QString &tag, const QString &text)
{
    if (tag != "Choreographer" || !text.contains("Skipped")) return 0;
    static const QRegularExpression pattern(QStringLiteral(R"(\bSkipped\s+(\d+)\s+frames?\b)"));
    return pattern.match(text).captured(1).toInt();
}

bool LogEntry::error() const
{
    return level == "E" || level == "F" || !issue.isEmpty();
}

QString LogEntry::origin() const
{
    if (event) return QCoreApplication::translate("LogEntry", "Действие DroidPulse");
    return app ? QCoreApplication::translate("LogEntry", "Приложение")
               : QCoreApplication::translate("LogEntry", "Система");
}

QString LogEntry::adviceTitle() const
{
    if (skipped) return QCoreApplication::translate("LogEntry", "Пропущено кадров — %1").arg(skipped);
    return issueId.isEmpty() ? issue : Analyzer::issueTitle(issueId, issue);
}

bool LogEntry::same(const LogEntry &b) const
{
    return app == b.app && event == b.event && pid == b.pid && level == b.level
        && tag == b.tag && text == b.text;
}

QString LogEntry::line() const
{
    return time + "  " + level + "  " + pid + "  " + tag + ": " + text;
}

QVariantMap LogEntry::toMap() const
{
    QVariantMap record{{"ts",ts}, {"time",time}, {"level",level}, {"pid",pid}, {"tag",tag},
                       {"text",text}, {"app",app}, {"event",event}, {"issue",issue}};
    if (!issueId.isEmpty()) record.insert("issueId", issueId);
    return record;
}

LogEntry LogEntry::fromMap(const QVariantMap &m)
{
    LogEntry e;
    e.ts = m.value("ts").toLongLong();
    e.time = m.value("time").toString();
    if (e.time.isEmpty())
        e.time = QDateTime::fromMSecsSinceEpoch(e.ts).toString("HH:mm:ss.zzz");
    e.level = m.value("level").toString();
    e.pid = m.value("pid").toString();
    e.tag = m.value("tag").toString();
    e.text = m.value("text").toString();
    e.app = m.value("app").toBool();
    e.event = m.value("event").toBool();
    e.issueId = m.value("issueId").toString();
    const auto saved = m.value("issue").toString();
    if (e.issueId.isEmpty()) e.issueId = Analyzer::legacyIssueId(saved);
    e.issue = e.issueId.isEmpty() ? saved : Analyzer::issueTitle(e.issueId, saved);
    e.skipped = skippedFrames(e.tag, e.text);
    return e;
}

} // namespace Diagnostics
