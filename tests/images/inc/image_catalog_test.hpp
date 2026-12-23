/** @file
 * @ingroup tests
 * @brief Проверки записей каталога системных образов.
 */
#pragma once

#include <QObject>

/** @ingroup tests
 * @brief Целостность метаданных пакетов SDK и чтение старых идентификаторов.
 */
class ImageCatalogTest final : public QObject
{
    Q_OBJECT

private slots:
    /** @brief Сверяет идентификаторы десяти пакетов, их метаданные и уникальность путей. */
    void packages();
    /** @brief Проверяет перенос прежних настроек и подписи версий Android. */
    void legacy();
    /** @brief Исключает установку по неизвестному ID или изменённой записи каталога. */
    void unknown();
};
