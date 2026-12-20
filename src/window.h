#pragma once
#include "platform.h"
#include <QMainWindow>
#include <QElapsedTimer>
#include <QHash>
class AndroidController;
class SessionStore;
class UpdatesPanel;
class LogPanel;
class QStackedWidget;
class QLineEdit;
class QTableWidget;
class QLabel;
class QComboBox;
class QPushButton;
class QToolButton;
class QVBoxLayout;
class QDialog;
namespace UiLab { class Plot; }

class LabWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit LabWindow(QWidget *parent=nullptr);
    ~LabWindow() override;
    void openApk(const QString &path);
    void showPage(int index);
    void firstLaunch();
    void checkForUpdates();
protected:
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    void closeEvent(QCloseEvent *) override;
private:
    QWidget *buildOverview();
    QWidget *buildList(bool history);
    QWidget *buildSettings();
    void buildShell();
    void bind();
    void notify(const QString &text,bool error=false);
    void refreshControls();
    void refreshSettings();
    void applyConfig(const Lab::Config &next);
    void showAnalysis(const QVariantMap &info);
    void showDetails();
    void selectDevice(const QString &serial);
    void installAndRun();
    void beginSession();
    void endSession();
    void mark(bool prompt);
    void updateMetrics(QVariantMap data);
    void exportReport(const QString &id);
    void review(const QString &id,const QVariantList &logs,const QVariantList &samples,const QVariantList &marks);
    void fillTable(bool history,const QVariantList &items);
    void pickFile();
    void startAndroid(bool cold=false);
    bool prepareSdk();
    void showRecent(const QVariantList &items);
    void toggleLog();
    void clearOverview();
    Lab::Config cfg=Lab::Config::read();
    AndroidController *android;
    SessionStore *store;
    UpdatesPanel *updates;
    LogPanel *log;
    QStackedWidget *pages,*fileView;
    QVBoxLayout *recents,*logLayout;
    QDialog *journalDialog;
    QWidget *monitor,*illustration;
    QPushButton *journalBtn,*setupBtn,*reloadBtn,*dismissBtn,*modeShortcut;
    QLabel *deviceName,*hardware,*helpText,*modeHelp;
    bool booting=false;
    QComboBox *devices,*modePicker;
    QTableWidget *library,*sessions;
    QLineEdit *sdkPath,*avdPath,*profile;
    QPushButton *runBtn,*endBtn,*restartBtn,*stopBtn,*markBtn,*rotateBtn,*captureBtn,*exportBtn,*emuBtn;
    QToolButton *moreBtn;
    QLabel *deviceLabel,*status,*sessionState,*apkName,*packageLabel,*fileIcon,*fileSummary,*compat,*envSummary,*timerLabel;
    QLabel *cpu,*ram,*activity,*pids,*peak;
    UiLab::Plot *plot;
    QString currentPath,serial,selectedAvd,session,pendingInstall,reviewId,deviceAbi;
    int deviceApi=0;
    QVariantMap apk,latest;
    QVariantList samples;
    double maxRam=-1;
    QElapsedTimer elapsed;
    QHash<QString,QVariantMap> pendingShots;
};
