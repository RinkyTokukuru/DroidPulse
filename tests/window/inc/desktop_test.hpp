/** @file
 * @ingroup tests
 * @brief Интеграция главного окна с Android и журналом.
 */
#pragma once

#include <QObject>
#include <QTemporaryDir>

/**
 * @brief Интеграция главного окна с Android и журналом.
 * @ingroup tests
 *
 * Набор CTest — `desktop`.
 */
class DesktopTest : public QObject
{
    Q_OBJECT

    QTemporaryDir tmp; /**< Изолированные настройки и база на время тестирования основного окна. */

private slots:
    /** @brief Перенаправляет данные во временный каталог. */
    void initTestCase();
    /** @brief Проверяет создание и сохранность профиля AVD. */
    void profile();
    /** @brief Проверяет страницы и повторное отделение журнала клавишами Ctrl+J. */
    void basic();
    /** @brief Поздний результат чтения APK не возвращает удалённую запись до следующего открытия. */
    void removeDuringAnalysis();
    /** @brief Установка, прямой запуск и закрытие до уведомления о готовности журнала. */
    void monitorStartup_data();
    /** @brief Проверяет барьер Logcat и сохранение отказа запуска в завершённом сеансе. */
    void monitorStartup();
    /** @brief Открывает демо-APK через AAPT2 и сверяет запись библиотеки и окно сведений. */
    void openDemo();
    /** @brief Устанавливает демо-APK на работающий эмулятор из APKLAB_TEST_EMULATOR и проверяет сеанс до экспорта. */
    void emulator();
};
