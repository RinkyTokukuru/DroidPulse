#include "platform.h"
#include <QCoreApplication>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QLocale>
#include <QRegularExpression>
#include <QThread>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace Lab {
static QString imageTag(AndroidMode mode) {
    return mode == AndroidMode::Light ? "default" : "google_apis";
}

static QString imageSubdir(AndroidMode mode) {
    return "system-images/android-34/" + imageTag(mode) + "/x86_64";
}

static QString imageLabel(AndroidMode mode) {
    return mode == AndroidMode::Light ? "AOSP" : "Google APIs";
}

static int newAvdRamMiB() {
#ifdef Q_OS_WIN
    // A nominal 16 GiB laptop can reserve part of its RAM for integrated graphics.
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory) && memory.ullTotalPhys >= 15ULL * 1024 * 1024 * 1024)
        return 4096;
#endif
    return 3072;
}

QString dataRoot() {
    auto root = qEnvironmentVariable("APKLAB_DATA");
    if (root.isEmpty()) {
        root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        const auto inUse = [](const QString &path) {
            return QFileInfo(path+"/history.sqlite").isFile() || QFileInfo(path+"/settings.ini").isFile()
                || QDir(path+"/avd").exists() || QDir(path+"/sdk").exists();
        };
        // Reuse a previous portable installation in place, keeping database,
        // Android profiles and any absolute paths stored in the settings.
        const auto local = qEnvironmentVariable("LOCALAPPDATA");
        const auto oldRoot = QDir::fromNativeSeparators(local)+"/APK Lab/APK Lab";
        if (!local.isEmpty() && !inUse(root) && inUse(oldRoot)) root=oldRoot;
        // Earlier development builds kept data next to the checkout. Only
        // reuse that layout for an existing installation, never a new clone.
        QDir dir(QCoreApplication::applicationDirPath());
        if (dir.cdUp() && (dir.dirName()=="dist" || dir.dirName()=="build")
            && dir.cdUp() && dir.dirName().compare("apk-lab",Qt::CaseInsensitive)==0 && dir.cdUp()) {
            const auto legacy=dir.filePath("apk-lab-data");
            if (inUse(legacy)) root=legacy;
        }
    }
    return QDir::fromNativeSeparators(QDir(root).absolutePath());
}

Config Config::read() {
    const QString root=dataRoot();
    QSettings s(root+"/settings.ini",QSettings::IniFormat);
    auto sdk = root+"/sdk";
    if (!QFileInfo::exists(sdk+"/platform-tools/adb.exe")) {
        for (const auto &candidate : QStringList{qEnvironmentVariable("ANDROID_HOME"),
             qEnvironmentVariable("ANDROID_SDK_ROOT"), qEnvironmentVariable("LOCALAPPDATA")+"/Android/Sdk"}) {
            if (!candidate.isEmpty() && QFileInfo::exists(candidate+"/platform-tools/adb.exe")) {
                sdk=QDir::fromNativeSeparators(candidate);
                break;
            }
        }
    }
    Config cfg;
    cfg.sdk = s.value("sdk",sdk).toString();
    cfg.avd = s.value("avd",root+"/avd").toString();
    // APK Lab 1.1 stored its Google APIs profile under "name". The standard
    // profile may exist even when the user has never saved settings.
    const auto legacyName = s.value("name").toString().trimmed();
    const auto lightName = s.value("lightName").toString().trimmed();
    if (!legacyName.isEmpty()) cfg.compatibleName = legacyName;
    if (!lightName.isEmpty()) cfg.lightName = lightName;
    const bool legacy = !legacyName.isEmpty() || QFileInfo::exists(cfg.avd + "/" + cfg.compatibleName + ".ini");
    const auto saved = s.value("mode").toString();
    cfg.name = cfg.compatibleName;
    if (saved == "light" || (saved != "compatible" && !legacy)) cfg.setMode(AndroidMode::Light);
    return cfg;
}

void Config::setMode(AndroidMode next) {
    if (mode == next) return;
    if (!name.isEmpty()) {
        if (mode == AndroidMode::Light) lightName = name;
        else compatibleName = name;
    }
    mode = next;
    name = mode == AndroidMode::Light ? lightName : compatibleName;
}

void Config::save() const {
    QSettings s(dataRoot()+"/settings.ini",QSettings::IniFormat);
    s.setValue("sdk",sdk);
    s.setValue("avd",avd);
    s.setValue("mode",mode == AndroidMode::Light ? "light" : "compatible");
    s.setValue("name",mode == AndroidMode::Compatible ? name : compatibleName);
    s.setValue("lightName",mode == AndroidMode::Light ? name : lightName);
}
QString Config::imageDir() const { return sdk + "/" + imageSubdir(mode); }

// Emulator INI files use literal Windows paths and optional spaces around '='.
// QSettings would interpret path backslashes as escape sequences.
static QMap<QString, QString> avdValues(const QString &path) {
    QMap<QString, QString> values;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return values;
    while (!file.atEnd()) {
        const auto line = QString::fromUtf8(file.readLine()).trimmed();
        const auto eq = line.indexOf('=');
        if (eq > 0) values.insert(line.left(eq).trimmed(),line.mid(eq+1).trimmed());
    }
    return values;
}

static QString existingProfileError(const Config &cfg, const QString &index) {
    const auto location = avdValues(index);
    if (location.isEmpty()) return "Не удалось прочитать описание профиля " + index;
    const QDir home(cfg.avd);
    auto dir = QDir::fromNativeSeparators(location.value("path"));
    if (dir.isEmpty()) dir = cfg.name + ".avd";
    const auto file = QDir(home.absoluteFilePath(dir)).filePath("config.ini");
    const auto values = avdValues(file);
    const auto tag = values.value("tag.id");
    const auto image = QDir::fromNativeSeparators(values.value("image.sysdir.1"));
    if (tag.isEmpty() && image.isEmpty())
        return "Не удалось определить образ профиля " + cfg.name + ". Проверьте " + file + " или выберите другое имя AVD.";
    if ((!tag.isEmpty() && tag != imageTag(cfg.mode))
        || (!image.isEmpty() && !QDir::cleanPath(image).endsWith(imageSubdir(cfg.mode), Qt::CaseInsensitive))) {
        return "Профиль " + cfg.name + " использует другой образ. Для Android 14 " + imageLabel(cfg.mode)
            + " выберите другое имя AVD. Данные профиля сохранены.";
    }
    return {};
}

QString Config::profileError() const {
    if (!QDir::isAbsolutePath(sdk) || !QDir::isAbsolutePath(avd)) return "Укажите полные пути к SDK и папке AVD.";
    static const QRegularExpression allowed("^[A-Za-z0-9_-][A-Za-z0-9_.-]{0,62}$");
    if (!allowed.match(name).hasMatch()) return "Используйте латинские буквы и цифры в имени AVD.";
    if (!QFileInfo::exists(sdk+"/emulator/emulator.exe")) return "В SDK нет Android Emulator. Откройте настройки среды.";
    if (!QFileInfo::exists(sdk+"/platform-tools/adb.exe")) return "Не найден platform-tools/adb.exe.";
    const auto index = avd+"/"+name+".ini";
    if (QFileInfo::exists(index)) return existingProfileError(*this,index);
    if (QFileInfo::exists(avd+"/"+name+".avd"))
        return "Папка AVD для " + name + " уже существует без файла .ini. Выберите другое имя профиля.";
    if (!QFileInfo::exists(imageDir()+"/system.img"))
        return "Не установлен образ Android 14 " + imageLabel(mode) + " x86_64.";
    return {};
}

static QString saveNew(const QString &path, const QString &text) {
    QFile f(path);
    auto bytes=text.toUtf8();
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly) || f.write(bytes)!=bytes.size() || !f.flush())
        return "Не удалось записать "+path+" — "+f.errorString();
    return {};
}
QString Config::createProfile() const {
    auto err=profileError();
    if (!err.isEmpty()) return err;
    const auto index=avd+"/"+name+".ini";
    if (QFileInfo::exists(index)) return existingProfileError(*this,index);
    const auto dir = avd+"/"+name+".avd";
    if (!QDir().mkpath(avd) || !QDir(avd).mkdir(name+".avd")) return "Не удалось создать папку AVD " + dir;
    QString conf = QStringLiteral(
        "AvdId=%1\navd.ini.displayname=%1\nabi.type=x86_64\n"
        "image.sysdir.1=%4/\n"
        "hw.cpu.arch=x86_64\nhw.cpu.ncore=%2\nhw.ramSize=%3\n"
        "hw.lcd.width=720\nhw.lcd.height=1280\nhw.lcd.density=320\n"
        "hw.keyboard=yes\nhw.mainKeys=no\nhw.gpu.enabled=yes\nhw.gpu.mode=auto\n"
        "hw.accelerometer=yes\nhw.sensors.orientation=yes\nhw.battery=yes\n"
        "hw.audioInput=no\nhw.camera.front=none\nhw.camera.back=none\n"
        "disk.dataPartition.size=4G\nvm.heapSize=256\ntag.id=%5\n"
        "tag.display=%6\nshowDeviceFrame=no\n")
        .arg(name).arg(QThread::idealThreadCount() >= 8 ? 4 : 2).arg(newAvdRamMiB())
        .arg(imageSubdir(mode), imageTag(mode), mode == AndroidMode::Light ? "Default" : "Google APIs");
    err=saveNew(dir+"/config.ini",conf);
    if (!err.isEmpty()) return err;
    return saveNew(index,"avd.ini.encoding=UTF-8\npath="+QDir::toNativeSeparators(dir)+"\ntarget=android-34\n");
}
QVariantMap fingerprint(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) return {};
    return {{"sha256",QString::fromLatin1(hash.result().toHex())},{"size",file.size()}};
}
QString clockText(qint64 ts) { return QDateTime::fromMSecsSinceEpoch(ts).toString("dd.MM.yyyy  HH:mm:ss"); }
QString prettySize(qint64 size) { return QLocale(QLocale::Russian).formattedDataSize(size,1); }
}
