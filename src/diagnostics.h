#pragma once

#include <QVariant>
#include <QWidget>
#include <memory>

class LogPanel final : public QWidget {
    Q_OBJECT
public:
    explicit LogPanel(QWidget *parent = nullptr);
    ~LogPanel() override;

    void reset(const QString &packageName);
    void setPids(const QStringList &pids);
    void appendLine(const QString &raw);
    void addEvent(const QString &text, bool error = false);
    void loadHistory(const QVariantList &logs);
    void flush();

signals:
    void recordsReady(QVariantList logs);
    void issueFound(QString summary);

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
