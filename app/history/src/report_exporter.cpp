#include "history/inc/report_exporter.hpp"
#include "history/inc/database.hpp"
#include "history/inc/mark_context.hpp"
#include "history/inc/repository.hpp"
#include "history/inc/session_environment.hpp"
#include "core/inc/localization.hpp"
#include "core/inc/redaction.hpp"
#include "diagnostics/inc/analyzer.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <memory>
#include <utility>

namespace History {
namespace {
QString stamp(qint64 ts)
{
    if (!ts) return QStringLiteral("—");
    return QDateTime::fromMSecsSinceEpoch(ts).toString(
        Lab::languageCode() == "en" ? "yyyy-MM-dd HH:mm:ss.zzz" : "dd.MM.yyyy HH:mm:ss.zzz");
}

QByteArray json(const QVariantMap &data)
{
    return QJsonDocument::fromVariant(data).toJson(QJsonDocument::Compact);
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
    return QCoreApplication::translate("ReportExporter", "%1   CPU %2 %   RAM %3 МиБ   PID %4   %5\n")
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
    QByteArray htmlFooter;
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

    void beginHtml()
    {
        QFile page(QStringLiteral(":/templates/report.html"));
        QFile css(QStringLiteral(":/templates/report.css"));
        if (!page.open(QIODevice::ReadOnly) || !css.open(QIODevice::ReadOnly))
            throw QCoreApplication::translate("ReportExporter", "Не удалось открыть встроенный шаблон отчёта.");
        auto layout = page.readAll();
        const auto style = css.readAll();
        const QByteArray marker = "{{content}}";
        if (style.isEmpty() || layout.count("{{lang}}") != 1
            || layout.count("{{style}}") != 1 || layout.count(marker) != 1)
            throw QCoreApplication::translate("ReportExporter", "Неверный формат шаблона отчёта.");

        // Stream the rows directly into the document, even for very large sessions.
        layout.replace("{{lang}}", Lab::languageCode().toLatin1());
        layout.replace("{{style}}", style);
        const auto split = layout.indexOf(marker);
        write(*html, layout.first(split));
        htmlFooter = layout.sliced(split + marker.size());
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

    void logs(const Repository &repository, const QString &id, std::optional<LogRange> range = std::nullopt)
    {
        firstLog = true;
        if (html)
            write(*html, "<pre>");
        repository.forEachLog(id, [this](QVariantMap entry) {
            auto row = redact(std::move(entry));
            const auto code = row.value("issueId").toString();
            const auto saved = row.value("issue").toString();
            if (!code.isEmpty() || !saved.isEmpty())
                row["issue"] = Diagnostics::Analyzer::issueTitle(code, saved);
            line(formatLog(row));
            appendJson(row);
        }, range);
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
            line(QCoreApplication::translate("ReportExporter", "Снимок недоступен\n"));
            return {};
        }
        QString name;
        if (archive) {
            name = QStringLiteral("screenshots/mark-%1.png").arg(index);
            if (!bundle.mkpath("screenshots") || !image.copy(bundle.filePath(name)))
                throw QCoreApplication::translate("ReportExporter", "Не удалось добавить снимок в архив");
            if (txt)
                write(*txt, name.toUtf8() + '\n');
        }
        if (html) {
            auto src = archive ? name.toUtf8() : "data:image/png;base64," + image.readAll().toBase64();
            const auto alt = QCoreApplication::translate("ReportExporter", "Снимок экрана").toHtmlEscaped().toUtf8();
            write(*html, "<img alt=\"" + alt + "\" src=\"" + src + "\">");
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
            throw QCoreApplication::translate("ReportExporter", "Неизвестный формат. Выберите HTML, TXT, JSON или ZIP");
    }

    void generate(const Repository &repository, const QString &id)
    {
        const auto session = redact(repository.session(id));
        if (html)
            beginHtml();
        heading("DroidPulse · " + session.value("label").toString());
        const auto version = session.value("version").toString();
        line(QStringLiteral("%1  ·  %2  ·  %3\n%4 — %5\n")
                 .arg(session.value("package").toString(), version.isEmpty() ? QStringLiteral("—") : version,
                      session.value("device").toString(), stamp(session.value("start").toLongLong()),
                      stamp(session.value("end").toLongLong())));
        const auto environment = session.value("environment").toMap();
        if ((html || txt) && !environment.isEmpty()) {
            heading(QCoreApplication::translate("ReportExporter", "Среда при запуске"));
            line(describeEnvironment(environment) + '\n');
        }
        if (data)
            write(*data, "{\"session\":" + json(session) + ",\"marks\":[");
        const auto marks = repository.marks(id);
        int index = 0;
        for (const auto &item : marks) {
            auto mark = item.toMap();
            const auto path = mark.take("screenshot").toString();
            mark = redact(mark);
            const auto ts = mark.value("ts").toLongLong();
            heading(QCoreApplication::translate("ReportExporter", "Отметка %1 · %2").arg(++index).arg(stamp(ts)));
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
            line(QCoreApplication::translate("ReportExporter", "Журнал за %1 с до и %2 с после отметки\n")
                     .arg(MarkContext::beforeSeconds).arg(MarkContext::afterSeconds));
            logs(repository, id, MarkContext::range(ts));
            if (data)
                write(*data, "]}");
        }
        heading(QCoreApplication::translate("ReportExporter", "Ресурсы"));
        if (data)
            write(*data, "],\"metrics\":[");
        firstLog = true;
        repository.forEachMetric(id, [this](QVariantMap entry) {
            const auto m = redact(std::move(entry));
            line(formatMetric(m));
            appendJson(m);
        });
        heading(QCoreApplication::translate("ReportExporter", "Журнал сеанса"));
        if (data)
            write(*data, "],\"logs\":[");
        logs(repository, id);
        if (data) {
            write(*data, "]}");
            commit(*data);
        }
        if (html) {
            write(*html, htmlFooter);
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
        throw QCoreApplication::translate("ReportExporter", "Не удалось запустить системный tar.exe. Выберите HTML, TXT или JSON");
    if (!process.waitForFinished(180000)) {
        process.kill();
        process.waitForFinished();
        throw QCoreApplication::translate("ReportExporter", "Истекло время создания ZIP");
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        throw QCoreApplication::translate("ReportExporter", "Ошибка создания ZIP. %1").arg(QString::fromLocal8Bit(process.readAllStandardError()));
    QFile input(QDir(folder).filePath("../report.zip"));
    if (!input.open(QIODevice::ReadOnly) || !input.peek(4).startsWith("PK\x03\x04"))
        throw QCoreApplication::translate("ReportExporter", "Не удалось прочитать ZIP");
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

void renderReport(const QString &database, const QString &id, const QString &path, bool archive)
{
    // Keep a consistent read snapshot while ingesting logs on the writer thread.
    Database snapshot(database, Database::Mode::ReadSnapshot);
    Repository repository(snapshot);
    Report(path, archive).generate(repository, id);
}
} // namespace

void exportReport(const QString &database, const QString &id, const QString &path)
{
    if (QFileInfo(path).suffix().compare("zip", Qt::CaseInsensitive) == 0) {
        QTemporaryDir tmp(QFileInfo(path).absolutePath() + "/.apk-lab-XXXXXX");
        if (!tmp.isValid() || !QDir(tmp.path()).mkdir("report"))
            throw QCoreApplication::translate("ReportExporter", "Не удалось создать временную папку для ZIP");
        auto folder = tmp.filePath("report");
        renderReport(database, id, folder, true);
        archiveReport(folder, path);
    } else {
        renderReport(database, id, path, false);
    }
}
} // namespace History
