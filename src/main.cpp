#include "window.h"
#include "appearance.h"
#include "updateprocess.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QTimer>
#include <QLockFile>
#include <QTextStream>

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setApplicationName("DroidPulse");
    app.setOrganizationName("DroidPulse");
    app.setApplicationVersion(APKLAB_VERSION);
    const auto args = app.arguments();
    if (args.value(1) == "--apply-update") return Updates::apply(args);
    const bool restarting = args.value(1) == "--finish-update";
    UiLab::applyTheme(app);
    app.setWindowIcon(UiLab::brand());
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"init-avd","Подготовить профиль AVD без запуска эмулятора."});
    parser.addOption({"snapshot","Сохранить вид окна и завершить работу.","png"});
    parser.addPositionalArgument("apk","Путь к APK","[apk]");
    parser.process(restarting ? args.mid(0, 1) : args);
    const auto root=Lab::dataRoot();
    if (!QDir().mkpath(root)) {
        if (restarting) return 2;
        QMessageBox::critical(nullptr,"DroidPulse","Не удалось создать каталог данных "+root);
        return 2;
    }
    if (parser.isSet("init-avd")) {
        const auto err=Lab::Config::read().createProfile();
        if (!err.isEmpty()) QTextStream(stderr)<<err<<Qt::endl;
        return err.isEmpty()?0:3;
    }
    QLockFile lock(root+"/apklab.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) {
        if (restarting) return 4;
        QMessageBox::warning(nullptr,"DroidPulse","Каталог данных уже занят или недоступен.\n"+root);
        return 4;
    }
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
