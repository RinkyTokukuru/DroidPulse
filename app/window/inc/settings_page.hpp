/** @file
 * @ingroup window
 * @brief Язык и тема интерфейса, пути и доступность компонентов Android.
 */
#pragma once

#include "android/inc/platform.hpp"

#include <QWidget>
#include <memory>

namespace Ui { class Settings; }

/** @ingroup window
 * @brief Настраивает пути к SDK и AVD. Образ для установки задаёт выбранный профиль.
 */
class SettingsPage final : public QWidget {
    Q_OBJECT
public:
    /** @brief Загружает сохранённые пути и проверяет комплектность SDK для выбранного профиля. */
    explicit SettingsPage(const Lab::Config &initial,QWidget *parent=nullptr);
    /** Освобождает обёртку формы Qt. */
    ~SettingsPage() override;
    /** Заменяет введённые пути после их успешного сохранения. */
    void setConfig(const Lab::Config &next);
    /** Актуализирует образ и API без перезаписи несохранённых путей. */
    void setLaunchTarget(const Lab::Config &target);
    /** Сверяет доступность компонентов, сохраняя введённые пути. */
    void refresh();
    /** Блокирует изменение путей и установку на время сеанса. */
    void setLocked(bool locked);
    /** Есть несохранённые пути, которые были бы утрачены при перезапуске. */
    bool dirty() const;

signals:
    /** Запрашивает применение путей к SDK и AVD. */
    void configChanged(const Lab::Config &next);
    /** Запрашивает подготовку недостающих компонентов Android. */
    void setupRequested();
    /** Открывает каталог системных образов Android. */
    void imagesRequested();
    /** Запрашивает проверку аппаратного ускорения эмулятора. */
    void checkRequested();
    /** Сообщает о результате операции в строке состояния. */
    void message(const QString &text,bool error=false);

protected:
    /** Переводит открытую форму, не перезаписывая несохранённые пути. */
    void changeEvent(QEvent *event) override;

private:
    /** Проверяет абсолютные пути перед передачей главному окну. */
    void apply();
    /** Пересчитывает доступность действий при вводе путей и блокировке. */
    void updateActions();
    std::unique_ptr<Ui::Settings> ui; /**< Обёртка формы Qt. */
    Lab::Config cfg; /**< Выбранный профиль с принятыми путями к SDK и AVD. */
    bool locked=false; /**< Блокировка операций во время работы с Android. */
};
