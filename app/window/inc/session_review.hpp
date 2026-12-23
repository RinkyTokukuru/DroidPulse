/** @file
 * @ingroup window
 * @brief Просмотр сохранённых условий запуска, журнала, измерений и отметок сеанса.
 */

#pragma once

#include <QDialog>
#include <QPixmap>
#include <QVariantList>
#include <memory>

namespace Ui { class SessionReview; }

/**
 * @ingroup window
 * @brief Диалог истории с контекстом каждой отметки за 30 секунд до неё и 10 секунд после.
 */
class SessionReview final : public QDialog {
    Q_OBJECT
public:
    /**
     * Заполняет диалог и включает автоматическое удаление при закрытии. Создавайте его в куче.
     * @param id Идентификатор сеанса для заголовка и экспорта.
     * @param logs Сохранённые строки для журнала и контекста отметок.
     * @param values Измерения для таблицы и графика.
     * @param marks Отметки с комментариями, метриками и путями к снимкам.
     * @param parent Родительское окно Qt.
     * @param environment Снимок среды при запуске. Для сеансов без снимка вкладка «Среда» скрыта.
     * @param truncated Начало журнала не попало в выборку для контекста отметок.
     */
    SessionReview(const QString &id,const QVariantList &logs,const QVariantList &values,
                  const QVariantList &marks,QWidget *parent,const QVariantMap &environment = {},bool truncated=false);
    ~SessionReview() override;
protected:
    /** Повторно форматирует тот же сеанс с сохранением вкладки и выбранной отметки. */
    void changeEvent(QEvent *event) override;
    /** Двойное нажатие по миниатюре запускает ту же команду, что и кнопка под ней. */
    bool eventFilter(QObject *watched,QEvent *event) override;
signals:
    /** Передаёт главному окну идентификатор открытого сеанса по нажатию кнопки экспорта. */
    void exportRequested(const QString &id);
    /**
     * @brief По кнопке «Повторить условия» запрашивает заполнение редактора без изменения устройства.
     * @param environment Проверенный снимок среды управляемого эмулятора.
     */
    void restoreEnvironmentRequested(QVariantMap environment);
private:
    void showSummary();
    void showContext(int row,bool preservePosition);
    void updatePreviewState();
    std::unique_ptr<Ui::SessionReview> form;
    const QString shortId;
    const QVariantList entries,bookmarks;
    const QVariantMap snapshot;
    const bool contextLimited;
    QPixmap screenshot; ///< Оригинал текущей миниатюры, пустой при недоступном файле.
};
