/** @file
 * @ingroup images
 * @brief Локальный каталог системных образов Android.
 */
#pragma once

#include "images/inc/android_image.hpp"
#include <QList>
#include <QStringList>

namespace Lab {
/** @ingroup images
 * @brief Поддерживаемые пакеты из репозитория Google.
 */
class ImageCatalog {
public:
    static const QList<AndroidImage> &all(); /**< Все доступные пакеты. */
    /** @brief Возвращает запись по точному ID или пустую запись для неизвестного пакета. */
    static const AndroidImage &get(const QString &id);
    static QString aosp34Id(); /**< Пакет прежнего шаблона AOSP. */
    static QString google34Id(); /**< Пакет прежнего шаблона Google APIs. */
    /** @brief Читает прежние настройки. Для неизвестной комбинации возвращает пустую строку. */
    static QString fromLegacy(const QString &mode, int apiLevel);
    /** @brief Название Android для фактического API устройства, иначе номер API. */
    static QString androidLabel(int api);
    static QStringList requiredFiles(); /**< Общие файлы до создания диска данных. */
};
}
