/** @file
 * @ingroup tests
 * @brief Страницы, ресурсы и диалоги приложения в режиме Qt offscreen.
 */
#pragma once

#include <QObject>
#include <QTemporaryDir>

/**
 * @brief Страницы, ресурсы и диалоги приложения в режиме Qt offscreen.
 * @ingroup tests
 *
 * Набор CTest — `pages`.
 */
class PagesTest : public QObject
{
    Q_OBJECT

    QTemporaryDir tmp; /**< Изолированные данные для проверок страниц и диалогов. */

private slots:
    /** @brief Изолирует данные окна и применяет тему. */
    void initTestCase();
    /** @brief Сверяет встроенную таблицу стилей, логотип и цвет иконок. */
    void bundledResources();
    /** @brief Проверяет предложение обновления из кэша в строке состояния. */
    void updates();
    /** @brief Проверяет согласие с лицензией перед загрузкой SDK. */
    void consent();
    /** @brief Проверяет сохранение путей, активного профиля и выбор его образа при установке. */
    void profilePaths();
    /** @brief Исключает запуск и установку SDK при конфликте образов или повреждении профилей. */
    void invalidLaunchProfile();
    /** @brief Проверяет выбор APK по пути после обновления и перевода библиотеки. */
    void librarySelection();
    /** @brief Проверяет команды строки под указателем и выбор с клавиатуры при обновлении таблицы. */
    void libraryContextMenu();
    /** @brief Удаляет записи через главное окно и сверяет библиотеку, недавние APK и исходный файл. */
    void libraryRemoval();
    /** @brief Проверяет состояния записи и выбор сеанса для просмотра и экспорта. */
    void historySelection();
    /** @brief Проверяет смену выбранного устройства на странице запуска. */
    void deviceSelection();
    /** @brief Открывает сеанс и проверяет смену языка при просмотре отметок со снимком и без него. */
    void sessionReview();
    /** @brief Проверяет границы журнала и контекста отметок. */
    void reviewLimit();
    /** @brief Проверяет отпечатки при повторном открытии APK и запоздалом ответе. */
    void apkFingerprint();
};
