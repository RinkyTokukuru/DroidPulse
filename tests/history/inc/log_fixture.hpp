/** @file
 * @ingroup tests
 * @brief Генератор записей SQLite и тестовых данных для экспорта.
 */
#pragma once

#include <QVariant>

/** @brief Генератор записей SQLite и тестовых данных для экспорта.
 * @ingroup tests
 */
namespace HistoryFixtures {
/** @brief Возвращает снимок управляемого эмулятора с отключёнными приложением, сервисом и геолокацией. */
inline QVariantMap environment()
{
    return {{"profile", "Интеграция <QA>"}, {"profileId", "integration"},
            {"avd", "Lab_34"}, {"imageId", "system-images;android-34;google_apis;x86_64"}, {"api", 34}, {"abi", "x86_64"},
            {"managed", true}, {"captured", true}, {"google", "disabled"}, {"package", "demo"},
            {"packages", QStringList{"org.lab.chat", "org.lab.mail"}}, {"disabled", QStringList{"org.lab.chat"}},
            {"services", QVariantMap{{"com.google.android.gms", false}, {"com.google.android.gsf", true}}},
            {"ramMiB", 3072}, {"location", false}, {"wifi", true}, {"mobile", false}};
}

/** @brief Создаёт строку с HTML-разметкой и тестовым секретом для проверки экранирования и маскирования. */
inline QVariantMap logAt(qint64 timestamp)
{
    return {{"ts", timestamp}, {"level", "E"}, {"tag", "Example"}, {"pid", "1234"},
            {"app", true}, {"event", false}, {"issue", "Проблема сети"},
            {"text", "Ошибка <script>test</script> password=do-not-show"}};
}
} // namespace HistoryFixtures
