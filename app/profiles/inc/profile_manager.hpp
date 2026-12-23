/** @file
 * @ingroup profiles
 * @brief Операции с профилями проверки без запуска Android.
 */
#pragma once

#include "profiles/inc/profile.hpp"
#include "profiles/inc/profile_repository.hpp"
#include <QObject>

namespace Lab {

/**
 * @ingroup profiles
 * @brief Объединяет защищённые шаблоны и сохранённые наборы текущего каталога данных.
 * Все изменения сначала проверяются и записываются на диск, затем становятся видны в интерфейсе.
 */
class ProfileManager final : public QObject {
    Q_OBJECT
public:
    /** @brief Загружает профили, при первом обращении переносит старые наборы среды. */
    explicit ProfileManager(const Config &config, QObject *parent = nullptr);
    /** @brief Обновляет пути и имена AVD для построения стандартных шаблонов. */
    void setConfig(const Config &config);
    /** @brief Возвращает параметры Android, на которых основаны шаблоны. */
    Config config() const { return base; }
    /** @brief Возвращает шаблоны и пользовательские наборы в порядке показа. */
    QList<Profile> profiles() const;
    /** @brief Находит профиль по UUID или возвращает пустой профиль. */
    Profile find(const QString &uuid) const;
    /** @brief Возвращает UUID профиля по умолчанию с учётом конфигурации Android. */
    QString defaultId() const;
    /** @brief Для --init-avd проверяет профиль по умолчанию и готовит только его AVD без запуска. */
    QString prepareDefaultAvd() const;
    /** @brief Проверяет профиль без записи, запуска Android и установки SDK. */
    QString validate(const Profile &profile) const;
    /** @brief Добавляет набор без UUID либо обновляет существующий. После успеха заполняет UUID. */
    QString save(Profile &profile);
    /** @brief Удаляет запись пользователя без изменения AVD и истории сеансов. */
    QString remove(const QString &uuid);
    /** @brief Назначает профиль по умолчанию по его UUID. */
    QString setDefault(const QString &uuid);
    /** @brief Возвращает ошибку загрузки или переноса профилей, если она возникла. */
    QString error() const { return loadError; }
    /** @brief Истина, если профиль по умолчанию задан пользователем явно. */
    bool hasDefault() const { return !preferred.isEmpty(); }
signals:
    /** @brief Наборы, выбор по умолчанию или конфигурация изменились. */
    void profilesChanged();
private:
    /** @brief Записывает новый набор и обновляет состояние только после успешной записи. */
    QString commit(const QList<Profile> &profiles, const QString &defaultUuid);
    /** @brief Читает размеры AVD один раз при загрузке или смене базовой конфигурации. */
    void refreshDefaults();
    Config base; /**< Конфигурация, общая для шаблонов. */
    QList<Profile> builtins; /**< Шаблоны с вычисленными размерами, названия переводятся при запросе. */
    QList<Profile> custom; /**< Сохранённые наборы пользователя. */
    QString preferred; /**< Явный выбор или пустая строка. */
    QString loadError; /**< Причина недоступности хранилища. */
    ProfileRepository repository; /**< Хранилище каталога, выбранного при создании менеджера. */
};
}
