#include "diagnostics/inc/analyzer.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <utility>

namespace Diagnostics {
namespace {

constexpr int batchSize = 512;

struct Diagnosis {
    const char *id;
    const char *pattern;
    const char *title;
    const char *advice;
};

constexpr Diagnosis rules[] = {
    {"null-reference", "NullPointerException", QT_TRANSLATE_NOOP("Diagnosis", "Обращение к пустой ссылке"),
     QT_TRANSLATE_NOOP("Diagnosis", "Проверьте, какие данные или объекты ещё не были получены в момент вызова. Найдите первый кадр приложения в стеке.")},
    {"permission-denied", "SecurityException", QT_TRANSLATE_NOOP("Diagnosis", "Отказ в доступе"),
     QT_TRANSLATE_NOOP("Diagnosis", "Проверьте разрешения приложения и ограничения Android на вызов указанной операции.")},
    {"invalid-state", "IllegalStateException", QT_TRANSLATE_NOOP("Diagnosis", "Операция в неподходящем состоянии"),
     QT_TRANSLATE_NOOP("Diagnosis", "Проверьте порядок действий и состояние экрана или объекта до вызова. Найдите первое упоминание вашего кода в стеке.")},
    {"out-of-memory", "OutOfMemoryError", QT_TRANSLATE_NOOP("Diagnosis", "Не хватило памяти"),
     QT_TRANSLATE_NOOP("Diagnosis", "Сопоставьте ошибку с графиком памяти и размером последнего выделения. Проверьте загрузку изображений и крупных файлов.")},
    {"network-timeout", "SocketTimeoutException", QT_TRANSLATE_NOOP("Diagnosis", "Истекло время ожидания сети"),
     QT_TRANSLATE_NOOP("Diagnosis", "Проверьте соединение и время ответа сервера. По одному сообщению нельзя определить, на какой стороне задержка.")},
    {"unknown-host", "UnknownHostException", QT_TRANSLATE_NOOP("Diagnosis", "Не удалось определить адрес сервера"),
     QT_TRANSLATE_NOOP("Diagnosis", "Проверьте имя узла, соединение и настройки DNS виртуального телефона.")},
    {"tls-handshake", "SSLHandshakeException", QT_TRANSLATE_NOOP("Diagnosis", "Не удалось установить защищённое соединение"),
     QT_TRANSLATE_NOOP("Diagnosis", "Проверьте дату устройства, срок действия и цепочку сертификатов сервера.")},
    {"sqlite", "SQLiteException", QT_TRANSLATE_NOOP("Diagnosis", "Ошибка локальной базы данных"),
     QT_TRANSLATE_NOOP("Diagnosis", "Изучите сообщение SQLite. Возможны несовпадение схемы и запроса, блокировка или нехватка места.")},
    {"native-library", "UnsatisfiedLinkError", QT_TRANSLATE_NOOP("Diagnosis", "Ошибка загрузки нативной библиотеки"),
     QT_TRANSLATE_NOOP("Diagnosis", "Сравните ABI устройства с архитектурами библиотек APK. Проверьте наличие зависимостей.")},
    {"uncaught-exception", "FATAL EXCEPTION", QT_TRANSLATE_NOOP("Diagnosis", "Необработанное исключение"),
     QT_TRANSLATE_NOOP("Diagnosis", "Найдите первое исключение и вложенные причины (Caused by) в стеке процесса.")},
    {"fatal-signal", "Fatal signal", QT_TRANSLATE_NOOP("Diagnosis", "Аварийный сигнал процесса"),
     QT_TRANSLATE_NOOP("Diagnosis", "Проверьте тип сигнала и стек нативного кода. Для точных имён функций могут требоваться символы сборки.")},
    {"anr", "ANR in ", QT_TRANSLATE_NOOP("Diagnosis", "Приложение не отвечает"),
     QT_TRANSLATE_NOOP("Diagnosis", "Найдите причину (Reason) и предыдущие события. Проверьте длительные операции и блокировки главного потока.")}
};

const Diagnosis *diagnose(const QString &text)
{
    for (const auto &rule : rules)
        if (text.contains(QLatin1StringView(rule.pattern)))
            return &rule;
    return nullptr;
}

bool isFrame(const LogEntry &r)
{
    const auto text = QStringView(r.text).trimmed();
    return text.startsWith(u"at ") || text.startsWith(u"... ") || text.startsWith(u"Caused by:")
        || text.startsWith(u"Suppressed:") || text.startsWith(u"Process:") || text.startsWith(u"#")
        || text.contains(u"Exception") || text.contains(u"Error:") || text.contains(u"FATAL EXCEPTION");
}

} // namespace

QString Analyzer::legacyIssueId(const QString &saved)
{
    if (!saved.isEmpty())
        for (const auto &rule : rules)
            if (saved == QString::fromUtf8(rule.title)) return QString::fromLatin1(rule.id);
    return {};
}

QString Analyzer::issueTitle(const QString &id, const QString &saved)
{
    const auto code = id.isEmpty() ? legacyIssueId(saved) : id;
    if (!code.isEmpty())
        for (const auto &rule : rules)
            if (code == QLatin1StringView(rule.id)) return QCoreApplication::translate("Diagnosis", rule.title);
    return saved;
}

QStringList Analyzer::Batch::alerts() const
{
    QStringList result;
    for (const auto &key : alertKeys) result.append(issueTitle(key, key));
    return result;
}

void Analyzer::reset(const QString &packageName)
{
    pending.clear();
    package = packageName;
    packagePattern = QRegularExpression(
        QStringLiteral(R"((?<![\w.])%1(?![\w.]))").arg(QRegularExpression::escape(packageName)));
    pids.clear();
    seen.clear();
    lastPid.clear();
    lastTag.clear();
    lastLevel.clear();
}

void Analyzer::setPids(const QStringList &newPids)
{
    pids.clear();
    for (const auto &pid : newPids)
        if (pid.toLongLong() > 0) pids.insert(pid);
    // A fatal exception often arrives before its Process: line or the first metrics sample.
    for (auto &row : pending)
        if (!row.event && pids.contains(row.pid)) row.app = true;
}

bool Analyzer::appendLine(const QString &line)
{
    static const QRegularExpression threadtime(QStringLiteral(
        R"(^\s*((?:\d{4}-)?\d\d-\d\d\s+\d\d:\d\d:\d\d(?:\.\d+)?)\s+(\d+)\s+\d+\s+([VDIWEFAS])\s+([^:]*?)\s*:\s?(.*)$)"));
    static const QRegularExpression startProcess(QStringLiteral(R"(\bStart proc (\d+):([\w.]+))"));
    static const QRegularExpression crashProcess(QStringLiteral(R"(^Process: ([\w.]+)(?::[^,]+)?,\s*PID:\s*(\d+))"));
    LogEntry e;
    e.ts = QDateTime::currentMSecsSinceEpoch();
    auto match = threadtime.match(line);
    if (match.hasMatch()) {
        e.time = match.captured(1);
        lastPid = e.pid = match.captured(2);
        lastLevel = e.level = match.captured(3);
        lastTag = e.tag = match.captured(4);
        e.text = match.captured(5);
    } else {
        e.time = QDateTime::fromMSecsSinceEpoch(e.ts).toString("HH:mm:ss.zzz");
        e.text = line;
        if (line.startsWith("---------") || lastLevel.isEmpty()) {
            e.level = "I";
            e.tag = "Logcat";
            lastLevel.clear();
        } else {
            e.pid = lastPid;
            e.level = lastLevel;
            e.tag = lastTag;
        }
    }

    e.app = pids.contains(e.pid);
    if (!package.isEmpty()) {
        if (!e.app && ((e.text.contains(package) && packagePattern.match(e.text).hasMatch())
                       || (e.tag.contains(package) && packagePattern.match(e.tag).hasMatch())))
            e.app = true;
        QString discovered;
        if (e.tag == "ActivityManager" && e.text.contains("Start proc ")) {
            const auto m = startProcess.match(e.text);
            if (m.hasMatch() && m.captured(2) == package) discovered = m.captured(1);
        } else if (e.tag == "AndroidRuntime" && e.text.startsWith("Process:")) {
            const auto m = crashProcess.match(e.text);
            if (m.hasMatch() && m.captured(1) == package) discovered = m.captured(2);
        }
        if (!discovered.isEmpty() && !pids.contains(discovered)) {
            pids.insert(discovered);
            for (auto &previous : pending)
                if (previous.pid == discovered) previous.app = true;
        }
    }
    e.skipped = skippedFrames(e.tag, e.text);
    if (e.error() || e.level == "W" || e.text.contains("ANR in ") || e.text.contains("Fatal signal")) {
        if (const auto *diagnosis = diagnose(e.text)) {
            e.issueId = QString::fromLatin1(diagnosis->id);
            e.issue = QCoreApplication::translate("Diagnosis", diagnosis->title);
        } else if (e.error() && (!isFrame(e) || e.text.contains("Exception") || e.text.contains("Error:")))
            e.issue = e.tag + " · " + e.text.simplified().left(160);
    }
    pending.append(std::move(e));
    return pending.size() >= batchSize
        && (pending.size() > batchSize || !line.contains("FATAL EXCEPTION"));
}

bool Analyzer::addEvent(const QString &text, bool error)
{
    LogEntry e;
    e.ts = QDateTime::currentMSecsSinceEpoch();
    e.time = QDateTime::fromMSecsSinceEpoch(e.ts).toString("HH:mm:ss.zzz");
    e.level = error ? "E" : "I";
    e.tag = "DroidPulse";
    e.text = text;
    e.event = true;
    pending.append(std::move(e));
    return pending.size() >= batchSize;
}

bool Analyzer::waitingForProcess() const
{
    // Keep the fatal header with the Process line when adb splits a crash across reads.
    return !pending.isEmpty() && pending.last().text.contains("FATAL EXCEPTION")
        && QDateTime::currentMSecsSinceEpoch() - pending.last().ts < 250;
}

Analyzer::Batch Analyzer::takeBatch()
{
    Batch batch;
    batch.entries.swap(pending);
    for (const auto &r : std::as_const(batch.entries)) {
        if (!r.app || r.event || r.issue.isEmpty()) continue;
        const auto &key = r.issueId.isEmpty() ? r.issue : r.issueId;
        if (seen.contains(key)) continue;
        if (seen.size() >= 512) seen.clear();
        seen.insert(key);
        batch.alertKeys.append(key);
    }
    return batch;
}

QString Analyzer::stack(const QList<LogEntry> &rows, int row)
{
    const auto &r = rows.at(row);
    if (!r.error() && !isFrame(r)) return r.line();
    // Stack frames may be interleaved with messages from other processes.
    auto related = [&r](const LogEntry &b) {
        return b.pid == r.pid && b.tag == r.tag && qAbs(r.ts - b.ts) <= 5000;
    };
    QStringList result{r.line()};
    for (int i = row - 1; i >= 0 && i >= row - 512 && !r.text.contains("FATAL EXCEPTION"); --i) {
        const auto &b = rows.at(i);
        if (!related(b)) continue;
        if (!isFrame(b)) break;
        result.prepend(b.line());
        if (b.text.contains("FATAL EXCEPTION")) break;
    }
    for (int i = row + 1; i < rows.size() && i <= row + 512; ++i) {
        const auto &b = rows.at(i);
        if (!related(b)) continue;
        if (!isFrame(b) || b.text.contains("FATAL EXCEPTION")) break;
        result.append(b.line());
    }
    return result.join('\n');
}

QString Analyzer::details(const QList<LogEntry> &rows, int row)
{
    const auto &entry = rows.at(row);
    const QString block = stack(rows, row);
    QString title, advice;
    if (entry.skipped) {
        title = entry.adviceTitle();
        advice = QCoreApplication::translate("Diagnosis",
            "Интерфейс мог ненадолго замереть. Сверьте время с нагрузкой на процессор. "
            "Если задержка повторяется, проверьте долгие операции в главном потоке.");
    } else if (const auto *diagnosis = diagnose(block)) {
        title = QCoreApplication::translate("Diagnosis", diagnosis->title);
        advice = QCoreApplication::translate("Diagnosis", diagnosis->advice);
    }
    const QString origin = entry.origin();
    if (title.isEmpty()) title = origin;
    else title += "  ·  " + origin;
    return title + (advice.isEmpty() ? QString() : "\n" + advice) + "\n" + block;
}

} // namespace Diagnostics
