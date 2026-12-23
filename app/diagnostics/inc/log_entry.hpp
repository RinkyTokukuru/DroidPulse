/** @file
 * @ingroup diagnostics
 * @brief Запись журнала, её уровень и формат хранения в истории.
 */

#pragma once

#include <QString>
#include <QVariantMap>

/**
 * @ingroup diagnostics
 * @brief Разбор, отбор и отображение записей logcat и действий DroidPulse.
 */
namespace Diagnostics {

/**
 * @ingroup diagnostics
 * @brief Сопоставляет уровень logcat с порядком в фильтре и палитре.
 * @param level Буква уровня из строки журнала.
 * @return Индекс в последовательности V, D, I, W, E, F или ноль для неизвестного уровня.
 */
int severity(const QString &level);

/**
 * @ingroup diagnostics
 * @brief Распознаёт сообщение Android о пропуске кадров.
 * @param tag Тег источника сообщения.
 * @param text Текст без заголовка logcat.
 * @return Число пропущенных кадров или ноль, если сообщение не распознано.
 */
int skippedFrames(const QString &tag, const QString &text);

/**
 * @ingroup diagnostics
 * @brief Одна строка Android или событие DroidPulse с признаками для фильтрации.
 */
struct LogEntry {
    /** Время приёма в миллисекундах от начала эпохи Unix на компьютере. */
    qint64 ts{};
    QString time,  /**< Время для отображения в таблице. */
            level, /**< Уровень записи Logcat. */
            pid,   /**< Идентификатор процесса. */
            tag,   /**< Тег источника. */
            text,  /**< Текст сообщения без заголовка. */
            issue; /**< Краткое описание распознанной проблемы. */
    bool app{},    /**< Запись принадлежит выбранному приложению. */
         event{}; /**< Действие самого DroidPulse. */
    /** Длина серии на первой строке. Ноль обозначает продолжение серии. */
    int count{1};
    /** Число пропущенных кадров для подсказки о задержке интерфейса. */
    int skipped{};
    /** Код встроенной диагностики, не зависящий от языка интерфейса. */
    QString issueId;

    /** @return true для уровней E и F или при наличии описания проблемы. */
    bool error() const;
    /** @return Название источника для панели подробностей. */
    QString origin() const;
    /** @return Подсказка о пропущенных кадрах либо описание проблемы, возможно пустое. */
    QString adviceTitle() const;

    /**
     * Сравнивает источник, PID, уровень, тег и текст для группировки соседних строк.
     * @param other Следующая запись для сравнения.
     * @return true, если записи можно объединить независимо от времени.
     */
    bool same(const LogEntry &other) const;

    /** @return Строка со временем, уровнем, PID, тегом и текстом для копирования. */
    QString line() const;
    /** @return Поля для истории без счётчика повторов и числа пропущенных кадров. */
    QVariantMap toMap() const;

    /**
     * Восстанавливает запись и повторно вычисляет число пропущенных кадров.
     * @param record Поля записи из истории.
     * @return Запись со временем из ts, если поле time пусто.
     */
    static LogEntry fromMap(const QVariantMap &record);
};

} // namespace Diagnostics
