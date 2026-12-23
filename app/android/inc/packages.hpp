/** @file
 * @ingroup android
 * @brief Пакеты системных служб и разрешения приложений в редакторе среды.
 */
#pragma once

#include <QStringList>

/** @brief Общие идентификаторы Android для команд ADB, профилей и интерфейса.
 * @ingroup android
 */
namespace Lab::Android::Packages {
inline constexpr auto googlePlayServices = "com.google.android.gms"; /**< Google Play Services. */
inline constexpr auto googleFramework = "com.google.android.gsf";    /**< Google Services Framework. */
inline constexpr auto googleTts = "com.google.android.tts";          /**< Синтез речи Google. */
inline constexpr auto androidCalendar = "com.android.calendar";       /**< Календарь Android. */
inline constexpr auto googleCalendar = "com.google.android.calendar"; /**< Google Календарь. */

/** @brief Пакеты управляемых служб в порядке отображения. */
inline const QStringList &services()
{
    static const QStringList names{googlePlayServices, googleFramework, googleTts, androidCalendar, googleCalendar};
    return names;
}

/** @brief Разрешение для grant и revoke с подписью для перевода при показе. */
struct Permission {
    const char *name;     /**< Короткое имя Android. */
    const char *title;    /**< Исходная подпись в контексте EnvironmentPage. */
    int minimumApi = 0;   /**< Ограничение для показа в интерфейсе. */
};

inline constexpr auto permissionPrefix = "android.permission."; /**< Префикс полного имени. */
/** @brief Исчерпывающий список разрешений, доступных для изменения. */
inline constexpr Permission permissions[] = {
    {"CAMERA", QT_TRANSLATE_NOOP("EnvironmentPage", "Камера")},
    {"RECORD_AUDIO", QT_TRANSLATE_NOOP("EnvironmentPage", "Микрофон")},
    {"ACCESS_COARSE_LOCATION", QT_TRANSLATE_NOOP("EnvironmentPage", "Примерное местоположение")},
    {"POST_NOTIFICATIONS", QT_TRANSLATE_NOOP("EnvironmentPage", "Уведомления"), 33},
    {"READ_CONTACTS", QT_TRANSLATE_NOOP("EnvironmentPage", "Чтение контактов")}
};
}
