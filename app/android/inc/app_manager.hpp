/** @file
 * @ingroup android
 * @brief Установка и управление приложениями на выбранном устройстве Android.
 */
#pragma once

#include <QObject>

class Adb;

/**
 * @brief Выполняет операции с пакетами через общий клиент ADB.
 * @ingroup android
 * Обработчики команд захватывают текущий объект. До его удаления незавершённые обработчики
 * должны быть отключены или завершены.
 */
class AppManager final : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Использует переданный клиент ADB без передачи владения.
     * @param adb Клиент выбранного устройства, общий со службами команд Android.
     * @param parent Родитель QObject, управляющий временем жизни менеджера.
     */
    explicit AppManager(Adb &adb, QObject *parent = nullptr) : QObject(parent), m_adb(adb) {}
    /** @brief Читает версию установленного приложения, сохраняя номер запроса для сопоставления ответа. */
    void readInstalledVersion(const QString &packageName, quint64 request);
    /**
     * @brief Устанавливает APK с ключом `-r`, сохраняя данные при обновлении.
     * Ошибку отсутствующего файла сообщает сразу. Ожидание ADB ограничено тремя минутами.
     */
    void install(const QString &path);
    /** @brief Находит стартовую Activity пакета и передаёт её явное имя команде `am start -W`. */
    void launch(const QString &packageName);
    /** @brief Останавливает процессы пакета командой `am force-stop`. */
    void stop(const QString &packageName);
    /** @brief После успешной остановки пакета заново определяет и запускает стартовую Activity. */
    void restart(const QString &packageName);
    /**
     * @brief Удаляет пользовательские данные пакета через `pm clear`. Подтверждение запрашивает вызывающий код.
     */
    void clearData(const QString &packageName);
    /**
     * @brief Отбрасывает запоздалые ответы на уже отправленные запросы поиска стартовой Activity.
     * Ранее отправленные команды запуска продолжают выполняться.
     */
    void cancelPendingLaunch() { ++m_session; }

signals:
    /** @brief Передаёт versionName или пустую строку при ошибке либо отсутствии версии. */
    void installedVersionReady(quint64 request, QString version);
    /** @brief Передаёт ход операции или её результат. Флаг error отмечает ошибку. */
    void message(QString text, bool error);
    /** @brief Передаёт исходный путь к APK и результат установки по коду завершения и ответу ADB. */
    void installed(QString path, bool success);
    /** @brief Запрашивает обновление метрик после успешного запуска или остановки без перезапуска. */
    void packageChanged(QString packageName);

private:
    /**
     * @brief Проверяет имя пакета перед подстановкой в команду Android и сообщает об ошибке через message().
     * @return true для допустимого имени пакета.
     */
    bool checkPackage(const QString &packageName);
    /**
     * @brief Останавливает пакет и выбирает действие после успешного ответа.
     * @param packageName Имя пакета на выбранном устройстве.
     * @param relaunch При значении true запускает пакет снова, иначе испускает packageChanged().
     */
    void forceStop(const QString &packageName, bool relaunch);
    /** @brief Общий клиент ADB, которому передаются обработчики асинхронных команд. */
    Adb &m_adb;
    /** @brief Номер поколения запросов поиска стартовой Activity. */
    quint64 m_session = 0;
};
