/** @file
 * @ingroup tests
 * @brief Проверки профилей и страницы среды Android.
 */
#pragma once
#include <QObject>
#include <QTemporaryDir>

/**
 * @ingroup tests
 * @brief Профили, сохранение, защита физического устройства и повтор из истории.
 * Набор CTest — `environment_page`.
 */
class EnvironmentPageTest final : public QObject {
    Q_OBJECT
    QTemporaryDir tmp; /**< Изолированные настройки теста. */

private slots:
    /** @brief Включает тему и временный каталог данных. */
    void initTestCase();
    /** @brief Проверяет раздельные AVD и сохранение двух основных имён. */
    void profiles();
    /** @brief Проверяет сохранение условий без пути APK и изменение только доступных параметров. */
    void persistence();
    /** @brief Переключает профиль, проверяет блокировки и повтор с отключёнными службами. */
    void controls();
    /** @brief Предложения из профиля и истории для ещё не установленных APK. */
    void missingApps_data();
    /** @brief Сохраняет правила при установке APK, отдельных командах и частичном применении. */
    void missingApps();
    /** @brief Проверяет открытие раздела среды и выбор шаблона без подключения к Android. */
    void navigation();
    /** @brief По явному запросу проверяет изменения только на временном AVD с именем DP_Check_*. */
    void disposableDevice();
};
