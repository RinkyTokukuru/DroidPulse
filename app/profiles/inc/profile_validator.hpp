/** @file
 * @ingroup profiles
 * @brief Проверка параметров профиля и условий Android.
 */
#pragma once

#include "profiles/inc/profile.hpp"

namespace Lab {
/**
 * @ingroup profiles
 * @brief Проверяет планируемую конфигурацию независимо от наличия работающего устройства.
 */
class ProfileValidator final {
public:
    /** @brief Проверяет имя, AVD, образ, параметры запуска и наборы пакетов. */
    static QString validate(const Profile &profile, const Config &base, const QList<Profile> &profiles);
    /** @brief Проверяет совпадение образа и изоляции у профилей одного AVD. */
    static QString avdError(const Profile &profile, const Config &base, const QList<Profile> &profiles);
    /** @brief Допускает только известные логические параметры, службы и имена пакетов. */
    static QString optionsError(const QVariantMap &options);
};
}
