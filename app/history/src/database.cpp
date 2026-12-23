#include "history/inc/database.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QUuid>

namespace History {
namespace {
void initialize(const QSqlDatabase &db)
{
    for (const auto *sql : {
        "PRAGMA journal_mode=WAL",
        "PRAGMA synchronous=NORMAL",
        "PRAGMA foreign_keys=ON",
        "CREATE TABLE IF NOT EXISTS apps (path TEXT PRIMARY KEY COLLATE NOCASE,"
        "package TEXT, label TEXT, version TEXT, touched INTEGER)",
        "CREATE TABLE IF NOT EXISTS sessions (id TEXT PRIMARY KEY, package TEXT,"
        "label TEXT, version TEXT, device TEXT, start INTEGER, end INTEGER, environment BLOB)",
        "CREATE TABLE IF NOT EXISTS items (session TEXT NOT NULL REFERENCES sessions(id),"
        "kind INTEGER NOT NULL, ts INTEGER NOT NULL, data BLOB NOT NULL)",
        "CREATE INDEX IF NOT EXISTS item_order ON items(session,kind)",
        "CREATE INDEX IF NOT EXISTS item_time ON items(session,kind,ts)"
    }) {
        QSqlQuery query(db);
        if (!query.exec(sql))
            throw query.lastError().text();
    }
    // Existing sessions keep a NULL snapshot. A concurrent opener may migrate first.
    if (!db.record("sessions").contains("environment")) {
        QSqlQuery query(db);
        if (!query.exec("ALTER TABLE sessions ADD COLUMN environment BLOB")
            && !db.record("sessions").contains("environment"))
            throw query.lastError().text();
    }
}
} // namespace

Database::Database(const QString &path, Mode mode) : mode(mode)
{
    if (mode == Mode::ReadWrite && !QDir().mkpath(QFileInfo(path).absolutePath()))
        throw QCoreApplication::translate("History", "Не удалось создать каталог истории");
    const auto name = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto remove = qScopeGuard([&] { QSqlDatabase::removeDatabase(name); });
    auto connection = QSqlDatabase::addDatabase("QSQLITE", name);
    connection.setDatabaseName(path);
    connection.setConnectOptions(mode == Mode::ReadSnapshot
        ? "QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=5000" : "QSQLITE_BUSY_TIMEOUT=5000");
    if (!connection.open())
        throw connection.lastError().text();
    if (mode == Mode::ReadSnapshot) {
        if (!connection.transaction())
            throw connection.lastError().text();
    } else {
        initialize(connection);
    }
    db = connection;
    remove.dismiss();
}

Database::~Database()
{
    const auto name = db.connectionName();
    if (mode == Mode::ReadSnapshot)
        db.rollback();
    db.close();
    db = {};
    QSqlDatabase::removeDatabase(name);
}
} // namespace History
