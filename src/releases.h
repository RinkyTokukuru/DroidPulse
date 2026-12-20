#pragma once

#include <QObject>
#include <QUrl>
#include <atomic>
#include <functional>

class QThread;
class QNetworkAccessManager;

namespace Updates {
struct Release {
    QString version;
    QUrl page;
    QUrl download;
    QByteArray sha256;
    qint64 size = 0;
};

class Releases final : public QObject {
    Q_OBJECT
public:
    explicit Releases(QObject *parent = nullptr);
    ~Releases() override;

    static QString normalize(const QString &input);
    void check(const QString &repo, const QString &currentVersion);
    void download(const Release &release, const QString &path);
    void cancel();

signals:
    void checked(Updates::Release release);
    void failed(QString error);
    void progress(qint64 done, qint64 total);
    void downloaded();

private:
    friend class ReleasesTest;
    void run(bool checking, std::function<Release(QNetworkAccessManager &)> task);
    std::function<QNetworkAccessManager *()> makeNetwork;
    QThread *job = nullptr;
    std::atomic_bool canceled{false};
    Release offered;
};
} // namespace Updates

Q_DECLARE_METATYPE(Updates::Release)
