/** @file
 * @ingroup window
 * @brief Просмотр и экспорт истории сеансов.
 */
#pragma once

#include <QVariantList>
#include <QWidget>
#include <memory>

namespace Ui { class HistoryPage; }

/** @ingroup window
 * @brief Показывает сохранённые сеансы, различая текущую и прерванные записи.
 */
class HistoryPage final : public QWidget {
    Q_OBJECT
public:
    /** Создаёт таблицу и подключает команды просмотра и экспорта. */
    explicit HistoryPage(QWidget *parent=nullptr);
    /** Освобождает обёртку формы Qt. */
    ~HistoryPage() override;
    /** Обновляет список, сохраняя выбор по идентификатору сеанса. */
    void setItems(const QVariantList &items,const QString &activeSession={});

signals:
    /** Пользователь запросил просмотр выбранного сеанса. */
    void reviewRequested(const QString &id);
    /** Пользователь запросил экспорт отчёта для выбранного сеанса. */
    void exportRequested(const QString &id);

protected:
    /** Переводит заголовки и значения времени, сохраняя выделение. */
    void changeEvent(QEvent *event) override;

private:
    /** Передаёт выбранный сеанс для просмотра. */
    void reviewSelected();
    /** Форматирует длительность завершённого сеанса или состояние записи. */
    QString duration(const QVariantMap &row) const;
    std::unique_ptr<Ui::HistoryPage> ui; /**< Обёртка формы Qt. */
    QString activeId; /**< Идентификатор текущей записи при последнем обновлении. */
};
