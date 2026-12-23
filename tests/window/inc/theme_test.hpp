/** @file
 * @ingroup tests
 * @brief Тема интерфейса и её хранение в профиле.
 */
#pragma once

#include <QObject>
#include <QTemporaryDir>

/** @brief Проверки настройки темы в работающем окне. @ingroup tests */
class ThemeTest final : public QObject {
    Q_OBJECT
    QTemporaryDir tmp; /**< Изолированный профиль без Android SDK. */

private slots:
    /** @brief Загружает оформление в собственном профиле. */
    void initTestCase();
    /** @brief Проверяет светлую тему по умолчанию и восстановление выбора. */
    void startup();
    /** @brief Проверяет кнопки, стрелки и сохранение имён элементов при смене темы и роли. */
    void controls();
    /** @brief Переключает открытые окна, проверяет контраст и сохранность содержимого. */
    void liveSwitch();
};
