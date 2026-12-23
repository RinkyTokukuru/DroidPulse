#include "android/inc/platform.hpp"
#include "core/inc/paths.hpp"
#include "core/inc/settings_keys.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QThread>
#include <QSaveFile>
#include <QSet>
#include <QLockFile>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace Lab {
namespace Limits = Android::HardwareLimits;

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

Config Config::read(QString *error) {
    const QString root=dataRoot();
    QSettings s(settingsPath(root), QSettings::IniFormat);
    auto sdk = defaultSdkPath(root);
    if (!QFileInfo::exists(adbPath(sdk))) {
        for (const auto &candidate : QStringList{qEnvironmentVariable("ANDROID_HOME"),
             qEnvironmentVariable("ANDROID_SDK_ROOT"), qEnvironmentVariable("LOCALAPPDATA")+"/Android/Sdk"}) {
            if (!candidate.isEmpty() && QFileInfo::exists(adbPath(candidate))) {
                sdk=QDir::fromNativeSeparators(candidate);
                break;
            }
        }
    }
    Config cfg;
    cfg.sdk = s.value(SettingsKeys::sdk, sdk).toString();
    cfg.avd = s.value(SettingsKeys::avd, defaultAvdPath(root)).toString();
    // APK Lab 1.1 stored its Google APIs profile under "name". The standard
    // profile may exist even when the user has never saved settings.
    const auto legacyName = s.value(SettingsKeys::name).toString().trimmed();
    const auto lightName = s.value(SettingsKeys::lightName).toString().trimmed();
    if (!legacyName.isEmpty()) cfg.compatibleName = legacyName;
    if (!lightName.isEmpty()) cfg.lightName = lightName;
    if (s.contains(SettingsKeys::imageId)) {
        cfg.imageId = s.value(SettingsKeys::imageId).toString();
    } else if (s.contains(SettingsKeys::mode)) {
        cfg.imageId = ImageCatalog::fromLegacy(s.value(SettingsKeys::mode).toString(), 34);
    } else {
        const bool legacy = !legacyName.isEmpty() || QFileInfo::exists(cfg.avd + "/" + cfg.compatibleName + ".ini");
        cfg.imageId = legacy ? ImageCatalog::google34Id() : ImageCatalog::aosp34Id();
    }
    const auto dedicated = s.value(SettingsKeys::environmentAvd).toString();
    if (cfg.imageId == ImageCatalog::aosp34Id())
        cfg.name = dedicated == isolatedAvd ? dedicated : cfg.lightName;
    else if (cfg.imageId == ImageCatalog::google34Id())
        cfg.name = dedicated == integrationAvd ? dedicated : cfg.compatibleName;
    if (error) {
        const QFileInfo file(s.fileName());
        const bool unreadable = file.exists() && (!file.isFile() || !file.isReadable());
        *error = !unreadable && s.status() == QSettings::NoError ? QString()
            : QCoreApplication::translate("AndroidConfig", "Не удалось прочитать настройки %1.")
                .arg(QDir::toNativeSeparators(s.fileName()));
    }
    return cfg;
}

static void preserveLegacyImage(QSettings &settings, const QString &oldHome, const QString &newHome)
{
    // У старых установок без явного выбора наличие индекса APK_Lab_34 определяло
    // исходный шаблон. Смена каталога не должна менять его после перезапуска.
    if (oldHome == newHome || settings.contains(SettingsKeys::imageId) || settings.contains(SettingsKeys::mode)
        || !settings.value(SettingsKeys::name).toString().trimmed().isEmpty()) return;
    const auto index = "/" + Config{}.compatibleName + ".ini";
    const bool compatible = QFileInfo::exists(oldHome + index);
    if (compatible != QFileInfo::exists(newHome + index))
        settings.setValue(SettingsKeys::imageId, compatible ? ImageCatalog::google34Id() : ImageCatalog::aosp34Id());
}

bool Config::savePaths() const {
    const auto root = dataRoot();
    QSettings s(settingsPath(root), QSettings::IniFormat);
    preserveLegacyImage(s, s.value(SettingsKeys::avd, defaultAvdPath(root)).toString(), avd);
    s.setValue(SettingsKeys::sdk, sdk);
    s.setValue(SettingsKeys::avd, avd);
    s.sync();
    return s.status() == QSettings::NoError;
}
QString Config::imageDir() const
{
    const auto target = image().target();
    return target.isEmpty() || sdk.isEmpty() ? QString() : QDir(sdk).filePath(target);
}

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

static QString existingProfileError(const Config &cfg, const QString &index, QString *configFile = nullptr,
                                    QSize *screen = nullptr, QString *imageRoot = nullptr) {
    const auto location = avdValues(index);
    if (location.isEmpty()) return QCoreApplication::translate("AndroidConfig", "Не удалось прочитать описание профиля %1").arg(index);
    const QDir home(cfg.avd);
    auto dir = QDir::fromNativeSeparators(location.value("path"));
    if (dir.isEmpty() && !location.value("path.rel").isEmpty())
        dir = "../" + QDir::fromNativeSeparators(location.value("path.rel"));
    if (dir.isEmpty()) dir = cfg.name + ".avd";
    const auto file = QDir(home.absoluteFilePath(dir)).filePath("config.ini");
    if (configFile) *configFile = QDir::cleanPath(file);
    const auto values = avdValues(file);
    const auto tag = values.value("tag.id");
    const auto image = QDir::fromNativeSeparators(values.value("image.sysdir.1"));
    if (image.isEmpty() && (tag.isEmpty() || location.value("target").isEmpty()))
        return QCoreApplication::translate("AndroidConfig", "Не удалось определить образ профиля %1. Проверьте %2 или выберите другое имя AVD.").arg(cfg.name, file);
    const auto &selected = cfg.image();
    const auto expected = selected.target();
    const auto clean = QDir::cleanPath(image);
    const auto target = location.value("target");
    const auto abi = values.value("abi.type");
    const auto arch = values.value("hw.cpu.arch");
    if ((!target.isEmpty() && target != QStringLiteral("android-%1").arg(selected.apiLevel))
        || (!abi.isEmpty() && abi != selected.abi) || (!arch.isEmpty() && arch != selected.abi)
        || (!tag.isEmpty() && tag != selected.tag)
        || (!image.isEmpty() && clean.compare(expected,Qt::CaseInsensitive) != 0
            && !(QDir::isAbsolutePath(clean) && clean.endsWith("/" + expected, Qt::CaseInsensitive)))) {
        return QCoreApplication::translate("AndroidConfig", "Профиль %1 использует другой образ. Для %2 выберите другое имя AVD. Данные профиля сохранены.")
            .arg(cfg.name, selected.label());
    }
    if (imageRoot && QDir::isAbsolutePath(clean)) *imageRoot = clean;
    if (screen) {
        auto pixels = [&](const QString &key) {
            return values.value(key).section('#', 0, 0).section(';', 0, 0).trimmed().toInt();
        };
        const int width = pixels("hw.lcd.width");
        const int height = pixels("hw.lcd.height");
        if (Config::validDimension(width)) screen->setWidth(width);
        if (Config::validDimension(height)) screen->setHeight(height);
    }
    return {};
}

QSize Config::screenSize() const
{
    if (!image().valid() || !validAvdName(name) || !QDir::isAbsolutePath(avd)) return Limits::defaultScreen;
    const auto index = avd + "/" + name + ".ini";
    QSize screen = Limits::defaultScreen;
    if (QFileInfo::exists(index)) existingProfileError(*this, index, nullptr, &screen);
    return screen;
}

bool Config::validAvdName(const QString &name)
{
    static const QRegularExpression allowed(R"(\A[A-Za-z0-9_-][A-Za-z0-9_.-]{0,62}\z)");
    static const QRegularExpression reserved(R"(\A(?:CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(?:\.|\z))",
                                             QRegularExpression::CaseInsensitiveOption);
    return allowed.match(name).hasMatch() && !name.endsWith('.') && !reserved.match(name).hasMatch()
        && name != "KO" && name != "OK";
}

QString Config::dimensionError()
{
    return QCoreApplication::translate("AndroidConfig", "Укажите чётные размеры экрана от %1 до %2 пикселей.")
        .arg(minDimension).arg(maxDimension);
}

QString Config::hardwareError() const
{
    if (ramMiB && (ramMiB < Limits::minRamMiB || ramMiB > Limits::maxRamMiB))
        return QCoreApplication::translate("AndroidConfig", "Укажите от %1 до %2 МиБ оперативной памяти или выберите «Авто».")
            .arg(Limits::minRamMiB).arg(Limits::maxRamMiB);
    if (cores && (cores < Limits::minCores || cores > Limits::maxCores))
        return QCoreApplication::translate("AndroidConfig", "Укажите от %1 до %2 ядер или выберите «Авто».")
            .arg(Limits::minCores).arg(Limits::maxCores);
    for (const int size : {width, height})
        if (size && !validDimension(size)) return dimensionError();
    if (dpi && (dpi < Limits::minDpi || dpi > Limits::maxDpi))
        return QCoreApplication::translate("AndroidConfig", "Укажите плотность экрана от %1 до %2 DPI или выберите «Авто».")
            .arg(Limits::minDpi).arg(Limits::maxDpi);
    return {};
}

QString Config::avdError() const
{
    return inspectAvd(nullptr);
}

bool Config::imageInstalled() const
{
    QString root;
    return inspectAvd(&root).isEmpty() && QDir::isAbsolutePath(root)
        && image().complete(root);
}

QString Config::inspectAvd(QString *imageRoot) const
{
    if (!image().valid())
        return QCoreApplication::translate("AndroidConfig", "Неизвестный образ Android. Выберите образ из каталога.");
    if ((name.compare(isolatedAvd, Qt::CaseInsensitive) == 0 && (imageId != ImageCatalog::aosp34Id() || name != isolatedAvd))
        || (name.compare(integrationAvd, Qt::CaseInsensitive) == 0 && (imageId != ImageCatalog::google34Id() || name != integrationAvd)))
        return QCoreApplication::translate("AndroidConfig", "Для другого образа Android выберите отдельный AVD.");
    if (!validAvdName(name))
        return QCoreApplication::translate("AndroidConfig", "Недопустимое имя AVD. Используйте до 63 латинских букв, цифры, дефис, подчёркивание и точки внутри имени.");
    if (imageRoot) *imageRoot = imageDir();
    if (avd.isEmpty()) return {};
    if (!QDir::isAbsolutePath(avd))
        return QCoreApplication::translate("AndroidConfig", "Укажите полные пути к SDK и папке AVD.");
    const auto index = avd+"/"+name+".ini";
    if (QFileInfo::exists(index)) return existingProfileError(*this,index,nullptr,nullptr,imageRoot);
    if (QFileInfo::exists(avd+"/"+name+".avd"))
        return QCoreApplication::translate("AndroidConfig", "Папка AVD для %1 уже существует без файла .ini. Выберите другое имя профиля.").arg(name);
    return {};
}

QString Config::profileError(bool connecting) const {
    if (!QDir::isAbsolutePath(sdk) || !QDir::isAbsolutePath(avd)) return QCoreApplication::translate("AndroidConfig", "Укажите полные пути к SDK и папке AVD.");
    if (const auto error = hardwareError(); !error.isEmpty()) return error;
    QString root;
    if (const auto error = inspectAvd(&root); !error.isEmpty()) return error;
    if (!QFileInfo::exists(adbPath(sdk))) return QCoreApplication::translate("AndroidConfig", "Не найден platform-tools/adb.exe.");
    if (connecting && QFileInfo(avd + "/" + name + ".ini").isFile()) return {};
    if (!QFileInfo::exists(emulatorPath(sdk))) return QCoreApplication::translate("AndroidConfig", "В SDK нет Android Emulator. Откройте настройки среды.");
    if (!image().complete(root))
        return QCoreApplication::translate("AndroidConfig", "Не найден образ %1 в %2. Установите образ или проверьте путь AVD.")
            .arg(image().label(), QDir::toNativeSeparators(root));
    return {};
}

static QString saveNew(const QString &path, const QString &text) {
    QFile f(path);
    auto bytes=text.toUtf8();
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly) || f.write(bytes)!=bytes.size() || !f.flush())
        return QCoreApplication::translate("AndroidConfig", "Не удалось записать %1 — %2").arg(path, f.errorString());
    return {};
}
QString Config::createProfile() const {
    auto err=profileError();
    if (!err.isEmpty()) return err;
    const auto index=avd+"/"+name+".ini";
    if (QFileInfo::exists(index)) return existingProfileError(*this,index);
    const auto dir = avd+"/"+name+".avd";
    if (!QDir().mkpath(avd) || !QDir(avd).mkdir(name+".avd")) return QCoreApplication::translate("AndroidConfig", "Не удалось создать папку AVD %1").arg(dir);
    const auto &selected = image();
    QString conf = QStringLiteral(
        "AvdId=%1\navd.ini.displayname=%1\nabi.type=%10\n"
        "image.sysdir.1=%4/\n"
        "hw.cpu.arch=%10\nhw.cpu.ncore=%2\nhw.ramSize=%3\n"
        "hw.lcd.width=%7\nhw.lcd.height=%8\nhw.lcd.density=%9\n"
        "hw.keyboard=yes\nhw.mainKeys=no\nhw.gpu.enabled=yes\nhw.gpu.mode=auto\n"
        "hw.accelerometer=yes\nhw.sensors.orientation=yes\nhw.battery=yes\n"
        "hw.audioInput=no\nhw.camera.front=none\nhw.camera.back=none\n"
        "disk.dataPartition.size=4G\nvm.heapSize=256\ntag.id=%5\n"
        "tag.display=%6\nshowDeviceFrame=no\n")
        .arg(name).arg(cores ? cores : (QThread::idealThreadCount() >= 8 ? 4 : 2)).arg(ramMiB ? ramMiB : newAvdRamMiB())
        .arg(selected.target(), selected.tag, selected.tagDisplay)
        .arg(width ? width : Limits::defaultScreen.width()).arg(height ? height : Limits::defaultScreen.height())
        .arg(dpi ? dpi : Limits::defaultDpi)
        .arg(selected.abi);
    err=saveNew(dir+"/config.ini",conf);
    if (!err.isEmpty()) return err;
    return saveNew(index,"avd.ini.encoding=UTF-8\npath="+QDir::toNativeSeparators(dir)+"\ntarget=android-"+QString::number(selected.apiLevel)+"\n");
}
namespace {
QString busyAvd()
{
    return QCoreApplication::translate("AndroidConfig", "AVD занят. Закройте эмулятор перед изменением параметров устройства.");
}

QString protectedAvd()
{
    return QCoreApplication::translate("AndroidConfig", "Не удалось безопасно изменить параметры AVD. Выберите «Авто» или укажите новое имя AVD.");
}

bool redirected(const QString &path)
{
    const QFileInfo info(path);
    return info.isSymbolicLink() || info.isJunction();
}

QByteArray updatedHardware(const QByteArray &before, const Config &cfg)
{
    QMap<QByteArray, int> fields{{"hw.ramSize", cfg.ramMiB}, {"hw.cpu.ncore", cfg.cores},
                                {"hw.lcd.width", cfg.width}, {"hw.lcd.height", cfg.height},
                                {"hw.lcd.density", cfg.dpi}};
    QSet<QByteArray> seen;
    auto lines = before.split('\n');
    for (auto &line : lines) {
        const auto eq = line.indexOf('=');
        if (eq <= 0) continue;
        const auto key = line.left(eq).trimmed();
        const int value = fields.value(key);
        if (!value) continue;
        if (seen.contains(key)) return {};
        seen.insert(key);
        qsizetype start = eq + 1;
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
        qsizetype end = start;
        while (end < line.size() && line[end] >= '0' && line[end] <= '9') ++end;
        const auto suffix = line.mid(end).trimmed();
        if (end == start || (!suffix.isEmpty() && !suffix.startsWith('#') && !suffix.startsWith(';'))) return {};
        if (line.mid(start, end-start).toInt() != value) line.replace(start, end-start, QByteArray::number(value));
    }
    auto after = lines.join('\n');
    const auto newline = before.contains("\r\n") ? "\r\n" : "\n";
    for (const auto &[key, value] : fields.asKeyValueRange()) {
        if (!value || seen.contains(key)) continue;
        if (!after.endsWith('\n')) after += newline;
        after += key + '=' + QByteArray::number(value) + newline;
    }
    return after;
}
}

AvdGuard::~AvdGuard()
{
#ifdef Q_OS_WIN
    for (const auto handle : handles) CloseHandle(handle);
#endif
}

bool AvdGuard::tryLock(const QString &dir)
{
    const QDir folder(dir);
    if (!folder.isReadable()) return false;
    const auto locks = folder.entryInfoList({"*.lock", "*.lock.*"}, QDir::AllEntries | QDir::System | QDir::Hidden);
#ifdef Q_OS_WIN
    // После завершения эмулятора может остаться обычный multiinstance.lock.
    // Открываем без совместного доступа и не переходим по ссылкам.
    constexpr auto instance = "multiinstance.lock";
    for (const auto &file : locks) {
        if (file.fileName() != instance || file.isSymbolicLink() || file.isJunction() ||
            file.isShortcut() || !file.isFile()) return false;
    }
    const auto path = folder.canonicalPath();
    if (path.isEmpty()) return false;
    const auto key = path.toCaseFolded();
    if (handles.contains(key)) return true;
    const auto file = QDir::toNativeSeparators(QDir(path).filePath(instance));
    const auto handle = CreateFileW(reinterpret_cast<LPCWSTR>(file.utf16()), GENERIC_READ, 0,
                                    nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND && locks.isEmpty();
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info) || info.nNumberOfLinks != 1 ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE))) {
        CloseHandle(handle);
        return false;
    }
    handles.insert(key, handle);
    return true;
#else
    return locks.isEmpty();
#endif
}

QString Config::prepareLaunch(bool *changed) const
{
    if (changed) *changed = false;
    if (!ramMiB && !cores && !width && !height && !dpi) return {};
    if (const auto error = hardwareError(); !error.isEmpty()) return error;
    if (const auto error = avdError(); !error.isEmpty()) return error;
    if (!QDir::isAbsolutePath(avd)) return protectedAvd();
    const auto index = avd + "/" + name + ".ini";
    const auto dir = QDir::cleanPath(avd + "/" + name + ".avd");
    QString path;
    if (const auto error = existingProfileError(*this, index, &path); !error.isEmpty()) return error;
    if (path.compare(dir + "/config.ini", Qt::CaseInsensitive) != 0 ||
        redirected(index) || redirected(dir) || redirected(path)) return protectedAvd();

    QLockFile lock(dir + "/droidpulse-hardware.guard");
    if (!lock.tryLock(0)) return busyAvd();
    AvdGuard instance;
    if (!instance.tryLock(dir)) return busyAvd();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return protectedAvd();
    const auto before = file.readAll();
    if (file.error() != QFile::NoError || before.isEmpty()) return protectedAvd();
    const auto after = updatedHardware(before, *this);
    if (after.isEmpty()) return protectedAvd();
    if (before == after) return {};
    file.close();
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(after) != after.size()) return protectedAvd();
    if (!file.open(QIODevice::ReadOnly) || file.readAll() != before || file.error() != QFile::NoError) return protectedAvd();
    file.close();
    if (!output.commit()) return protectedAvd();
    if (changed) *changed = true;
    return {};
}

QVariantMap fingerprint(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) return {};
    return {{"sha256",QString::fromLatin1(hash.result().toHex())},{"size",file.size()}};
}
}
