/** @file
 * @ingroup android
 * @brief Просмотр и изменение среды конкретного виртуального устройства.
 */
#pragma once

#include "android/inc/timeouts.hpp"
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <functional>

class Adb;

/**
 * @brief Последовательно выполняет команды для основного пользователя AVD.
 * @ingroup android
 *
 * Перед каждой командой сверяет имя работающего эмулятора через консоль ADB.
 * Пока busy() возвращает true, новые запросы игнорируются. Ошибка обязательного
 * шага останавливает очередь. Уже применённые Android изменения сохраняются.
 */
class Environment final : public QObject
{
    Q_OBJECT
public:
    /** @brief Использует общий клиент ADB. Клиент должен существовать до конца операции. */
    explicit Environment(Adb &adb, QObject *parent = nullptr) : QObject(parent), m_adb(&adb) {}
    /**
     * @brief Создаёт прокси для интерфейса. Объект service выполняет команды в AndroidThread.
     * Контроллер останавливает рабочий поток до освобождения прокси.
     */
    Environment(Environment *service, QObject *parent);
    /** @brief Отклоняет ожидаемый прокси ответ после смены адресата, в том числе при возврате на тот же порт. */
    void invalidateTarget() { if (m_busy) m_stale = true; }
    /** @brief Возвращает true до проверки последнего ответа принятой операции. */
    bool busy() const { return m_busy; }
    /**
     * @brief Запрашивает состояние выбранного эмулятора и передаёт результат через finished().
     * @param avd Имя AVD, которое должна подтвердить консоль эмулятора.
     * @param expectedApi Ожидаемый уровень API. Ноль отключает проверку версии Android.
     */
    void inspect(const QString &avd, int expectedApi = 0);
    /**
     * @brief Проверяет весь набор изменений, применяет его и заново читает состояние.
     * @param avd Имя ожидаемого профиля эмулятора.
     * @param changes Изменённые флаги wifi, mobile, location и карты services и apps
     * с логическим состоянием для каждого изменяемого пакета.
     * @param expectedApi Уровень API, который должен подтвердить AVD до первой команды, 0 без проверки.
     */
    void apply(const QString &avd, const QVariantMap &changes, int expectedApi = 0);
    /**
     * @brief Устанавливает APK или выполняет одно действие со сторонним приложением.
     * @param avd Имя ожидаемого профиля эмулятора.
     * @param action install, launch, stop, enable, disable, clear, uninstall, grant или revoke.
     * @param target Абсолютный путь к APK для install или имя установленного стороннего пакета.
     * @param permission Разрешение Android для grant и revoke с префиксом android.permission. или без него.
     * @param expectedApi Уровень API, который должен подтвердить AVD до первой команды, 0 без проверки.
     */
    void packageAction(const QString &avd, const QString &action, const QString &target,
                       const QString &permission = {}, int expectedApi = 0);

signals:
    /** @brief Сообщает о начале и завершении принятой операции, включая чтение результата. */
    void busyChanged(bool busy);
    /**
     * @brief Передаёт один результат на принятую операцию.
     * @param snapshot При успехе содержит списки сторонних пакетов `packages` и отключённых
     * из них `disabled`, карту системных служб `services`, состояние `google` и объём памяти
     * `ramMiB`. При проверке версии добавляются `api` и доступные `abi`. Поля `wifi`, `mobile`
     * и `location` могут отсутствовать даже при успехе. Проверьте наличие ключа перед чтением
     * логического значения. При ошибке операции карта пуста.
     * @param error Описание ошибки или пустая строка при успехе.
     */
    void finished(QVariantMap snapshot, QString error);

private:
    /** @brief Фиксирует занятость в интерфейсе до постановки команды в очередь рабочего потока. */
    void dispatch(std::function<void(Environment &)> command);
    /** @brief Аргументы одной команды и проверка её стандартного вывода при нулевом коде. */
    struct Step {
        QStringList args; /**< Команда без выбора устройства. */
        std::function<bool(const QString &)> accept; /**< Проверяет или разбирает ответ. */
        int timeoutMs = Lab::Android::Timeouts::commandMs; /**< Предельное время работы в миллисекундах. */
        QString error = {}; /**< Пояснение при неожиданном ответе Android. */
        bool optional = false; /**< Недоступный параметр пропускается только при чтении снимка. */
        bool snapshotRead = false; /**< Часть серии чтений без команд изменения среды. */
    };

    /** @brief Фиксирует адресата после проверки возможности принять запрос. */
    bool begin(const QString &avd, int expectedApi);
    /** @brief Добавляет чтение итогового снимка в конец очереди и запускает её. */
    void run();
    /** @brief Чередует сверку имени AVD с отправкой очередной команды. */
    void next(bool verify = true);
    /** @brief Освобождает очередь и передаёт один снимок или ошибку. */
    void finish(const QString &error = {});
    /** @brief Читает группу пакетов основного пользователя и проверяет формат ответа pm. */
    void packages(const QString &filter, std::function<bool(const QStringList &)> accept,
                  const QString &error = {});
    /** @brief Добавляет проверку принадлежности пакетов к запрошенной группе до изменений. */
    void requirePackages(const QString &filter, const QStringList &names);
    /** @brief Добавляет включение или отключение проверенного пакета. */
    void toggle(const QString &name, bool enabled);

    Adb *const m_adb = nullptr; /**< Общий клиент выбранного устройства в рабочем потоке. */
    Environment *const m_service = nullptr; /**< Адресат очереди, задан только для прокси. */
    bool m_stale = false; /**< Адресат изменился во время операции прокси. */
    bool m_busy = false; /**< Блокировка параллельных операций. */
    QString m_serial; /**< Серийный номер выбранного эмулятора в момент принятия операции. */
    QString m_avd; /**< Ожидаемое имя профиля в ответе консоли. */
    QList<Step> m_steps; /**< Команды, которые ещё не отправлены. */
    QVariantMap m_snapshot; /**< Снимок, формируемый после выполнения изменений. */
    QVariantMap m_expected; /**< Значения, которые должен подтвердить итоговый снимок. */
};
