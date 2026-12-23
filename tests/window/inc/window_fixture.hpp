/** @file
 * @ingroup tests
 * @brief Общая настройка тестов окна.
 */
#pragma once

#include "window/inc/appearance.hpp"

#include <QApplication>
#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

/** @brief Возвращает путь к подписанному демонстрационному APK в локальном каталоге проекта. */
inline QString demoApkPath()
{
    return QDir::cleanPath(QCoreApplication::applicationDirPath()+"/../../private/fixture/demo.apk");
}

/** @brief Выделяет каталог снимков проверок отдельно от текущей сборки и справочника. */
inline QString testViewPath(const QString &name)
{
    QDir views(qEnvironmentVariable("APKLAB_TEST_VIEWS_DIR",QCoreApplication::applicationDirPath()+"/../../private/views"));
    if (!views.mkpath(".")) return {};
    return views.filePath(name);
}

/** @brief Изолирует настройки и историю в каталоге, который должен существовать до закрытия тестового окна. */
inline void initWindowTest(const QTemporaryDir &tmp)
{
    QVERIFY(tmp.isValid());
    QVERIFY(qputenv("APKLAB_DATA",tmp.path().toUtf8()));
    UiLab::applyTheme(*qApp);
    qApp->setApplicationVersion("1.2.1");
}
