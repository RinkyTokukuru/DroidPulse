/** @file
 * @ingroup tests
 * @brief Генератор входных данных для анализа и отображения Logcat.
 */
#pragma once

#include <QString>

/** @brief Генератор входных данных для анализа и отображения Logcat.
 * @ingroup tests
 */
namespace LogFixture {

/** @brief Формирует строку Logcat в формате threadtime с заданными PID, тегом и уровнем. */
inline QString line(int pid, const QString &msg, const QString &level = "E", const QString &tag = "AndroidRuntime")
{
    return QStringLiteral("12-20 18:41:12.123  %1  1001 %2 %3  : %4")
        .arg(pid).arg(level, tag, msg);
}

} // namespace LogFixture
