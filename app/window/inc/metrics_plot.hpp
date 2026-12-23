/** @file
 * @ingroup window
 * @brief График последних измерений CPU и памяти приложения.
 */

#pragma once

#include <QVariantList>
#include <QWidget>

namespace UiLab {
/**
 * @ingroup window
 * @brief График с отдельными шкалами загрузки CPU и объёма памяти PSS.
 */
class Plot final : public QWidget {
public:
    /** Задаёт минимальный размер и разрешает растяжение графика в макете. */
    explicit Plot(QWidget *parent=nullptr);

    /**
     * Заменяет данные графика и запрашивает перерисовку.
     * @param samples Измерения в хронологическом порядке. Копируются до 60 последних точек.
     */
    void updateData(const QVariantList &samples);
protected:
    /** Рисует линии по порядку измерений с разрывами для пропусков и отрицательных значений. */
    void paintEvent(QPaintEvent *) override;
private:
    /** Последние измерения с полями cpu в процентах и ram в МиБ. */
    QVariantList data;
};
}
