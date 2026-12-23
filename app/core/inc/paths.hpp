/** @file
 * @ingroup core
 * @brief Выбор каталога настроек, истории и локальной среды Android.
 */
#pragma once

#include <QString>

namespace Lab {
/**
 * @brief Определяет каталог данных без создания папок и переноса файлов.
 * @ingroup core
 * Сначала учитывает `APKLAB_DATA`, затем существующую папку `data` в дереве проекта.
 * В остальных случаях ищет данные прежних установок или выбирает локальный каталог приложения.
 * @param appDir Каталог исполняемого файла для поиска проекта. По умолчанию берётся путь приложения.
 * @return Абсолютный путь с разделителями `/`.
 */
QString dataRoot(const QString &appDir = {});

/** @brief Путь к settings.ini в переданном каталоге данных или в текущей установке. @ingroup core */
QString settingsPath(const QString &root = dataRoot());
/** @brief Путь к profiles.json в том же каталоге, что и настройки. @ingroup core */
QString profilesPath(const QString &root = dataRoot());
/** @brief Абсолютный путь к history.sqlite, в том числе для относительного каталога данных. @ingroup core */
QString historyPath(const QString &root = dataRoot());
/** @brief Каталог SDK, которым управляет DroidPulse, независимо от выбранного внешнего SDK. @ingroup core */
QString defaultSdkPath(const QString &root = dataRoot());
/** @brief Стандартный каталог AVD до применения настроек пользователя. @ingroup core */
QString defaultAvdPath(const QString &root = dataRoot());

/** @brief Пути относительно SDK и имя анализатора внутри каждой версии Build-Tools.
 * @ingroup core
 */
namespace SdkTools {
inline constexpr auto adb = "platform-tools/adb.exe"; /**< Клиент Android Debug Bridge. */
inline constexpr auto emulator = "emulator/emulator.exe"; /**< Исполняемый файл эмулятора. */
inline constexpr auto buildTools = "build-tools"; /**< Каталог установленных версий Build-Tools. */
inline constexpr auto aapt2 = "aapt2.exe"; /**< Анализатор APK в каталоге версии. */
}

/** @brief Путь к ADB в указанном SDK без поиска в переменных окружения. @ingroup core */
QString adbPath(const QString &sdk);
/** @brief Путь к эмулятору в указанном SDK без поиска в переменных окружения. @ingroup core */
QString emulatorPath(const QString &sdk);
}
