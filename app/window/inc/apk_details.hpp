/** @file
 * @ingroup window
 * @brief Просмотр сведений о выбранном APK.
 */

#pragma once

#include <QDialog>
#include <QFuture>
#include <QVariantMap>
#include <memory>

namespace Ui { class ApkDetails; }

/**
 * @ingroup window
 * @brief Диалог с метаданными, разрешениями, компонентами и нативными библиотеками APK.
 */
class ApkDetails final : public QDialog {
    Q_OBJECT
public:
    /**
     * Заполняет форму по готовым результатам анализа.
     * @param path Путь к файлу APK для отображения.
     * @param apk Метаданные и списки, полученные при анализе.
     * @param parent Родительское окно Qt.
     * @param fingerprint Вычисление SHA-256 именно для этого открытия файла. Может ещё выполняться.
     */
    ApkDetails(const QString &path,const QVariantMap &apk,QWidget *parent=nullptr,
               const QFuture<QVariantMap> &fingerprint={});
    ~ApkDetails() override;
protected:
    /** Повторно форматирует сведения без повторного анализа APK. */
    void changeEvent(QEvent *event) override;
private:
    void render();
    void renderSummary();
    std::unique_ptr<Ui::ApkDetails> form;
    const QString currentPath;
    const QVariantMap apk;
    QString sha256;
    bool pending=false;
};
