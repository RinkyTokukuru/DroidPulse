#include "history/inc/repository.hpp"
#include "history/inc/database.hpp"
#include "history/inc/session_environment.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <algorithm>
#include <utility>

namespace History {
namespace {
constexpr int LogViewLimit = 50000;
const QString sessionColumns = QStringLiteral("id, package, label, version, device, start, end");

QSqlQuery query(const QSqlDatabase &db, const QString &sql, const QVariantList &args = {})
{
    QSqlQuery q(db);
    q.setForwardOnly(true);
    if (!q.prepare(sql))
        throw q.lastError().text();
    for (const auto &arg : args)
        q.addBindValue(arg);
    if (!q.exec())
        throw q.lastError().text();
    return q;
}

QVariantList rows(QSqlQuery q)
{
    QVariantList result;
    const auto columns = q.record();
    while (q.next()) {
        QVariantMap row;
        for (int i = 0; i < columns.count(); ++i)
            row.insert(columns.fieldName(i), q.value(i));
        result.append(row);
    }
    if (q.lastError().isValid())
        throw q.lastError().text();
    return result;
}

QVariantMap decode(const QByteArray &raw)
{
    auto doc = QJsonDocument::fromJson(raw);
    if (!doc.isObject())
        throw QCoreApplication::translate("History", "Повреждена запись истории");
    auto data = doc.toVariant().toMap();
    if (data.contains("pids"))
        data["pids"] = data.value("pids").toStringList();
    return data;
}

void visitRows(QSqlQuery q, const Repository::Visitor &visit)
{
    while (q.next())
        visit(decode(q.value(0).toByteArray()));
    if (q.lastError().isValid())
        throw q.lastError().text();
}

QVariantList records(const QSqlDatabase &db, const QString &id, ItemKind kind)
{
    auto q = query(db, "SELECT data FROM items WHERE session=? AND kind=? ORDER BY rowid DESC LIMIT ?",
                   {id, int(kind), kind == ItemKind::Log ? LogViewLimit : -1});
    QVariantList result;
    visitRows(std::move(q), [&](QVariantMap row) { result.append(std::move(row)); });
    std::reverse(result.begin(), result.end());
    return result;
}
} // namespace

Repository::Repository(Database &database) : db(database.connection()) {}

void Repository::saveApk(const QString &path, const QVariantMap &info)
{
    query(db, "INSERT OR REPLACE INTO apps(path,package,label,version,touched) VALUES(?,?,?,?,?)",
          {path, info.value("package"), info.value("label"), info.value("version"),
           QDateTime::currentMSecsSinceEpoch()});
}

void Repository::removeApk(const QString &path)
{
    query(db, "DELETE FROM apps WHERE path=?", {path});
}

QVariantList Repository::library() const
{
    return rows(query(db, "SELECT path,package,label,version FROM apps ORDER BY touched DESC,rowid DESC"));
}

QVariantList Repository::sessions() const
{
    return rows(query(db, "SELECT " + sessionColumns + " FROM sessions ORDER BY start DESC,rowid DESC"));
}

void Repository::startSession(const QString &id, const QString &packageName, const QString &label,
                              const QString &version, const QString &device, qint64 start,
                              const QVariantMap &environment)
{
    const auto snapshot = sessionEnvironment(environment, packageName);
    const auto bytes = snapshot.isEmpty() ? QByteArray()
        : QJsonDocument::fromVariant(snapshot).toJson(QJsonDocument::Compact);
    query(db, "INSERT INTO sessions(id,package,label,version,device,start,environment) VALUES(?,?,?,?,?,?,?)",
          {id, packageName, label, version, device, start, bytes});
}

void Repository::finishSession(const QString &id, qint64 end)
{
    query(db, "UPDATE sessions SET end=? WHERE id=? AND end IS NULL", {end, id});
}

void Repository::insertRecords(const QString &id, ItemKind kind, const QVariantList &values)
{
    if (!db.transaction())
        throw db.lastError().text();
    auto rollback = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    if (!q.prepare("INSERT INTO items(session,kind,ts,data) VALUES(?,?,?,?)"))
        throw q.lastError().text();
    q.bindValue(0, id);
    q.bindValue(1, int(kind));
    for (auto &value : values) {
        auto row = value.toMap();
        if (!row.contains("ts"))
            row["ts"] = QDateTime::currentMSecsSinceEpoch();
        q.bindValue(2, row.value("ts"));
        q.bindValue(3, QJsonDocument::fromVariant(row).toJson(QJsonDocument::Compact));
        if (!q.exec())
            throw q.lastError().text();
    }
    if (!db.commit())
        throw db.lastError().text();
    rollback.dismiss();
}

QVariantMap Repository::session(const QString &id) const
{
    // Read-only exports can open a legacy file before the first write migrates it.
    auto columns = sessionColumns;
    if (db.record("sessions").contains("environment"))
        columns += ", environment";
    const auto matches = rows(query(db, "SELECT " + columns + " FROM sessions WHERE id=?", {id}));
    if (matches.isEmpty())
        throw QCoreApplication::translate("History", "Сеанс не найден");
    auto result = matches.first().toMap();
    const auto raw = result.take("environment").toByteArray();
    if (!raw.isEmpty()) {
        const auto snapshot = sessionEnvironment(QJsonDocument::fromJson(raw).toVariant().toMap(),
                                                 result.value("package").toString());
        if (!snapshot.isEmpty())
            result.insert("environment", snapshot);
    }
    return result;
}

QVariantList Repository::marks(const QString &id) const
{
    return records(db, id, ItemKind::Mark);
}

SessionView Repository::loadSession(const QString &id) const
{
    SessionView view;
    view.environment = session(id).value("environment").toMap();
    view.logs = records(db, id, ItemKind::Log);
    view.truncated = view.logs.size() == LogViewLimit &&
        query(db, "SELECT 1 FROM items WHERE session=? AND kind=? LIMIT 1 OFFSET ?",
              {id, int(ItemKind::Log), LogViewLimit}).next();
    view.metrics = records(db, id, ItemKind::Metric);
    view.marks = marks(id);
    return view;
}

void Repository::forEachLog(const QString &id, const Visitor &visit, std::optional<LogRange> range) const
{
    if (range) {
        visitRows(query(db, "SELECT data FROM items WHERE session=? AND kind=? AND ts BETWEEN ? AND ? ORDER BY ts, rowid",
                        {id, int(ItemKind::Log), range->from, range->to}), visit);
    } else {
        visitRows(query(db, "SELECT data FROM items WHERE session=? AND kind=? ORDER BY rowid",
                        {id, int(ItemKind::Log)}), visit);
    }
}

void Repository::forEachMetric(const QString &id, const Visitor &visit) const
{
    visitRows(query(db, "SELECT data FROM items WHERE session=? AND kind=? ORDER BY rowid",
                    {id, int(ItemKind::Metric)}), visit);
}
} // namespace History
