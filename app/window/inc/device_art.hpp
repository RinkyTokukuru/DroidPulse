/** @file
 * @ingroup window
 * @brief Иллюстрация для страницы запуска без выбранного APK.
 */

#pragma once

#include <QWidget>

namespace UiLab {
/**
 * @ingroup window
 * @brief Масштабируемая иллюстрация телефона и пакета приложения.
 */
class DeviceArt final : public QWidget {
public:
    /** Задаёт минимальные размеры и разрешает растяжение в макете. */
    explicit DeviceArt(QWidget *parent=nullptr);
protected:
    /** Центрирует рисунок и вписывает его в виджет с сохранением пропорций. */
    void paintEvent(QPaintEvent *) override;
};
}
