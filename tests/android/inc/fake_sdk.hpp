/** @file
 * @ingroup tests
 * @brief Имитаторы консольных инструментов Android SDK.
 */
#pragma once

#include <QByteArray>

class QObject;

/** @brief Запускает тест или отвечает как adb.exe либо emulator.exe в зависимости от имени копии. */
int runWithFakeSdk(QObject &suite, int argc, char **argv);
/** @brief Возвращает эталонный PNG для проверки команды screencap. */
QByteArray fakeScreenshot();
