/** @file
 * @ingroup tests
 * @brief Проверка встроенных переводов и выбора языка в настройках.
 */
#pragma once

#include <QObject>
#include <QTemporaryDir>

/** @brief Язык, оформление и смена языка открытых окон в изолированном профиле.
 * @ingroup tests
 */
class LocalizationTest final : public QObject {
    Q_OBJECT
    QTemporaryDir tmp; /**< Отдельные настройки и база SQLite. */

private slots:
    /** @brief Готовит профиль без SDK, сети и пользовательской истории. */
    void initTestCase();
    /** @brief Профили без выбора, с устаревшей настройкой и с явным выбором. */
    void preference_data();
    /** @brief Определение языка Windows один раз после получения блокировки профиля. */
    void preference();
    /** @brief Ошибка сохранения возвращает прежний выбор и не переключает окна. */
    void writeFailure();
    /** @brief Перевод нового окна и открытого журнала в светлой и тёмной темах. */
    void liveSwitch_data();
    /** @brief Переключение ru → en → ru без повторного создания окон и потери ввода. */
    void liveSwitch();
    /** @brief Вложенные операции переводят строки на закреплённый язык. */
    void languageScope();
    /** @brief Матрица из двух языков и двух тем. */
    void pages_data();
    /** @brief Проверяет формы, динамические подписи и стандартные кнопки Qt. */
    void pages();
};
