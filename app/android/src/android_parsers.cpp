#include "android/inc/android_parsers.hpp"

#include <QRegularExpression>
#include <QSet>

namespace {
QString capture(const QString &text, const QString &pattern)
{
    return QRegularExpression(pattern, QRegularExpression::MultilineOption)
        .match(text).captured(1);
}

bool processMatches(QStringView process, const QString &name)
{
    return process == name || (process.startsWith(name) && process.size() > name.size()
                               && process[name.size()] == u':');
}
}

namespace AndroidParsers {
bool validPackage(const QString &name)
{
    // Android adb shell joins arguments before handing them to the remote shell.
    static const QRegularExpression allowed(R"(\A[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)*\z)");
    return allowed.match(name).hasMatch();
}

QString installedVersion(const QString &output, const QString &packageName)
{
    const auto header = "Package [" + packageName + ']';
    constexpr QStringView prefix = u"versionName=";
    bool found = false;
    for (const auto raw : QStringView(output).tokenize(u'\n')) {
        const auto line = raw.trimmed();
        // В конце дампа может быть и заводская версия обновлённого системного APK.
        if (line.startsWith(u"Package [")) {
            if (found) break;
            found = line.startsWith(header);
        } else if (line == u"Hidden system packages:" || line == u"Disabled system packages:") {
            break;
        } else if (found && line.startsWith(prefix)) {
            const auto version = line.sliced(prefix.size()).trimmed();
            return version == u"null" ? QString() : version.toString();
        }
    }
    return {};
}

QStringList onlineDevices(const QString &output)
{
    QStringList result;
    for (const auto &line : output.split('\n')) {
        const auto fields = line.simplified().split(' ');
        if (fields.size() >= 2 && fields.at(1) == "device") result.append(fields.at(0));
    }
    result.removeDuplicates();
    return result;
}

QVariantMap manifest(const QString &badging, QString *iconPath, const QString &language)
{
    const QString name = capture(badging, R"(^package: name='([^']+)')");
    if (!validPackage(name)) return {};
    const auto localized = language == "en" ? R"(^application-label-en:'(.*)'\r?$)"
                                            : R"(^application-label-ru:'(.*)'\r?$)";
    QString label = capture(badging, localized);
    if (label.isEmpty()) label = capture(badging, R"(^application-label:'(.*)'\r?$)");
    if (label.isEmpty()) label = capture(badging, R"(^application: label='([^']*)')");
    if (label.isEmpty()) label = name;
    QStringList permissions;
    const QRegularExpression permission(R"(^uses-permission(?:-sdk-\d+)?(?:-sdk-m)?: name='([^']+)')",
                                        QRegularExpression::MultilineOption);
    for (auto it = permission.globalMatch(badging); it.hasNext();)
        permissions.append(it.next().captured(1));
    permissions.removeDuplicates();
    QString abi = capture(badging, R"(^native-code: (.+)$)").remove('\'').simplified();
    abi.replace(" ", ", ");
    if (iconPath) {
        const QRegularExpression raster(R"(^application-icon-\d+:'(res/[a-zA-Z0-9_.\-/]+\.(?:png|webp|jpg))')",
                                        QRegularExpression::MultilineOption);
        iconPath->clear();
        for (auto it = raster.globalMatch(badging); it.hasNext();)
            *iconPath = it.next().captured(1);
        if (iconPath->contains("..")) iconPath->clear();
    }
    return {{"package", name}, {"label", label}, {"abi", abi}, {"permissions", permissions},
            {"version", capture(badging, R"(^package: [^\n]*versionName='([^']*)')")},
            {"versionCode", capture(badging, R"(^package: [^\n]*versionCode='([^']*)')")},
            {"minSdk", capture(badging, R"(^(?:minSdkVersion|sdkVersion):'([^']+)')")},
            {"targetSdk", capture(badging, R"(^targetSdkVersion:'([^']+)')")},
            {"launcher", capture(badging, R"(^launchable-activity: name='([^']+)')")}};
}

QStringList components(const QString &xmlTree)
{
    static const QRegularExpression elem(R"(^E: (activity|activity-alias|service|receiver|provider)\b(?:\s|$))");
    static const QRegularExpression name(R"x(^A: (?:\S+:)?name(?:\([^)]*\))?="([^"]+)")x");
    QString type;
    QStringList result;
    for (const auto &line : xmlTree.split('\n')) {
        const auto attr = line.trimmed();
        if (attr.startsWith("E: ")) type = elem.match(attr).captured(1);
        else if (!type.isEmpty()) {
            auto match = name.match(attr);
            if (match.hasMatch()) {
                result << type + "   " + match.captured(1);
                type.clear();
            }
        }
    }
    return result;
}

QVariantMap measurements(const QString &output, const QString &packageName)
{
    static const QRegularExpression ps(R"(^(\d+)\s+(\S+)(?:\s+([\d.]+))?$)");
    static const QRegularExpression cpu(R"(^[+-]?([\d.]+)%\s+\d+/(\S+):)");
    static const QRegularExpression mem(R"(^TOTAL(?:\s+PSS:)?\s+([\d,]+)\b)");
    static const QRegularExpression memByProcess(R"(^([\d,]+)K:\s+(\S+)\s+\(pid\s+(\d+))");
    static const QRegularExpression activity(R"(\s([\w.]+/[.\w$]+)(?=\s|}))");
    QStringList pids;
    QString currentActivity;
    double cpuSum = 0, psCpu = 0, pss = 0, byProcess = 0;
    bool hasCpu = false, hasPsCpu = false, hasPss = false;
    QSet<QString> countedPids;
    for (const auto &raw : output.split('\n')) {
        const auto line = raw.trimmed();
        if (line.contains("ResumedActivity") || line.contains("mFocusedActivity")) {
            auto match = activity.match(line);
            if (match.hasMatch() && currentActivity.isEmpty())
                currentActivity = match.captured(1);
        } else if (auto match = ps.match(line); match.hasMatch()) {
            if (processMatches(match.capturedView(2), packageName)) {
                pids.append(match.captured(1));
                if (match.hasCaptured(3)) {
                    psCpu += match.captured(3).toDouble();
                    hasPsCpu = true;
                }
            }
        } else if (auto match = cpu.match(line); match.hasMatch()) {
            if (processMatches(match.capturedView(2), packageName)) {
                cpuSum += match.captured(1).toDouble();
                hasCpu = true;
            }
        } else if (auto match = mem.match(line); match.hasMatch()) {
            pss = match.captured(1).remove(',').toDouble();
            hasPss = true;
        } else if (auto match = memByProcess.match(line); match.hasMatch()) {
            if (processMatches(match.capturedView(2), packageName)
                && !countedPids.contains(match.captured(3))) {
                countedPids.insert(match.captured(3));
                byProcess += match.captured(1).remove(',').toDouble();
            }
        }
    }
    QVariantMap result{{"pids", pids}, {"activity", currentActivity}};
    const auto abi = capture(output, R"(^APK_ABI=([^\r\n]+))").trimmed();
    const auto api = capture(output, R"(^APK_API=(\d+))").toInt();
    if (!abi.isEmpty()) result.insert("abi", abi);
    if (api > 0) result.insert("api", api);
    if (!pids.isEmpty() && hasCpu) result.insert("cpu", cpuSum);
    else if (!pids.isEmpty() && hasPsCpu) {
        result.insert("cpu", psCpu);
        result.insert("cpuAverage", true);
    }
    if (!pids.isEmpty() && (hasPss || !countedPids.isEmpty()))
        result.insert("ram", (countedPids.isEmpty() ? pss : byProcess) / 1024.0);
    return result;
}

QString avdName(const QString &reply)
{
    // Console errors ("KO: ...") may still return exit code 0.
    static const QRegularExpression response(
        R"(\A([a-zA-Z0-9_.-]+)(\r*\nOK)?\z)");
    const auto match = response.match(reply.trimmed());
    const auto name = match.captured(1);
    if (!match.hasCaptured(2) && (name == "KO" || name == "OK")) return {};
    return name;
}

bool accelerationAvailable(const QString &text)
{
    const auto code = capture(text, R"((?i)^\s*accel:\s*(\d+)\b)");
    static const QRegularExpression rejected(
        R"((?i)\b(?:not\s+(?:installed|available|usable|enabled|supported|operational)|disabled|unusable|unavailable)\b)");
    static const QRegularExpression ready(R"((?i)\b(?:installed and usable|is operational)\b)");
    // Some emulator releases return success from the process despite a failed probe.
    return !rejected.match(text).hasMatch()
        && (code == "0" || (code.isEmpty() && ready.match(text).hasMatch()));
}

QString launchTime(const QString &response)
{
    return capture(response, R"(^TotalTime:\s*(\d+))");
}

bool landscapeLocked(const QString &response)
{
    const auto rotation = capture(response, R"(lock\s+(\d))");
    return rotation == "1" || rotation == "3";
}

QString announcedPid(const QString &line, const QString &packageName)
{
    if (!line.contains("Start proc ") && !line.contains("Process: ")) return {};
    static const QRegularExpression announced(
        R"((?:ActivityManager\s*:\s*Start proc (\d+):(\S+?)/|AndroidRuntime\s*:\s*Process:\s*([^,\s]+), PID:\s*(\d+)))");
    const auto match = announced.match(line);
    if (!match.hasMatch()) return {};
    const auto name = match.capturedView(match.hasCaptured(1) ? 2 : 3);
    return processMatches(name, packageName) ? match.captured(match.hasCaptured(1) ? 1 : 4) : QString();
}
} // namespace AndroidParsers
