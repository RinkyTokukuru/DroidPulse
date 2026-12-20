#include "history.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QUuid>

#include <algorithm>
#include <memory>

QString maskSecrets(QString text)
{
    // Match HTTP headers first, because their values may contain spaces and semicolons.
    static const QRegularExpression headers(
        R"((?i)(\b(?:authorization|proxy-authorization|set-cookie|cookie)\s*[:=]\s*)[^\r\n]+)");
    static const QRegularExpression bearer(
        R"((?i)(\b(?:Bearer|Basic)[ \t]+)[\w.~+/\-=]+)");
    static const QRegularExpression pairs(
        R"regex((?i)((?<![\w])(?:password|passwd|passphrase|pwd|token|(?:access|refresh|id|auth|x-auth)[_-]?token|(?:x-)?api[_-]?key|(?:client[_-]?)?secret|session[_-]?id|authorization|cookie|пароль)["']?\s*[:=]\s*)(?:"[^"\r\n]*"|'[^'\r\n]*'|[^\s&;,#}\]]+))regex");
    static const QRegularExpression url(R"((://[^/\s:@]+:)[^@\s/]+@)");
    return text.replace(headers, "\\1***").replace(bearer, "\\1***")
        .replace(pairs, "\\1***").replace(url, "\\1***@");
}

namespace {
enum Kind { Log, Metric, Mark };
constexpr int LogViewLimit = 50000;
const QString sessionColumns = QStringLiteral("id, package, label, version, device, start, end");

QString uuid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString stamp(qint64 ts)
{
    return ts ? QDateTime::fromMSecsSinceEpoch(ts).toString("dd.MM.yyyy HH:mm:ss.zzz")
              : QStringLiteral("—");
}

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

QByteArray json(const QVariantMap &data)
{
    return QJsonDocument::fromVariant(data).toJson(QJsonDocument::Compact);
}

QVariantMap decode(const QByteArray &raw)
{
    auto doc = QJsonDocument::fromJson(raw);
    if (!doc.isObject())
        throw QStringLiteral("Повреждена запись истории");
    auto data = doc.toVariant().toMap();
    if (data.contains("pids"))
        data["pids"] = data.value("pids").toStringList();
    return data;
}

QVariantList records(const QSqlDatabase &db, const QString &id, Kind type)
{
    // Bound the interactive log view. Reports stream all rows, even for long sessions.
    auto q = query(db, "SELECT data FROM items WHERE session=? AND kind=? ORDER BY rowid DESC LIMIT ?",
                   {id, int(type), type == Log ? LogViewLimit : -1});
    QVariantList result;
    while (q.next())
        result.append(decode(q.value(0).toByteArray()));
    if (q.lastError().isValid())
        throw q.lastError().text();
    std::reverse(result.begin(), result.end());
    return result;
}

void insertRecords(QSqlDatabase &db, const QString &id, Kind kind, const QVariantList &values)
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
        q.bindValue(3, json(row));
        if (!q.exec())
            throw q.lastError().text();
    }
    if (!db.commit())
        throw db.lastError().text();
    rollback.dismiss();
}

QVariantMap redact(QVariantMap data)
{
    for (auto &field : data) {
        if (field.typeId() == QMetaType::QString)
            field = maskSecrets(field.toString());
        else if (field.typeId() == QMetaType::QVariantMap)
            field = redact(field.toMap());
    }
    return data;
}

QString formatLog(const QVariantMap &row)
{
    QString line = QStringLiteral("%1  %2  %3  %4  %5")
        .arg(stamp(row.value("ts").toLongLong()), row.value("level").toString(),
             row.value("pid").toString(), row.value("tag").toString(), row.value("text").toString());
    const auto issue = row.value("issue").toString();
    if (!issue.isEmpty())
        line += "\n    " + issue;
    return line + '\n';
}

QString formatMetric(const QVariantMap &m)
{
    auto val = [&m](const QString &key) {
        return m.contains(key) && m.value(key).toDouble() >= 0
            ? QString::number(m.value(key).toDouble(), 'f', 1) : QStringLiteral("—");
    };
    return QStringLiteral("%1   CPU %2 %   RAM %3 МиБ   PID %4   %5\n")
        .arg(stamp(m.value("ts").toLongLong()), val("cpu"), val("ram"),
             m.value("pids").toStringList().join(", "), m.value("activity").toString());
}

void write(QIODevice &file, const QByteArray &bytes)
{
    if (file.write(bytes) != bytes.size())
        throw file.errorString();
}

void commit(QSaveFile &file)
{
    if (!file.commit())
        throw file.errorString();
}

// One pass over the log per report, with optional simultaneous output to all ZIP members.
class Report {
    using File = std::unique_ptr<QSaveFile>;
    File html, txt, data;
    QDir bundle;
    bool archive;
    bool firstLog = true;

    static File open(const QString &path)
    {
        auto file = std::make_unique<QSaveFile>(path);
        if (!file->open(QIODevice::WriteOnly))
            throw file->errorString();
        return file;
    }

    void heading(const QString &title)
    {
        if (html)
            write(*html, "<h2>" + title.toHtmlEscaped().toUtf8() + "</h2>");
        if (txt)
            write(*txt, "\n" + title.toUtf8() + "\n");
    }

    void line(const QString &text)
    {
        if (html)
            write(*html, text.toHtmlEscaped().toUtf8());
        if (txt)
            write(*txt, text.toUtf8());
    }

    void appendJson(const QVariantMap &row)
    {
        if (data) {
            if (!firstLog)
                write(*data, ",");
            write(*data, json(row));
            firstLog = false;
        }
    }

    void logs(QSqlQuery q)
    {
        firstLog = true;
        if (html)
            write(*html, "<pre>");
        while (q.next()) {
            const auto row = redact(decode(q.value(0).toByteArray()));
            line(formatLog(row));
            appendJson(row);
        }
        if (q.lastError().isValid())
            throw q.lastError().text();
        if (html)
            write(*html, "</pre>");
    }

    QString screenshot(const QString &path, int index)
    {
        if (path.isEmpty())
            return {};
        QFile image(path);
        if (!image.open(QIODevice::ReadOnly) || image.size() > 64 * 1024 * 1024 ||
            image.peek(8) != QByteArray::fromHex("89504e470d0a1a0a")) {
            line(QStringLiteral("Снимок недоступен\n"));
            return {};
        }
        QString name;
        if (archive) {
            name = QStringLiteral("screenshots/mark-%1.png").arg(index);
            if (!bundle.mkpath("screenshots") || !image.copy(bundle.filePath(name)))
                throw QStringLiteral("Не удалось добавить снимок в архив");
            if (txt)
                write(*txt, name.toUtf8() + '\n');
        }
        if (html) {
            auto src = archive ? name.toUtf8() : "data:image/png;base64," + image.readAll().toBase64();
            write(*html, "<img alt=\"Снимок экрана\" src=\"" + src + "\">");
        }
        return name;
    }

public:
    Report(const QString &path, bool zip) : bundle(path), archive(zip)
    {
        const auto ext = QFileInfo(path).suffix().toLower();
        if (zip || ext == "html")
            html = open(zip ? bundle.filePath("report.html") : path);
        if (zip || ext == "txt")
            txt = open(zip ? bundle.filePath("log.txt") : path);
        if (zip || ext == "json")
            data = open(zip ? bundle.filePath("session.json") : path);
        if (!html && !txt && !data)
            throw QStringLiteral("Неизвестный формат. Выберите HTML, TXT, JSON или ZIP");
    }

    void generate(const QSqlDatabase &db, const QString &id)
    {
        const auto matches = rows(query(db, "SELECT " + sessionColumns + " FROM sessions WHERE id=?", {id}));
        if (matches.isEmpty())
            throw QStringLiteral("Сеанс не найден");
        const auto session = redact(matches.first().toMap());
        if (html)
            write(*html, "<!doctype html><html lang=\"ru\"><meta charset=\"utf-8\">"
                "<title>DroidPulse</title><style>body{background:#121822;color:#e6edf5;"
                "max-width:1180px;margin:2em auto;padding:0 24px;font:16px/1.5 'Segoe UI',sans-serif;"
                "white-space:pre-wrap;overflow-wrap:anywhere}h2{color:#76dfcc;font-size:20px}"
                "pre{background:#1b2431;white-space:pre-wrap;padding:16px;font-size:13px}"
                "img{display:block;max-height:620px;max-width:100%}</style><body>");
        heading("DroidPulse · " + session.value("label").toString());
        line(QStringLiteral("%1  ·  %2  ·  %3\n%4 — %5\n")
                 .arg(session.value("package").toString(), session.value("version").toString(),
                      session.value("device").toString(), stamp(session.value("start").toLongLong()),
                      stamp(session.value("end").toLongLong())));
        if (data)
            write(*data, "{\"session\":" + json(session) + ",\"marks\":[");
        const auto marks = records(db, id, Mark);
        int index = 0;
        for (const auto &item : marks) {
            auto mark = item.toMap();
            const auto path = mark.take("screenshot").toString();
            mark = redact(mark);
            const auto ts = mark.value("ts").toLongLong();
            heading(QStringLiteral("Отметка %1 · %2").arg(++index).arg(stamp(ts)));
            line(mark.value("note").toString() + '\n');
            const auto m = mark.value("metrics").toMap();
            if (!m.isEmpty())
                line(formatMetric(m));
            const auto name = screenshot(path, index);
            if (!name.isEmpty())
                mark["screenshot"] = name;
            if (data) {
                auto obj = json(mark);
                obj.chop(1);
                write(*data, (index > 1 ? "," + obj : obj) + ",\"context\":[");
            }
            line(QStringLiteral("Журнал за 30 с до и 10 с после отметки\n"));
            logs(query(db, "SELECT data FROM items WHERE session=? AND kind=? AND ts BETWEEN ? AND ? ORDER BY ts, rowid",
                       {id, int(Log), ts - 30000, ts + 10000}));
            if (data)
                write(*data, "]}");
        }
        heading(QStringLiteral("Ресурсы"));
        if (data)
            write(*data, "],\"metrics\":[");
        firstLog = true;
        auto metrics = query(db, "SELECT data FROM items WHERE session=? AND kind=? ORDER BY rowid", {id, int(Metric)});
        while (metrics.next()) {
            auto m = redact(decode(metrics.value(0).toByteArray()));
            line(formatMetric(m));
            appendJson(m);
        }
        if (metrics.lastError().isValid())
            throw metrics.lastError().text();
        heading(QStringLiteral("Журнал сеанса"));
        if (data)
            write(*data, "],\"logs\":[");
        logs(query(db, "SELECT data FROM items WHERE session=? AND kind=? ORDER BY rowid", {id, int(Log)}));
        if (data) {
            write(*data, "]}");
            commit(*data);
        }
        if (html) {
            write(*html, "</body></html>");
            commit(*html);
        }
        if (txt)
            commit(*txt);
    }
};

void archiveReport(const QString &folder, const QString &path)
{
    // Use the system bsdtar shipped with Windows 10/11. All input names are ours.
    QProcess process;
    process.setWorkingDirectory(folder);
    const auto tar = QDir(qEnvironmentVariable("SystemRoot", "C:/Windows")).filePath("System32/tar.exe");
    process.start(tar, {"-a", "-cf", "../report.zip", "."});
    if (!process.waitForStarted(5000))
        throw QStringLiteral("Не удалось запустить системный tar.exe. Выберите HTML, TXT или JSON");
    if (!process.waitForFinished(180000)) {
        process.kill();
        process.waitForFinished();
        throw QStringLiteral("Истекло время создания ZIP");
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        throw QStringLiteral("Ошибка создания ZIP. ") + QString::fromLocal8Bit(process.readAllStandardError());
    QFile input(QDir(folder).filePath("../report.zip"));
    if (!input.open(QIODevice::ReadOnly) || !input.peek(4).startsWith("PK\x03\x04"))
        throw QStringLiteral("Не удалось прочитать ZIP");
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        throw out.errorString();
    while (!input.atEnd()) {
        const auto block = input.read(1024 * 1024);
        if (input.error() != QFileDevice::NoError)
            throw input.errorString();
        write(out, block);
    }
    commit(out);
}

void exportReport(const QString &database, const QString &id, const QString &path)
{
    // Use a separate read snapshot. Long exports cannot block log ingestion in WAL mode.
    auto name = uuid();
    auto remove = qScopeGuard([&] { QSqlDatabase::removeDatabase(name); });
    auto db = QSqlDatabase::addDatabase("QSQLITE", name);
    db.setDatabaseName(database);
    db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=5000");
    if (!db.open() || !db.transaction())
        throw db.lastError().text();
    if (QFileInfo(path).suffix().compare("zip", Qt::CaseInsensitive) == 0) {
        QTemporaryDir tmp(QFileInfo(path).absolutePath() + "/.apk-lab-XXXXXX");
        if (!tmp.isValid() || !QDir(tmp.path()).mkdir("report"))
            throw QStringLiteral("Не удалось создать временную папку для ZIP");
        auto folder = tmp.filePath("report");
        Report(folder, true).generate(db, id);
        db.rollback();
        archiveReport(folder, path);
    } else {
        Report(path, false).generate(db, id);
        db.rollback();
    }
}

} // namespace

struct SessionStore::Worker : QObject {
    SessionStore *owner;
    QString database;
    QSqlDatabase db;
    QThreadPool exporters;

    Worker(SessionStore *store, const QString &dir)
        : owner(store), database(QDir(dir).absoluteFilePath("history.sqlite"))
    {
        exporters.setMaxThreadCount(1);
    }

    void open()
    {
        if (db.isOpen())
            return;
        if (!QDir().mkpath(QFileInfo(database).absolutePath()))
            throw QStringLiteral("Не удалось создать каталог истории");
        const auto name = uuid();
        auto remove = qScopeGuard([&] { QSqlDatabase::removeDatabase(name); });
        auto connection = QSqlDatabase::addDatabase("QSQLITE", name);
        connection.setDatabaseName(database);
        connection.setConnectOptions("QSQLITE_BUSY_TIMEOUT=5000");
        if (!connection.open())
            throw connection.lastError().text();
        query(connection, "PRAGMA journal_mode=WAL");
        query(connection, "PRAGMA synchronous=NORMAL");
        query(connection, "PRAGMA foreign_keys=ON");
        query(connection, "CREATE TABLE IF NOT EXISTS apps (path TEXT PRIMARY KEY COLLATE NOCASE,"
                          "package TEXT, label TEXT, version TEXT, touched INTEGER)");
        query(connection, "CREATE TABLE IF NOT EXISTS sessions (id TEXT PRIMARY KEY, package TEXT,"
                          "label TEXT, version TEXT, device TEXT, start INTEGER, end INTEGER)");
        query(connection, "CREATE TABLE IF NOT EXISTS items (session TEXT NOT NULL REFERENCES sessions(id),"
                          "kind INTEGER NOT NULL, ts INTEGER NOT NULL, data BLOB NOT NULL)");
        query(connection, "CREATE INDEX IF NOT EXISTS item_order ON items(session,kind)");
        query(connection, "CREATE INDEX IF NOT EXISTS item_time ON items(session,kind,ts)");
        db = connection;
        remove.dismiss();
    }

    void close()
    {
        exporters.waitForDone();
        if (db.isValid()) {
            auto name = db.connectionName();
            db.close();
            db = {};
            QSqlDatabase::removeDatabase(name);
        }
    }

    template<typename F>
    void queue(F job)
    {
        QMetaObject::invokeMethod(this, [this, job] {
            try {
                open();
                job(db);
            } catch (const QString &error) {
                emit owner->message(QStringLiteral("История DroidPulse. ") + error, true);
            }
        }, Qt::QueuedConnection);
    }
};

SessionStore::SessionStore(const QString &dataDir, QObject *parent)
    : QObject(parent), worker(new Worker(this, dataDir))
{
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    thread.setObjectName("SessionStore");
    thread.start();
}

SessionStore::~SessionStore()
{
    // Drain queued batches before dropping the SQLite connection.
    QMetaObject::invokeMethod(worker, &Worker::close, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}

void SessionStore::saveApk(const QString &path, const QVariantMap &info)
{
    worker->queue([path, info](QSqlDatabase &db) {
        query(db, "INSERT OR REPLACE INTO apps(path,package,label,version,touched) VALUES(?,?,?,?,?)",
              {path, info.value("package"), info.value("label"), info.value("version"),
               QDateTime::currentMSecsSinceEpoch()});
    });
    refreshLibrary();
}

void SessionStore::refreshLibrary()
{
    worker->queue([this](QSqlDatabase &db) {
        emit libraryReady(rows(query(db, "SELECT path,package,label,version FROM apps ORDER BY touched DESC,rowid DESC")));
    });
}

void SessionStore::refreshSessions()
{
    worker->queue([this](QSqlDatabase &db) {
        emit sessionsReady(rows(query(db, "SELECT " + sessionColumns + " FROM sessions ORDER BY start DESC,rowid DESC")));
    });
}

QString SessionStore::startSession(const QString &packageName, const QString &label,
                                   const QString &version, const QString &device)
{
    const auto id = uuid();
    const auto now = QDateTime::currentMSecsSinceEpoch();
    worker->queue([id, packageName, label, version, device, now](QSqlDatabase &db) {
        query(db, "INSERT INTO sessions(id,package,label,version,device,start) VALUES(?,?,?,?,?,?)",
              {id, packageName, label, version, device, now});
    });
    refreshSessions();
    return id;
}

void SessionStore::finishSession(const QString &id)
{
    const auto now = QDateTime::currentMSecsSinceEpoch();
    worker->queue([id, now](QSqlDatabase &db) {
        query(db, "UPDATE sessions SET end=? WHERE id=? AND end IS NULL", {now, id});
    });
    refreshSessions();
}

void SessionStore::addLogs(const QString &id, const QVariantList &logs)
{
    if (!logs.isEmpty())
        worker->queue([id, logs](QSqlDatabase &db) { insertRecords(db, id, Log, logs); });
}

void SessionStore::addMetrics(const QString &id, const QVariantMap &metrics)
{
    worker->queue([id, metrics](QSqlDatabase &db) { insertRecords(db, id, Metric, {metrics}); });
}

void SessionStore::addMark(const QString &id, qint64 ts, const QString &note,
                           const QString &screenshot, const QVariantMap &metrics)
{
    const QVariantMap mark{{"ts", ts}, {"note", note}, {"screenshot", screenshot}, {"metrics", metrics}};
    worker->queue([id, mark](QSqlDatabase &db) { insertRecords(db, id, Mark, {mark}); });
}

void SessionStore::loadSession(const QString &id)
{
    worker->queue([this, id](QSqlDatabase &db) {
        if (!query(db, "SELECT id FROM sessions WHERE id=?", {id}).next())
            throw QStringLiteral("Сеанс не найден");
        auto logs = records(db, id, Log);
        if (logs.size() == LogViewLimit &&
            query(db, "SELECT 1 FROM items WHERE session=? AND kind=? LIMIT 1 OFFSET ?",
                  {id, int(Log), LogViewLimit}).next())
            emit message(QStringLiteral("В просмотре последние 50 000 строк. Экспорт содержит весь журнал"), false);
        emit sessionReady(id, logs, records(db, id, Metric), records(db, id, Mark));
    });
}

void SessionStore::exportSession(const QString &id, const QString &filePath)
{
    worker->queue([this, id, filePath](QSqlDatabase &) {
        worker->exporters.start([this, id, filePath, path = worker->database] {
            try {
                exportReport(path, id, filePath);
                emit message(QStringLiteral("Отчёт сохранён в ") + QDir::toNativeSeparators(filePath), false);
            } catch (const QString &error) {
                emit message(QStringLiteral("Не удалось сохранить отчёт. ") + error, true);
            }
        });
    });
}
