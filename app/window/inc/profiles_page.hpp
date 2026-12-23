/** @file
 * @ingroup window
 * @brief Автономное редактирование профилей запуска DroidPulse.
 */
#pragma once

#include "profiles/inc/profile.hpp"

#include <QHash>
#include <QSet>
#include <QWidget>
#include <memory>

class QCheckBox;
namespace Lab { class ProfileManager; }
namespace Ui { class ProfilesPage; }

/** @ingroup window
 * @brief Редактор устройств, служб и начальных параметров диагностики.
 *
 * Смена записи в дереве не влияет на Android. У каждого несохранённого профиля
 * свой черновик. Для смены адресата запуска требуется явное подтверждение.
 */
class ProfilesPage final : public QWidget {
    Q_OBJECT
public:
    /** @brief Менеджер живёт дольше страницы и остаётся единственным владельцем сохранённых данных. */
    explicit ProfilesPage(Lab::ProfileManager &manager, QWidget *parent=nullptr);
    /** @brief Освобождает обёртку формы Qt Designer. */
    ~ProfilesPage() override;
    /** @brief Блокирует выбор для запуска без запрета на редактирование. */
    void setLocked(bool locked);
    /** @brief Обновляет состояние выбранного образа после закрытия менеджера образов. */
    void refreshImageStatus();
    /** @brief Создаёт отдельный черновик с условиями текущего устройства. */
    void editDraft(const Lab::Profile &profile);
    /** @brief Открывает профиль по устойчивому ключу, сохраняя остальные черновики. */
    void selectProfile(const QString &uuid);
    /** @brief Есть ли несохранённые изменения хотя бы в одном профиле. */
    bool dirty() const;
    /** @brief Проверяет согласие пользователя закрыть окно с несохранёнными черновиками. */
    bool confirmDiscard();

signals:
    /** @brief Запрашивает выбор сохранённого профиля для запуска. */
    void activationRequested(const QString &uuid);
    /** @brief Передаёт результат операции в строку состояния. */
    void message(const QString &text, bool error=false);

protected:
    /** @brief Переводит существующую форму без потери черновика и текущей вкладки. */
    void changeEvent(QEvent *event) override;
    /** @brief Возвращает незавершённый ввод после показа вкладки устройства. */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /** @brief Синхронизирует дерево с хранилищем, сохраняя временные записи. */
    void rebuild(const QString &preferred = {});
    /** @brief Обновляет список AVD из профилей и локальных файлов. */
    void reloadDevices();
    /** @brief Загружает выбранный профиль в редактор. */
    void showProfile(const QString &key);
    /** @brief Возвращает текущий черновик или сохранённый профиль. */
    Lab::Profile selected() const;
    /** @brief Добавляет копию с новым ключом, при необходимости на отдельном устройстве. */
    void create(Lab::Profile profile, bool independent);
    /** @brief Формирует свободное имя, не создавая файлов AVD. */
    QString freeAvd(const Lab::Profile &profile) const;
    /** @brief Подставляет отдельный AVD при смене образа. */
    void imageChanged();
    /** @brief Подставляет размер выбранного AVD только для нового профиля до ручной правки. */
    void suggestScreenSize();
    /** @brief Загружает обе стороны экрана без промежуточного изменения черновика. */
    void setScreenSize(QSize size, bool manual = false);
    /** @brief Восстанавливает неполные размеры после автоматической коррекции QSpinBox. */
    void restoreScreenInput();
    /** @brief Синхронизирует ориентацию списка и видимость полей ручного ввода. */
    void showResolution(QSize size, bool manual);
    /** @brief Считывает состояния переключателей и сохраняет локальный черновик. */
    void changed();
    /** @brief Отображает состояние записи и доступность команд. */
    void refresh();
    /** @brief Обновляет локализованные подписи списков. */
    void translateOptions();
    /** @brief Добавляет строку стороннего пакета и переключатель его состояния. */
    void addPackage(const QString &name, const QVariant &value);
    /** @brief Сохраняет текущую запись через менеджер. */
    void save();
    /** @brief Удаляет запись с подтверждением. Виртуальный телефон остаётся на диске. */
    void remove();
    /** @brief Возвращает запись к последней сохранённой версии. */
    void reset();
    /** @brief Показывает результат явной проверки или операции записи. */
    void report(const QString &text, bool error);

    std::unique_ptr<Ui::ProfilesPage> ui; /**< Обёртка статической формы. */
    Lab::ProfileManager &manager; /**< Хранилище и проверка профилей. */
    QHash<QString,Lab::Profile> drafts; /**< Изменённые и новые записи по локальным ключам. */
    QSet<QString> followScreen; /**< Новые профили без явного выбора разрешения экрана. */
    QSet<QString> manualScreen; /**< Ручной ввод в открытом профиле и черновиках, даже при совпадении с пресетом. */
    QHash<QString,QHash<QString,QString>> avdChoices; /**< Имена AVD по ключу черновика и ID пакета SDK. */
    QHash<QString,QString> packageInputs; /**< Незавершённый ввод имени пакета для каждой записи. */
    /** @brief Переключатель связан с неизменяемым ключом, а не с переводом или номером строки. */
    struct Switch {
        QString key; /**< Ключ сети или имя системного пакета. */
        QCheckBox *box; /**< Отмеченная служба будет включена, снятая — отключена. */
    };
    QList<Switch> switches; /**< Управление сетью и службами. */
    QString current; /**< Выбранная запись дерева. */
    bool locked=false; /**< Сейчас нельзя выбирать устройство для запуска. */
    bool filling=false; /**< Программное заполнение не считается редактированием. */
};
