/** @file
 * @ingroup core
 * @brief Ключи и группы файла settings.ini, включая записи прежних версий.
 */
#pragma once

/** @brief Имена записей QSettings, сохраняемые между версиями DroidPulse.
 * @ingroup core
 */
namespace Lab::SettingsKeys {
inline constexpr auto sdk = "sdk"; /**< Выбранный каталог SDK. */
inline constexpr auto avd = "avd"; /**< Выбранный каталог виртуальных устройств. */
inline constexpr auto name = "name"; /**< Прежнее имя AVD с Google APIs. */
inline constexpr auto lightName = "lightName"; /**< Имя AVD с AOSP. */
inline constexpr auto imageId = "imageId"; /**< Идентификатор системного образа. */
inline constexpr auto mode = "mode"; /**< Прежний способ выбора образа. */
inline constexpr auto environmentAvd = "environment/avd"; /**< Имя выделенного AVD. */
inline constexpr auto environmentProfiles = "environment/profiles"; /**< Наборы до переноса в profiles.json. */

inline constexpr auto language = "ui/language"; /**< Язык интерфейса. */
inline constexpr auto theme = "ui/theme"; /**< Тема интерфейса. */
inline constexpr auto setupOffered = "android/setupOffered"; /**< Признак показа предложения установить SDK. */
inline constexpr auto licenseSha256 = "android/licenseSha256"; /**< Хеш принятого текста лицензии SDK. */
inline constexpr auto acceptedUtc = "android/acceptedUtc"; /**< Время принятия лицензии в UTC. */

inline constexpr auto updates = "updates"; /**< Группа настроек обновлений. */
inline constexpr auto repo = "repo"; /**< Прежний источник обновлений внутри группы updates. */
inline constexpr auto lastCheck = "lastCheck"; /**< Время проверки в группе updates или подгруппе источника. */
inline constexpr auto available = "available"; /**< Доступная версия в той же группе, что и lastCheck. */
}
