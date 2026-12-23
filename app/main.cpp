/** @file
 * @ingroup window
 * @brief Запуск DroidPulse, выбор папки данных и обработка служебных аргументов.
 */
#include "android/inc/platform.hpp"
#include "core/inc/localization.hpp"
#include "core/inc/paths.hpp"
#include "profiles/inc/profile_manager.hpp"
#include "window/inc/window.hpp"
#include "window/inc/appearance.hpp"
#include "updates/inc/updateprocess.hpp"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QMessageBox>
#include <QTimer>
#include <QLockFile>
#include <QTextStream>

namespace {
// Стандартные элементы Qt могут запрашивать подсказку даже без заданного текста.
class ToolTipFilter final : public QObject {
    bool eventFilter(QObject *, QEvent *event) override {
        return event->type() == QEvent::ToolTip;
    }
};
}

/** @brief Выбирает режим запуска и запускает цикл событий Qt для основного окна.
 * @return Код завершения приложения или результат выполнения служебной команды.
 */
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    ToolTipFilter toolTipFilter;
    app.installEventFilter(&toolTipFilter);
    app.setApplicationName("DroidPulse");
    app.setOrganizationName("DroidPulse");
    app.setApplicationVersion(APKLAB_VERSION);
    Lab::installTranslations(app);
    const auto args = app.arguments();
    if (args.value(1) == "--apply-update") return Updates::apply(args);
    const bool restarting = args.value(1) == "--finish-update";
    UiLab::applyTheme(app);
    app.setWindowIcon(UiLab::brand());
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"init-avd",QCoreApplication::translate("Main","Подготовить AVD профиля по умолчанию без запуска эмулятора.")});
    parser.addOption({"snapshot",QCoreApplication::translate("Main","Сохранить вид окна и завершить работу."),"png"});
    parser.addPositionalArgument("apk",QCoreApplication::translate("Main","Путь к APK"),"[apk]");
    parser.process(restarting ? args.mid(0, 1) : args);
    const auto root=Lab::dataRoot();
    if (!QDir().mkpath(root)) {
        if (restarting) return 2;
        const auto error=QCoreApplication::translate("Main","Не удалось создать каталог данных %1").arg(root);
        if (parser.isSet("init-avd")) QTextStream(stderr)<<error<<Qt::endl;
        else QMessageBox::critical(nullptr,"DroidPulse",error);
        return 2;
    }
    if (parser.isSet("init-avd")) {
        QString err;
        const auto config=Lab::Config::read(&err);
        if (err.isEmpty()) err=Lab::ProfileManager(config).prepareDefaultAvd();
        if (!err.isEmpty()) QTextStream(stderr)<<err<<Qt::endl;
        return err.isEmpty()?0:3;
    }
    QLockFile lock(root+"/apklab.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) {
        if (restarting) return 4;
        QMessageBox::warning(nullptr,"DroidPulse",QCoreApplication::translate("Main","Каталог данных уже занят или недоступен.\n%1").arg(root));
        return 4;
    }
    if (!Lab::initializeLanguagePreference())
        qWarning() << "Unable to initialize the profile language";
    LabWindow window;
    if (restarting && !Updates::finish(args)) return 6;
    window.show();
    if (!parser.isSet("snapshot")) window.checkForUpdates();
    if (!parser.positionalArguments().isEmpty())
        window.openApk(QFileInfo(parser.positionalArguments().first()).absoluteFilePath());
    else if (!parser.isSet("snapshot")) QTimer::singleShot(100,&window,&LabWindow::firstLaunch);
    if (parser.isSet("snapshot")) {
        QTimer::singleShot(2500,&window,[&]{
            bool ok=window.grab().save(parser.value("snapshot"),"PNG");
            window.close();
            app.exit(ok?0:5);
        });
    }
    return app.exec();
}
