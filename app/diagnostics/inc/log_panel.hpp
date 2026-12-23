/** @file
 * @ingroup diagnostics
 * @brief Панель журнала для текущего и сохранённого сеансов.
 */

#pragma once

#include <QVariant>
#include <QWidget>
#include <memory>

class DiagnosticsStream;

/**
 * @ingroup diagnostics
 * @brief Собирает журнал, показывает отфильтрованные записи и выдаёт полные данные для истории.
 */
class LogPanel final : public QWidget {
    Q_OBJECT
public:
    /**
     * Создаёт автономную панель. Для живого журнала подключите bindStream().
     * @param parent Родитель Qt. Панель можно перемещать между страницей и отдельным окном.
     */
    explicit LogPanel(QWidget *parent = nullptr);

    /** Освобождает модель и таймер. Для выдачи остатка журнала заранее вызовите flush(). */
    ~LogPanel() override;

    /**
     * @brief Подключает подготовленные пакеты диагностики к модели в главном потоке.
     * @param stream Фасад работающего потока или nullptr для автономного разбора строк.
     * Вызовите перед reset(). Завершает выдачу накопленных строк предыдущего источника.
     */
    void bindStream(DiagnosticsStream *stream);

    /**
     * Вызывает flush() для прошлых записей, очищает таблицу, снимает паузу и сбрасывает фильтры.
     * @param packageName Имя пакета для распознавания записей нового сеанса.
     */
    void reset(const QString &packageName);
    /** @brief Задаёт начальную маску уровней просмотра. Сбор и запись не ограничиваются. */
    void setInitialLogLevels(int mask);

    /** Обновляет PID при автономном разборе. В живом журнале это делает DiagnosticsStream. */
    void setPids(const QStringList &pids);
    /** Разбирает строки logcat автономно. При подключённом потоке сырые строки не принимаются. */
    void appendLine(const QString &raw);

    /**
     * Добавляет событие DroidPulse в общий поток журнала.
     * @param text Текст действия или уведомления.
     * @param error Указывает, что действие завершилось ошибкой.
     */
    void addEvent(const QString &text, bool error = false);

    /**
     * После reset() показывает до 20 000 последних строк и отключает паузу.
     * Загруженные записи не вызывают recordsReady() и issueFound().
     * @param logs Записи в формате Diagnostics::LogEntry::toMap().
     */
    void loadHistory(const QVariantList &logs);

    /** Немедленно выдаёт накопленные записи и оповещения. При пустом буфере сигналов нет. */
    void flush();

protected:
    /** Обновляет тему и перевод панели без остановки сбора и сброса фильтров. */
    void changeEvent(QEvent *event) override;

signals:
    /**
     * Передаёт новую порцию для сохранения даже при паузе показа.
     * @param logs Все строки порции в порядке приёма до фильтрации и группировки.
     */
    void recordsReady(QVariantList logs);

    /**
     * После recordsReady() сообщает о проблеме приложения, прошедшей проверку на повтор.
     * @param summary Краткое описание для строки состояния.
     */
    void issueFound(QString summary);

private:
    /**
     * @ingroup diagnostics
     * @brief Закрытая реализация панели с анализатором, моделью, фильтром и таймером.
     */
    struct Impl;

    /** Панель единолично владеет реализацией. */
    std::unique_ptr<Impl> d;
};
