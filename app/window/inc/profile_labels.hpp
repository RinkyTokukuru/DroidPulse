/** @file
 * @ingroup window
 * @brief Общие подписи профилей и служб Android.
 */
#pragma once

#include "profiles/inc/profile.hpp"

namespace UiLab {
/** @brief Отличает пользовательский профиль от одноимённого шаблона. */
QString profileDisplayName(const Lab::Profile &profile, const QList<Lab::Profile> &items);
/** @brief Подпись переключателя или исходный идентификатор неизвестной службы. */
QString serviceTitle(const QString &key);
}
