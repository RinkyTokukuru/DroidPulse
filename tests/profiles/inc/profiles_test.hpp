/** @file
 * @ingroup tests
 * @brief Проверки профилей без установки SDK и запуска Android.
 */
#pragma once

#include <QObject>
#include <QTemporaryDir>

/**
 * @ingroup tests
 * @brief Тесты набора CTest profiles с отдельным каталогом для каждой проверки.
 */
class ProfilesTest final : public QObject {
    Q_OBJECT
private slots:
    /** @brief Выбирает чистую папку данных для одного теста. */
    void init();
    /** @brief Возвращает исходный путь данных. */
    void cleanup();
    /** @brief Проверяет неизменяемые шаблоны, исходное устройство и прежние имена AVD. */
    void templatesAndConfig();
    /** @brief Профиль по умолчанию имеет приоритет над прежними настройками при смене каталогов. */
    void legacyPaths();
    /** @brief Проверяет служебное создание AVD из профиля по умолчанию и отказ при ошибках. */
    void prepareDefaultAvd();
    /** @brief Сверяет UUID, параметры запуска и выбор по умолчанию после перезапуска. */
    void lifecycle();
    /** @brief Проверяет допустимые параметры и отказ при конфликтах имён и образов. */
    void validation();
    /** @brief Переносит прежние записи ровно один раз, включая конфликтующее имя. */
    void migration();
    /** @brief Загружает пороги v1 без записи и проверяет явный переход к набору уровней нового формата. */
    void legacyThresholds();
    /** @brief Проверяет каждый образ, копирование и защиту занятого имени AVD. */
    void images();
    /** @brief Загружает формат v2 и переносит профиль в v4 с прежним UUID только при записи. */
    void upgradeV2();
    /** @brief Переносит два разных образа одного API из v3, отклоняет неоднозначные поля и неизвестный ID. */
    void upgradeV3();
    /** @brief Исключает повреждённые или неоднозначные поля фильтра при загрузке. */
    void invalidLevels();
    /** @brief Проверяет отказ записи при ошибке формата, конфликте версий и блокировке. */
    void storageErrors();
private:
    QTemporaryDir root; /**< Временный каталог без пользовательских настроек. */
    QByteArray previous; /**< Исходное значение APKLAB_DATA. */
    QString path; /**< Каталог отдельной проверки. */
};
