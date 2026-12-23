/** @file
 * @ingroup window
 * @brief Сеть, службы и приложения работающего виртуального телефона.
 */
#pragma once

#include "profiles/inc/profile.hpp"

#include <QWidget>
#include <memory>

class Environment;
namespace Ui { class EnvironmentPage; }

/**
 * @brief Сопоставляет текущий снимок Android с выбранным профилем.
 * @ingroup window
 * Изменения переключателей требуют явного применения. Команды для отдельных пакетов
 * действуют сразу на выбранный эмулятор, пока нет активного сеанса.
 */
class EnvironmentPage final : public QWidget {
    Q_OBJECT
public:
    /** @brief Использует службу контроллера Android, каталог профилей получает через setProfiles(). */
    explicit EnvironmentPage(Environment &service, QWidget *parent=nullptr);
    /** @brief Освобождает обёртку формы Qt. */
    ~EnvironmentPage() override;
    /** @brief Сбрасывает снимок и отмену при смене адресата, блокирует изменения во время сеанса. */
    void setContext(const Lab::Config &cfg, const QString &serial, const QString &avd,
                    const QString &tested, bool locked, const QString &stage, int deviceApi=0);
    /** @brief Запрашивает состояние выбранного AVD, сохраняя несохранённый выбор при навигации. */
    void refresh();
    /** Переводит текущий этап загрузки без повторной проверки устройства. */
    void showBootStep(const QString &step);
    /** Синхронизирует список с общим каталогом. При load заполняет редактор из выбранного профиля. */
    void setProfiles(const QList<Lab::Profile> &items,const Lab::Profile &selected,bool load);
    /** @brief Предлагает условия выбранного сеанса. Сама операция не меняет Android. */
    void restore(const QVariantMap &snapshot);
    /**
     * @brief Добавляет `profileSettings`, если активный профиль соответствует выбранному AVD.
     *
     * Поле `profileMatched` отражает совпадение переключателей среды. При отсутствии
     * запрошенного сетевого параметра, геолокации или стороннего пакета совпадение неполное.
     * Отсутствующие системные службы пропускаются. В изолированном режиме правила
     * дополнительных приложений исключаются из сравнения.
     */
    QVariantMap forSession(QVariantMap snapshot, const Lab::Profile &active) const;

protected:
    /** Обновляет подписи, оставляя выбранный профиль и переключатели без изменений. */
    void changeEvent(QEvent *event) override;

signals:
    /** Пользователь выбрал сохранённый профиль для запуска. */
    void profileRequested(const QString &uuid);
    /** Открывает редактор сохранённых профилей. */
    void profilesRequested();
    /** Передаёт рабочие условия в новый несохранённый профиль. */
    void draftRequested(const Lab::Profile &profile);
    /** @brief Запрашивает выбор и запуск AVD после явного нажатия кнопки профиля. */
    void startRequested(const Lab::Profile &target);
    /** @brief Передаёт результат операции или описание ошибки в строку состояния. */
    void message(QString text, bool error);

private:
    /** @brief Назначение принятой операции, результаты посторонних запросов не меняют редактор. */
    enum class Request {
        None,    ///< Редактор не ожидает результата.
        Inspect, ///< Чтение текущих параметров Android.
        Apply,   ///< Применение выбранных переключателей.
        Action   ///< Отдельная команда для приложения.
    };
    /** @brief Обновляет предлагаемые параметры после смены профиля. */
    void selectProfile(int index);
    void showProfile();
    void translatePermissions();
    /** @brief Читает состояние служб и приложений на целевом эмуляторе. */
    void inspect();
    /** @brief Сверяет результат операции с активным устройством и обновляет таблицы. */
    void finished(const QVariantMap &snapshot,const QString &error);
    /** @brief Отображает состояние устройства и предложенные значения переключателей. */
    void render();
    /** @brief Обновляет доступность команд, описание профиля и сводку изменений. */
    void updateActions();
    /** @brief Возвращает состояния, выбранные в обеих таблицах. */
    QVariantMap selection() const;
    /** @brief Сохраняет предложения для отсутствующих APK при обновлении доступных условий. */
    QVariantMap withMissingApps(QVariantMap values) const;
    /** @brief Передаёт только проверенные отличия от фактического состояния. */
    void apply();
    /** @brief Запрашивает подтверждение опасных действий и запускает команду для одного APK. */
    void packageAction(const QString &action);
    /** @brief Скрывает строки, которые не соответствуют поисковому запросу. */
    void filter();
    /** @brief Проверяет привязку активного AVD к выбранному шаблону. */
    bool connected() const;
    /** @brief Проверяет привязку данного профиля независимо от открытого черновика истории. */
    bool matchesTarget(const Lab::Profile &item) const;

    std::unique_ptr<Ui::EnvironmentPage> ui; /**< Обёртка формы Designer. */
    Environment &service; /**< Клиент главного контроллера. */
    Lab::Config cfg; /**< Активные пути, образ и AVD. */
    QList<Lab::Profile> profiles; /**< Шаблоны в порядке вывода. */
    Lab::Profile profile; /**< Просматриваемый шаблон. */
    QString targetSerial, /**< Номер подключённого управляемого эмулятора. */
            tested,       /**< Проверяемый пакет, исключаемый из сопутствующих приложений. */
            stage,        /**< Подпись текущего этапа загрузки. */
            problem;      /**< Последняя ошибка операции. */
    int actualApi=0; /**< Подтверждённый API устройства, до получения свойств равен 0. */
    bool locked=true; /**< Блокировка до готовности Android и на время проверки. */
    Request request=Request::None; /**< Операция, начатая на этой странице. */
    QVariantMap observed, /**< Последнее подтверждённое состояние Android. */
                draft,    /**< Предложенные значения. */
                previous; /**< Значения перед последним применением на этом AVD. */
};
