/** @file
 * @ingroup images
 * @brief Системный образ Android из каталога SDK.
 */
#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

namespace Lab {
/** @ingroup images
 * @brief Отдельный пакет SDK. Его идентификатор остаётся прежним при обновлении архива.
 */
struct AndroidImage {
    AndroidImage() = default;
    QString id; /**< Идентификатор пакета в SDK. */
    QString name; /**< Название образа для пользователя. */
    QString tag; /**< Тег пакета в SDK и AVD. */
    QString tagDisplay; /**< Отображаемое имя тега в файле AVD. */
    QString abi; /**< Архитектура образа. */
    QString androidLabel; /**< Название выпуска Android. */
    int apiLevel = 0; /**< Уровень API. */
    int revision = 0; /**< Ревизия архива в репозитории. */
    qint64 bytes = 0; /**< Размер ZIP в байтах. */
    qint64 expandedBytes = 0; /**< Резерв места для распаковки. */
    QByteArray sha1; /**< Контрольная сумма ZIP из каталога Google. */

    QString target() const; /**< Относительный путь установки в SDK. */
    QString url() const; /**< Относительный путь ZIP на сервере Google. */
    QString label() const; /**< Название с версией Android, API и ABI. */
    bool complete(const QString &dir) const; /**< Проверяет файлы образа и метаданные SDK. */
    bool valid() const; /**< Запись соответствует известному пакету. */
    bool operator==(const AndroidImage &) const = default;

private:
    friend class ImageCatalog;
    AndroidImage(const QString &packageId, const QString &title, const QString &displayTag,
                 const QString &release, int revision, qint64 bytes, qint64 expandedBytes,
                 const QByteArray &sha1, const QString &archive, std::optional<int> generatedSince = {});

    QString archive; /**< Путь в репозитории Google. */
    std::optional<int> generatedSince; /**< Первая ревизия с empty_data_disk, 0 для всех ревизий. */
};
}
