/** @file
 * @ingroup android
 * @brief Разбор текстовых ответов утилит Android SDK и устройства.
 */
#pragma once

#include <QVariantMap>

/**
 * @brief Извлекает данные из вывода ADB, aapt2, Android Emulator и Logcat без запуска процессов.
 * @ingroup android
 */
namespace AndroidParsers {
/**
 * @brief Проверяет имя пакета перед передачей в командную оболочку устройства.
 * @ingroup android
 * @return true, если каждая часть между точками начинается с латинской буквы и содержит
 * только латинские буквы, цифры и подчёркивания.
 */
bool validPackage(const QString &name);
/**
 * @brief Читает versionName указанного пакета из ответа `dumpsys package`.
 * @ingroup android
 * @return Версия активного пакета или пустая строка при отсутствии сведений.
 */
QString installedVersion(const QString &output, const QString &packageName);
/**
 * @brief Разбирает вывод `adb devices`.
 * @ingroup android
 * @return Уникальные серийные номера со статусом `device` в порядке появления.
 */
QStringList onlineDevices(const QString &output);
/**
 * @brief Извлекает поля манифеста и выбирает локализованное название, если оно есть в APK.
 * @ingroup android
 * @param badging Текст ответа `aapt2 dump badging`.
 * @param[out] iconPath Путь к растровому значку внутри APK или пустая строка после успешного
 * разбора без подходящего значка. Допускается nullptr. При неверном имени пакета значение сохраняется.
 * @param language Предпочитаемый язык названия приложения из APK, ru или en.
 * @return Сведения о пакете, версиях, разрешениях, ABI и точке входа либо пустой словарь при неверном имени пакета.
 */
QVariantMap manifest(const QString &badging, QString *iconPath, const QString &language = QStringLiteral("ru"));
/**
 * @brief Извлекает типы и имена компонентов из дерева AndroidManifest.xml.
 * @ingroup android
 * @return Строки для Activity, их псевдонимов, служб, получателей и поставщиков данных.
 */
QStringList components(const QString &xmlTree);
/**
 * @brief Суммирует показатели основного процесса пакета и процессов с суффиксом после двоеточия.
 * @ingroup android
 * @param output Объединённый вывод ps, getprop и dumpsys.
 * @param packageName Имя отслеживаемого пакета.
 * @return Список PID и активная Activity, при наличии также API, ABI, CPU в процентах и PSS в МиБ.
 * Поле `cpuAverage` отмечает использование среднего значения из ps вместо dumpsys.
 */
QVariantMap measurements(const QString &output, const QString &packageName);
/**
 * @brief Проверяет ответ консоли `emu avd name` с необязательной завершающей строкой `OK`.
 * @ingroup android
 * @return Имя профиля либо пустая строка для ошибки или неподходящего формата.
 */
QString avdName(const QString &reply);
/**
 * @brief Проверяет текст ответа `-accel-check` с учётом явных признаков недоступности ускорения.
 * @ingroup android
 * @return true при коде `accel` 0 или подтверждении готовности в ответе без кода.
 */
bool accelerationAvailable(const QString &text);
/**
 * @brief Ищет поле `TotalTime` в ответе `am start -W`.
 * @ingroup android
 * @return Длительность запуска в миллисекундах в виде строки или пустая строка без значения.
 */
QString launchTime(const QString &response);
/**
 * @brief Проверяет вывод `wm user-rotation`.
 * @ingroup android
 * @return true при фиксированном повороте с кодом 1 или 3.
 */
bool landscapeLocked(const QString &response);
/**
 * @brief Распознаёт запуск процесса в ActivityManager и сообщение о сбое в AndroidRuntime.
 * @ingroup android
 * @param line Строка Logcat.
 * @param packageName Имя пакета, включая поиск его дополнительных процессов.
 * @return PID в виде строки либо пустая строка, если соответствия нет.
 */
QString announcedPid(const QString &line, const QString &packageName);
}
