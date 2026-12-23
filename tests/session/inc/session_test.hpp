/** @file
 * @ingroup tests
 * @brief Проверки контроллера сеанса с временным SDK и SQLite без окна.
 */
#pragma once

#include <QObject>

/** @ingroup tests
 * @brief Проверяет переходы SessionController и границы записи сеансов. Набор CTest — `session`.
 */
class SessionTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Проверяет порядок старта и сохранность журнала и метрик без виджетов. */
    void recordingWithoutWidgets();
    /** @brief Установка из APK и запуск при известной либо неизвестной версии на устройстве. */
    void recordedVersion_data();
    /** @brief Сверяет версию в истории и экспортированном отчёте. */
    void recordedVersion();
    /** @brief Запоздалый ответ о версии не открывает запись новой попытки, даже на том же устройстве. */
    void cancelVersion();
    /** @brief Запрос изолированного профиля не может обойти проверку через обычное устройство. */
    void rejectUnconfirmedIsolation();
    /** @brief Ошибки синхронной проверки, запуска Logcat и установки приложения. */
    void startupError_data();
    /** @brief При ошибке история завершается с причиной отказа без запуска Activity. */
    void startupError();
    /** @brief Смена устройства отменяет подготовку до открытия истории. */
    void cancelInspection();
    /** @brief При смене устройства между запросом и подтверждением Logcat установка отменяется. */
    void switchDuringStartup();
    /** @brief Запоздалый результат установки не завершает новый сеанс того же APK. */
    void lateInstall();
    /** @brief Подмена загрузки перед первым Logcat, при переподключении и во время опроса. */
    void reusedEmulatorPort_data();
    /** @brief Смена boot_id завершает запись до попадания чужих строк и PID в SQLite. */
    void reusedEmulatorPort();
    /** @brief При временном обрыве запись продолжается только после подтверждения прежнего boot_id. */
    void reconnectSameBoot();
    /** @brief Ответ прежнего опроса не попадает в новый сеанс того же пакета на том же порту. */
    void lateSample();
    /** @brief Для USB не нужен boot_id и сохраняется прямой запуск adb logcat. */
    void phoneMonitor();
};
