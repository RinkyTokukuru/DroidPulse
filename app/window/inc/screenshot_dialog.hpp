/** @file
 * @ingroup window
 * @brief Просмотр снимка экрана из отметки сеанса в исходном размере.
 */
#pragma once

#include <QDialog>
#include <memory>

namespace Ui { class ScreenshotDialog; }
class QPixmap;

/** @ingroup window
 * @brief Немодальный просмотр снимка с прокруткой. При закрытии диалог удаляется.
 */
class ScreenshotDialog final : public QDialog {
    Q_OBJECT
public:
    /** @brief Показывает исходное изображение в окне того же размера, что и родительский диалог. */
    ScreenshotDialog(const QPixmap &screenshot,QWidget *parent);
    ~ScreenshotDialog() override;
protected:
    /** @brief Переводит заголовок без перезагрузки изображения и сброса прокрутки. */
    void changeEvent(QEvent *event) override;
private:
    std::unique_ptr<Ui::ScreenshotDialog> form;
};
