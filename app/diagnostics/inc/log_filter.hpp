/** @file
 * @ingroup diagnostics
 * @brief Отбор и текстовое представление видимых строк журнала.
 */

#pragma once

#include "core/inc/log_levels.hpp"

#include <QSortFilterProxyModel>

namespace Diagnostics {

class LogModel;

/**
 * @ingroup diagnostics
 * @brief Отбирает записи по вкладке, строке поиска, уровню, PID и признаку группировки.
 */
class LogFilter final : public QSortFilterProxyModel {
public:
    /**
     * @ingroup diagnostics
     * @brief Вкладки в порядке показа.
     */
    enum class Category {
        Application, /**< Записи выбранного пакета. */
        System,      /**< Все строки Android. */
        Errors,      /**< Ошибки и распознанные проблемы. */
        Actions      /**< Действия DroidPulse. */
    };

    /**
     * @ingroup diagnostics
     * @brief Условия, применяемые совместно при обновлении журнала.
     */
    struct Criteria {
        /** Вкладка, определяющая основной набор строк. */
        Category category{Category::Application};
        /** Независимые уровни Logcat. Каждый включённый бит соответствует позиции severity(). */
        int levels{Lab::LogLevels::all};
        /** Ограничивает вкладку ошибок записями выбранного приложения. */
        bool appErrorsOnly{true};
        QString query, /**< Подстрока для поиска без учёта регистра. */
                pid;   /**< Точный PID. Пустое значение снимает фильтр. */
    };

    /**
     * Подключает исходную модель без передачи владения.
     * @param source Модель, которая должна существовать дольше фильтра.
     */
    explicit LogFilter(LogModel &source);

    /** Копирует условия отбора и заново проверяет строки модели. */
    void setCriteria(const Criteria &criteria);

    /**
     * Готовит видимую строку для копирования или экспорта.
     * @param index Действительный индекс в модели фильтра.
     * @return Строка с числом повторов, если серия свёрнута.
     */
    QString render(const QModelIndex &index) const;

protected:
    /** @return true, если исходная строка проходит все условия и не скрыта как повтор. */
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    /** Исходная модель, которой владеет вызывающий код. */
    LogModel &source;
    /** Текущая копия условий отбора. */
    Criteria options;
};

} // namespace Diagnostics
