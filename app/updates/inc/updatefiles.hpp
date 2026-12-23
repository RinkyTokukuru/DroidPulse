/** @file
 * @ingroup updates
 * @brief Проверка состава установки и замена файлов с возможностью отката.
 */
#pragma once

#include <QString>
#include <functional>

namespace Updates {
/**
 * @brief Сверяет оба комплекта с их списками DroidPulse.files без изменения файлов.
 * @ingroup updates
 * Проверяет контрольные суммы и исключает конфликты с посторонними файлами.
 * @param target Абсолютный путь к каталогу установленной программы.
 * @param stage Новая временная папка внутри target с распакованным подкаталогом DroidPulse.
 * @return Пустая строка при успехе или описание препятствия для обновления.
 */
QString checkFiles(const QString &target, const QString &stage);
/**
 * @brief Повторяет проверку, сохраняет старые файлы в backup и устанавливает новый комплект.
 * @ingroup updates
 * Вызывается после выхода прежнего процесса. При сбое замены или запуска
 * пытается восстановить прежние файлы. При неполном откате сохраните папку stage.
 * @param target Абсолютный путь к каталогу установленной программы.
 * @param stage Временный каталог внутри target, которым управляет вызывающая сторона.
 * @param restart Вызывается после замены файлов. Должен вернуть истину при подтверждённом запуске.
 * @return Пустая строка при успехе или описание ошибки и результата предпринятого отката.
 */
QString replaceFiles(const QString &target, const QString &stage, const std::function<bool()> &restart);
}
