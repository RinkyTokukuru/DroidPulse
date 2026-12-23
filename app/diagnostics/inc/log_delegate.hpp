/** @file
 * @ingroup diagnostics
 * @brief Отрисовка уровней сообщений журнала.
 */

#pragma once

#include <QStyledItemDelegate>

namespace Diagnostics {

/**
 * @ingroup diagnostics
 * @brief Рисует цветную метку уровня в столбце типа сообщения.
 */
class LogDelegate final : public QStyledItemDelegate {
public:
    /** Наследует конструкторы делегата Qt. В панели родителем служит таблица. */
    using QStyledItemDelegate::QStyledItemDelegate;
    /** Рисует штатный фон ячейки и поверх него метку уровня logcat. */
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

} // namespace Diagnostics
