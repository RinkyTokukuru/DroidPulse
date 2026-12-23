#include "android/inc/fake_sdk.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTest>
#include <QTcpSocket>
#include <QThread>
#include <cstdio>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

namespace {
const auto shot = QByteArray::fromBase64(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=");

QString mockFile(const QString &name)
{
    return QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../" + name);
}

bool flag(const QString &name)
{
    return QFileInfo::exists(mockFile(name));
}

void waitForFlag(const QString &name)
{
    for (int i = 0; i < 1000 && !flag(name); ++i) QThread::msleep(10);
}

QByteArray bootId(bool switched)
{
    QFile flags(mockFile("flags"));
    const bool isolated = flags.open(QIODevice::ReadOnly) && flags.readAll().contains("-read-only");
    return isolated != switched ? "a4b77791-8b42-4fec-808f-e5f1089ea852" : "c90b9402-dabb-4af0-b30e-8a4c73e6aa86";
}

int fakeMonitor(QFile &stream, const QString &command, bool phone)
{
    const bool logcat = command.contains("logcat");
    const bool switched = flag("switched");
    if (phone && command.contains("boot_id")) return 2;
    if (!phone && command.contains("boot_id")) {
        if (flag("unreadable")) {
            if (!QFile(mockFile("probe-failed")).open(QIODevice::WriteOnly)) return 4;
            return 1;
        }
        const auto token = bootId(switched);
        if (logcat && flag("split-token")) {
            stream.write(token.left(8));
            stream.flush();
            if (!QFile(mockFile("partial")).open(QIODevice::WriteOnly)) return 4;
            waitForFlag("continue");
            stream.write(token.mid(8));
        } else {
            stream.write(token);
        }
        stream.write("\r\n");
        if (command.contains("[ \"$boot\" = ") && !command.contains(QString::fromLatin1(token))) {
            // На случай лишних данных после чужой метки проверяем и клиентский фильтр.
            stream.write(logcat ? "12-15 01:02:06.456  777  778 I Lab: FROM_B\n" : "777 dev.lab\nTOTAL PSS: 9216\n");
            return 1;
        }
    }
    if (logcat) {
        if (!flag("quiet")) {
            stream.write("--------- beginning of main\n");
            stream.write(switched ? "12-15 01:02:06.456  777  778 I Lab: FROM_B\n"
                                  : "12-15 01:02:03.456  555  556 I Lab: hello\n");
        }
        stream.flush();
        if (flag("hold-log")) waitForFlag("disconnect");
    } else {
        if (flag("hold-sample") && !flag("sampling")) {
            if (!QFile(mockFile("sampling")).open(QIODevice::WriteOnly)) return 4;
            waitForFlag("release-sample");
            if (!QFile(mockFile("sample-replied")).open(QIODevice::WriteOnly)) return 4;
        }
        stream.write(switched ? "APK_API=34\nAPK_ABI=x86_64\n777 dev.lab\nTOTAL PSS: 9216\n"
                              : "APK_API=34\nAPK_ABI=x86_64\n555 dev.lab\nTOTAL PSS: 2048\n");
    }
    return 0;
}

int fakeEmulator(const QStringList &args)
{
    if (args == QStringList{"-accel-check"}) {
        if (QFileInfo::exists(mockFile("unavailable")))
            std::fputs("accel:\n1\nWHPX is disabled\naccel\n", stderr);
        else
            std::fputs("accel:\n0\nWHPX is installed and usable.\naccel\n", stdout);
        return 0;
    }
    if (args.value(0) != "-avd" || args.value(1) != "Demo"
        || QDir(qEnvironmentVariable("ANDROID_AVD_HOME")) != QDir(mockFile("."))) return 2;
    if (args.contains("-report-console")) {
        const auto address = args.value(args.indexOf("-report-console") + 1);
        if (!address.startsWith("tcp:")) return 2;
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, address.mid(4).toUShort());
        if (!socket.waitForConnected(5000)) return 3;
        if (socket.write("1234") != 4 || !socket.waitForBytesWritten(5000)) return 3;
        socket.disconnectFromHost();
    }
    QFile flags(mockFile("flags"));
    if (!flags.open(QIODevice::WriteOnly)) return 3;
    flags.write(args.join(' ').toUtf8());
    return 0;
}

// Only invoked when the test executable is copied into a throwaway SDK as adb.exe.
int fakeAdb(QStringList args)
{
#ifdef Q_OS_WIN
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    QFile stream;
    if (!stream.open(stdout, QIODevice::WriteOnly)) return 3;
    if (args == QStringList{"devices"}) {
        stream.write("List of devices attached\n");
        if (QFileInfo::exists(mockFile("Demo.ini"))) {
            stream.write("phone\tdevice\nemulator-9876\tdevice\n");
            if (!QFileInfo::exists(mockFile("existing")) && !QFileInfo::exists(mockFile("flags"))) return 0;
        }
        stream.write("emulator-1234\tdevice\nphone2\toffline\n");
        return 0;
    }
    if (args == QStringList{"-s", "emulator-9876", "emu", "avd", "name"}) {
        stream.write("Other\nOK\n");
        return 0;
    }
    if (args == QStringList{"-s", "emulator-9876", "shell", "cat", "/proc/sys/kernel/random/boot_id"}) {
        stream.write("88d0778e-f999-4518-ab8c-18438f6a7462\n");
        return 0;
    }
    if (args.size() < 3 || args.takeFirst() != "-s") return 2;
    const auto serial = args.takeFirst();
    if (serial != "emulator-1234" && serial != "phone") return 2;
    if (args == QStringList{"emu", "avd", "name"}) {
        stream.write(flag("switched") ? "Other\nOK\n" : "Demo\nOK\n");
    } else if (args == QStringList{"shell", "cat", "/proc/sys/kernel/random/boot_id"}) {
        if (flag("unreadable") || serial == "phone") return 1;
        stream.write(bootId(flag("switched")) + '\n');
    } else if (args == QStringList{"shell", "getprop ro.build.version.sdk; getprop ro.product.cpu.abilist"}) {
        stream.write("34\nx86_64\n");
    } else if (args.mid(0, 4) == QStringList{"shell", "pm", "list", "packages"}) {
        if (args.value(4) == "-s") stream.write("package:com.android.settings\n");
        if (args.value(4) == "-3") stream.write("package:dev.lab\n");
    } else if (args == QStringList{"shell", "cat", "/proc/meminfo"}) {
        stream.write("MemTotal: 2048000 kB\n");
    } else if (args == QStringList{"shell", "getprop", "sys.boot_completed"}) {
        stream.write("1\n");
    } else if (args == QStringList{"exec-out", "screencap", "-p"}) {
        stream.write(shot);
    } else if (args.value(0) == "install" && args.value(1) == "-r" && args.size() == 3) {
        if (QFileInfo::exists(mockFile("hold-first")) && !QFileInfo::exists(mockFile("installing"))) {
            if (!QFile(mockFile("installing")).open(QIODevice::WriteOnly)) return 4;
            for (int i = 0; i < 800 && !QFileInfo::exists(mockFile("release")); ++i) QThread::msleep(10);
            stream.write("Failure [VERSION_DOWNGRADE]\n");
            if (!QFile(mockFile("replied")).open(QIODevice::WriteOnly)) return 4;
            return 0;
        }
        stream.write("Performing Streamed Install\nSuccess\n");
    } else if (args.value(0) == "logcat" || (args.value(0) == "shell"
               && (args.value(1).contains("logcat") || args.value(1).contains("ps -A")))) {
        return fakeMonitor(stream, args.join(' '), serial == "phone");
    } else if (args == QStringList{"shell", "dumpsys", "package", "dev.lab"}) {
        const bool first = !QFileInfo::exists(mockFile("version-1"));
        const auto suffix = first ? QStringLiteral("1") : QStringLiteral("2");
        if (!QFile(mockFile("version-" + suffix)).open(QIODevice::WriteOnly)) return 4;
        if (QFileInfo::exists(mockFile("version-error"))) return 1;
        const bool hold = QFileInfo::exists(mockFile("hold-version"));
        if (hold) {
            for (int i = 0; i < 400 && !QFileInfo::exists(mockFile("release-version-" + suffix)); ++i)
                QThread::msleep(10);
        }
        stream.write("Packages:\n  Package [dev.lab] (b123):\n    versionName=");
        stream.write(hold && first ? "obsolete\n" : "3.2 beta\n");
    } else if (args == QStringList{"shell", "am", "force-stop", "dev.lab"}) {
        return 0;
    } else if (args.value(3) == "resolve-activity" && args.last() == "dev.lab") {
        QFile record(mockFile("resolved"));
        if (!record.open(QIODevice::WriteOnly)) return 4;
        stream.write("priority=0 isDefault=false\ndev.lab/.MainActivity\n");
    } else if (args.value(2) == "start" && args.last() == "dev.lab/.MainActivity") {
        QFile record(mockFile("launched"));
        if (!record.open(QIODevice::WriteOnly)) return 4;
        stream.write("Status: ok\nTotalTime: 235\n");
    } else {
        return 2;
    }
    return 0;
}
}

QByteArray fakeScreenshot()
{
    return shot;
}

int runWithFakeSdk(QObject &suite, int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (QFileInfo(app.applicationFilePath()).fileName() == "adb.exe")
        return fakeAdb(app.arguments().mid(1));
    if (QFileInfo(app.applicationFilePath()).fileName() == "emulator.exe")
        return fakeEmulator(app.arguments().mid(1));
    return QTest::qExec(&suite, argc, argv);
}
