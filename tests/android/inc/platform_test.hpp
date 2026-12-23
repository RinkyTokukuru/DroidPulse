/** @file
 * @ingroup tests
 * @brief Создание профилей AVD и чтение сохранённых настроек.
 */
#pragma once

#include <QObject>

/**
 * @brief Создание профилей AVD и чтение сохранённых настроек.
 * @ingroup tests
 *
 * Набор CTest — `platform`.
 */
class PlatformTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Проверяет, что повторный запуск не перезаписывает существующий профиль. */
    void newProfileOnly();
    /** @brief Проверяет чтение имён прежних устройств и приоритет идентификатора образа. */
    void migrateProfileNames();
    /** @brief Смена путей оставляет прежний выбор, в том числе неявный для старых AVD. */
    void savePaths();
    /** @brief Исключает опасные для файловой системы Windows имена устройств. */
    void avdNames();
    /** @brief Проверяет новое устройство и изменение только явных ключей перед запуском. */
    void hardware();
    /** @brief Проверяет границы ручного ввода, чётность сторон экрана и автоматические значения. */
    void hardwareLimits();
    /** @brief Проверяет создание AVD по каждой записи каталога. */
    void imageProfiles();
    /** @brief Проверяет полноту образа с готовым или создаваемым эмулятором диском данных. */
    void imageContents();
    /** @brief Проверяет внешнее размещение образа, перенос SDK и подключение к работающему AVD. */
    void imagePaths();
    /** @brief Блокировки, перенаправленные пути и неподходящие образы исключают изменение файлов. */
    void protectedHardware();
};
