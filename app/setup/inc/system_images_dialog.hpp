/** @file
 * @ingroup setup
 * @brief Просмотр и управление системными образами Android.
 */
#pragma once

#include "setup/inc/system_image_manager.hpp"

#include <QDialog>
#include <QHash>
#include <memory>

namespace Ui { class SystemImagesDialog; }

/** @ingroup setup
 * @brief Показывает каталог образов Android и состояние каждого пакета в SDK.
 */
class SystemImagesDialog final : public QDialog {
    Q_OBJECT
public:
    /** Строит список офлайн, без изменения настроек SDK или профиля. */
    explicit SystemImagesDialog(const Lab::Config &config, QWidget *parent = nullptr);
    /** Освобождает обёртку формы Qt Designer. */
    ~SystemImagesDialog() override;

protected:
    /** Сохраняет выбор пакета при смене языка. */
    void changeEvent(QEvent *event) override;

private:
    /** Перечитывает состояние всех образов в текущем SDK. */
    void refresh();
    /** Применяет фильтр и сортировку без повторного обхода каталогов SDK. */
    void filter();
    /** Выводит подробности и доступные команды для выбранного образа. */
    void details();
    /** Возвращает копию параметров с ID выбранной строки или пустым ID без выделения. */
    Lab::Config selected() const;
    /** Запрашивает согласие с лицензией перед установкой или обновлением. */
    void install();
    /** Уточняет удаление и повторяет проверку зависимостей. */
    void remove();

    std::unique_ptr<Ui::SystemImagesDialog> ui; /**< Форма каталога образов. */
    const Lab::Config base; /**< Пути и параметры на момент открытия, без записи в настройки. */
    QHash<QString, Lab::ImageStatus> states; /**< Состояние пакетов на момент обновления списка. */
    QString selectedId; /**< Восстанавливает выбор, когда фильтр снова показывает пакет. */
};
