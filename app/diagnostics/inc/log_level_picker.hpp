/** @file
 * @ingroup diagnostics
 * @brief Выбор произвольного набора уровней Logcat.
 */
#pragma once

#include "core/inc/log_levels.hpp"

#include <QWidget>
#include <array>
#include <memory>

class QCheckBox;
namespace Ui { class LogLevelPicker; }

namespace Diagnostics {
/**
 * @ingroup diagnostics
 * @brief Общий редактор фильтра профиля и текущего просмотра журнала.
 */
class LogLevelPicker final : public QWidget {
    Q_OBJECT
public:
    /** Создаёт шесть независимых флажков, все включены. */
    explicit LogLevelPicker(QWidget *parent = nullptr);
    /** Освобождает обёртку формы Qt. */
    ~LogLevelPicker() override;

    /** Возвращает маску V, D, I, W, E и F от младшего бита к старшему. */
    int levels() const { return selected; }
    /** Применяет маску одной операцией. Для недопустимой маски показывает все уровни. */
    void setLevels(int mask);
    /** Полные названия выбранных уровней для экранного диктора. */
    QStringList checkedNames() const;

signals:
    /** Срабатывает один раз при изменении непустого набора. */
    void levelsChanged(int mask);
    /** Подписи переведены, набор не изменялся. */
    void labelsChanged();

protected:
    /** Переводит существующие элементы, сохраняя маску. */
    void changeEvent(QEvent *event) override;

private:
    std::unique_ptr<Ui::LogLevelPicker> ui; /**< Обёртка формы. */
    std::array<QCheckBox *, 6> boxes{}; /**< Порядок соответствует битам маски. */
    int selected = Lab::LogLevels::all; /**< Текущий набор для просмотра. */
};
} // namespace Diagnostics
