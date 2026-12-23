/** @file
 * @ingroup updates
 * @brief Состояние загрузки и подготовки обновления DroidPulse.
 */
#pragma once

#include <QDialog>
#include <memory>

namespace Ui { class InstallDialog; }

/**
 * @ingroup updates
 * @brief Показывает ход загрузки. После отмены ждёт завершения фоновой операции.
 */
class InstallDialog final : public QDialog {
    Q_OBJECT
public:
    /** Открывает форму в состоянии загрузки архива. */
    explicit InstallDialog(QWidget *parent=nullptr);
    /** Освобождает обёртку формы Qt. */
    ~InstallDialog() override;
    /** Обновляет долю загруженных байтов, пока выполняется загрузка. */
    void setProgress(qint64 done,qint64 total);
    /** Переключает индикатор на проверку архива, если отмена ещё не запрошена. */
    bool beginPreparation();
    /** Показывает, что пользователь отменил загрузку и не ждёт сообщения об ошибке. */
    bool cancelling() const { return stage==Stage::Cancelling; }
    /** Закрытие окна и Escape действуют так же, как кнопка отмены. */
    void reject() override;

signals:
    /** Запрашивает прерывание загрузки однократно, до начала подготовки перезапуска. */
    void cancelRequested();

protected:
    /** Переводит текущий этап без сброса прогресса. */
    void changeEvent(QEvent *event) override;

private:
    enum class Stage { Downloading, Cancelling, Preparing };
    /** Обновляет подпись и доступность отмены в соответствии с текущим этапом. */
    void updateStage();
    std::unique_ptr<Ui::InstallDialog> ui; /**< Обёртка формы Qt. */
    Stage stage=Stage::Downloading; /**< Текущий этап обновления. */
};
