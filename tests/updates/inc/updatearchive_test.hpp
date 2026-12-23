/** @file
 * @ingroup tests
 * @brief Разбор и проверка переносимого ZIP перед установкой.
 */
#pragma once

#include <QObject>

/**
 * @brief Разбор и проверка переносимого ZIP перед установкой.
 * @ingroup tests
 *
 * Набор CTest — `updatearchive`.
 */
class ArchiveTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Проверяет распаковку записей без сжатия. */
    void stored();
    /** @brief Проверяет структуру переносимого комплекта Windows. */
    void windowsReleaseFormat();
    /** @brief Готовит варианты недопустимых путей внутри ZIP. */
    void invalidNames_data();
    /** @brief Проверяет отклонение недопустимых имён файлов. */
    void invalidNames();
    /** @brief Проверяет запрет ссылок в архиве. */
    void links();
    /** @brief Проверяет целостность записей и ограничения распаковки. */
    void integrityAndLimits();
    /** @brief Проверяет отказ при превышении предела ZIP на один байт до разбора архива. */
    void archiveSizeLimit();
    /** @brief Распаковывает готовый ZIP из APKLAB_TEST_RELEASE_ZIP и сверяет версию комплекта. */
    void stagedReleaseIfProvided();
};
