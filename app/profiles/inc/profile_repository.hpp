/** @file
 * @ingroup profiles
 * @brief Постоянное хранилище пользовательских профилей.
 */
#pragma once

#include "profiles/inc/profile.hpp"

namespace Lab {
class ProfileManager;
/**
 * @ingroup profiles
 * @brief Переносит прежние наборы из настроек и атомарно заменяет profiles.json.
 *
 * Менеджер остаётся единственной точкой записи. Снимок файла исключает затирание
 * более свежей версии другим экземпляром менеджера.
 */
class ProfileRepository final {
    friend class ProfileManager;
    /** @brief Привязывает хранилище к каталогу данных текущего экземпляра приложения. */
    explicit ProfileRepository(const QString &root);
    /** @brief Загружает наборы и выбор пользователя или переносит старые записи из settings.ini. */
    QString load(QList<Profile> &profiles, QString &defaultUuid);
    /** @brief Сохраняет список и выбор вместе после сверки последней считанной версии. */
    QString save(const QList<Profile> &profiles, const QString &defaultUuid);
    QString directory; /**< Каталог данных, общий с settings.ini. */
    QByteArray snapshot; /**< Последние считанные байты или пустая строка до первого сохранения. */
};
}
