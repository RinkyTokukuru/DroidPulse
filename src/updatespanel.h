#pragma once
#include "releases.h"
#include <QSettings>
#include <QWidget>
#include <functional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

class UpdatesPanel final : public QWidget {
    Q_OBJECT
public:
    explicit UpdatesPanel(std::function<bool()> canRestart, QWidget *parent = nullptr);
    QPushButton *actionButton() const { return action; }
    void checkOnStartup();
    bool installing() const { return inProgress; }

private:
    void refresh();
    bool saveAddress();
    void check(bool fromAction);
    void checked(const Updates::Release &release);
    void offer(const Updates::Release &release);
    bool install(const Updates::Release &release, const QString &stage);

    std::function<bool()> canRestart;
    QSettings settings;
    Updates::Releases releases;
    QPushButton *action, *save, *probe;
    QLineEdit *address;
    QCheckBox *automatic;
    QLabel *status;
    QString repo, available;
    bool checking = false, requested = false, inProgress = false;
};
