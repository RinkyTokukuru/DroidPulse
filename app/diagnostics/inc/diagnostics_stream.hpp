/** @file
 * @ingroup diagnostics
 * @brief Асинхронный сбор метрик и подготовка журнала текущего сеанса.
 */
#pragma once

#include "diagnostics/inc/analyzer.hpp"

#include <QObject>
#include <memory>
#include <optional>

class QThread;

/**
 * @brief Передаёт окну подготовленные в DiagnosticsThread порции журнала.
 * @ingroup diagnostics
 *
 * Все вызовы и сигналы фасада выполняются в потоке интерфейса. Работник использует
 * отдельный клиент ADB. При смене устройства фасад синхронно отдаёт остаток
 * предыдущего сеанса до начала следующего.
 */
class DiagnosticsStream final : public QObject
{
    Q_OBJECT
public:
    /** @brief Создаёт поток диагностики и очередь готовых результатов. */
    explicit DiagnosticsStream(QObject *parent = nullptr);
    /** @brief Останавливает поток. Для сохранения последних записей заранее вызовите endMonitor(). */
    ~DiagnosticsStream() override;

    /** @brief Запоминает путь к ADB, завершив наблюдение при смене SDK. */
    void configure(const QString &adbPath);
    /** @brief Привязывает наблюдение к устройству и конкретной загрузке эмулятора. */
    void selectDevice(const QString &serial, std::optional<QString> launchToken = std::nullopt);
    /** @brief Начинает наблюдение за пакетом. Повторный запуск того же пакета пропускается. */
    void beginMonitor(const QString &packageName);
    /** @brief Останавливает Logcat и выдаёт накопленные записи и метрики до возврата в окно. */
    void endMonitor();
    /** @brief Запрашивает повторный замер после изменения состояния наблюдаемого приложения. */
    void refresh(const QString &packageName);
    /** @brief Ставит действие пользователя или программы в общую очередь со строками Android. */
    void addEvent(const QString &text, bool error = false);
    /**
     * @brief Дожидается выдачи уже принятых данных из DiagnosticsThread без остановки наблюдения.
     *
     * Сигналы доставляются в потоке окна до возврата из вызова. Повторный вызов из обработчика
     * batchReady() продолжает выдачу оставшихся результатов в исходном порядке.
     */
    void flush();

signals:
    /**
     * @brief Сообщает результат первой попытки запуска Logcat для текущего сеанса.
     *
     * Для эмулятора успех требует подтверждения `boot_id` в первой строке ответа.
     * Для физического устройства достаточно запуска процесса `adb logcat`.
     * Перед отказом приходит message(). При смене загрузки приходит launchChanged().
     * Отмена и повторное подключение в том же сеансе не вызывают monitorStarted().
     */
    void monitorStarted(bool success);
    /** @brief На выбранном порту обнаружена другая загрузка. Сбор уже остановлен. */
    void launchChanged();
    /** @brief Передаёт одно и то же множество записей для модели окна и записи в историю. */
    void batchReady(Diagnostics::Analyzer::Batch batch, QVariantList records);
    /** @brief Передаёт исходные строки Logcat одной порцией для наблюдателей контроллера. */
    void rawLines(QStringList lines);
    /** @brief Передаёт диагностику подключения к устройству. */
    void message(QString text, bool error);
    /** @brief Передаёт измерения или уточнение списка PID пакета. */
    void metrics(QVariantMap data);

private:
    /** @brief Владелец клиента ADB, монитора, анализатора и таймера в DiagnosticsThread. */
    struct Worker;
    /** @brief Объединяет уведомления о готовых результатах и сохраняет порядок выдачи. */
    struct Mailbox;
    /** @brief Запрашивает у работника остаток данных, при необходимости останавливая сбор. */
    void synchronize(bool stop);

    std::unique_ptr<Mailbox> m_mailbox; /**< Общая очередь с единственным получателем в окне. */
    QThread *const m_thread; /**< Существует до уничтожения фасада. */
    Worker *const m_worker; /**< Удаляется в своём потоке при его завершении. */
    QString m_adbPath; /**< Путь к ADB для следующего запуска. */
    QString m_serial; /**< Серийный номер выбранного устройства. */
    std::optional<QString> m_launchToken; /**< Ожидаемый boot_id эмулятора из списка устройств. */
    QString m_package; /**< Активный пакет или пустая строка после завершения. */
    quint64 m_attempt = 0; /**< Защищает запуск APK от подтверждения отменённого сеанса. */
};
