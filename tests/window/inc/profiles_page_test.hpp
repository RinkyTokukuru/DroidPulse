/** @file
 * @ingroup tests
 * @brief Автономный редактор профилей и применение языка.
 */
#pragma once

#include <QObject>
#include <QTemporaryDir>

/** @ingroup tests
 * @brief Проверяет работу редактора без подключения эмулятора и SDK.
 */
class ProfilesPageTest final : public QObject {
    Q_OBJECT
    QTemporaryDir tmp; /**< Изолированные настройки тестового процесса. */

private slots:
    /** Устанавливает отдельный каталог данных и загружает переводы. */
    void initTestCase();
    /** Создание, клонирование, изменение, выбор и удаление профилей. */
    void lifecycle();
    /** Значения нового профиля и выбор размера при смене AVD. */
    void defaultsAndScreenSize();
    /** @brief Проверяет список разрешений, поворот, сохранение обеих ориентаций и независимый DPI. */
    void resolutionPresets();
    /** @brief Проверяет ручной ввод, возврат к черновику, перевод и распознавание сохранённой пары. */
    void customResolution();
    /** @brief Меняет образ и проверяет изоляцию, имя AVD и сохранение условий. */
    void images();
    /** Ввод для общего AVD не теряется при навигации и смене языка или темы. */
    void drafts();
    /** Проверяет границы элементов в узком окне и перевод целиком. */
    void layout();
};
