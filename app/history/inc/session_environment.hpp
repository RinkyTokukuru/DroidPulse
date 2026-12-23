/** @file
 * @ingroup history
 * @brief Снимок условий запуска для истории, повторной проверки и отчёта.
 */
#pragma once

#include <QVariantMap>

namespace History {
/**
 * @brief Отбирает поля снимка для записи и проверяет их при чтении из SQLite.
 * @ingroup history
 * Условия профиля на момент запуска хранятся отдельно от фактического состояния Android.
 * Идентификаторы сторонних пакетов сохраняются только для управляемого эмулятора.
 * Пути к APK и произвольные поля в историю не входят.
 * @param source Снимок от Android или словарь, декодированный из JSON.
 * @param packageName Пакет сеанса, исключаемый из состава сторонних приложений.
 * @return Снимок с типизированными полями или пустой словарь при отсутствии данных.
 */
QVariantMap sessionEnvironment(const QVariantMap &source, const QString &packageName = {});

/**
 * @brief Проверяет, достаточно ли данных для заполнения редактора среды.
 * @ingroup history
 * @param environment Проверенный снимок из sessionEnvironment().
 * @return Истина для снимка управляемого эмулятора с известным образом, именем AVD,
 * пакетом сеанса и полями `packages`, `disabled`, `services`. Пустые списки допустимы.
 * Отсутствие отдельных сведений о сети и геолокации не мешает вернуть остальные условия.
 */
bool canRestoreEnvironment(const QVariantMap &environment);

/**
 * @brief Форматирует условия запуска для диалога истории и отчётов HTML и TXT.
 * @ingroup history
 * @param environment Проверенный снимок. Перед экспортом вызывающий код маскирует секреты.
 * @return Обычный текст без HTML-разметки.
 */
QString describeEnvironment(const QVariantMap &environment);
} // namespace History
