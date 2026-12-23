/** @file
 * @ingroup profiles
 * @brief Модель профиля проверки и сопоставление условий с состоянием Android.
 */
#pragma once

#include "android/inc/platform.hpp"

namespace Lab {
/**
 * @ingroup profiles
 * @brief Условия проверки для одного AVD. Содержит состояния переключателей и имена пакетов.
 *
 * Выбор шаблона только заполняет редактор. Команды на устройство передаёт Environment.
 */
struct Profile {
    QString id,    /**< Тип шаблона или custom для сохранённых наборов. */
            title, /**< Название для списка и истории. */
            avd;   /**< Имя целевого виртуального устройства. */
    /** @brief Образ, необходимый для запуска AVD. */
    QString imageId = ImageCatalog::aosp34Id();
    /** @brief Возвращает метаданные выбранного пакета SDK. */
    const AndroidImage &image() const { return ImageCatalog::get(imageId); }
    /** @brief Предлагаемые состояния служб, сторонних приложений и сетевых интерфейсов. */
    QVariantMap options;
    QString uuid = {}; /**< Устойчивый UUID для пользовательского набора или код встроенного шаблона. */
    int ramMiB = 0, /**< ОЗУ в МиБ. Ноль оставляет значение устройства. */
        cores = 0, /**< Число ядер или ноль для автоматического значения. */
        width = 0, /**< Ширина экрана профиля в пикселях. */
        height = 0, /**< Высота экрана профиля в пикселях. */
        dpi = 0; /**< Плотность пикселей на дюйм или ноль. */
    bool coldBoot = false; /**< Загружать систему без восстановления снимка. */
    int logLevels = LogLevels::all; /**< Начальная маска видимых уровней журнала без ограничения сбора. */
    int inheritedWidth = 0, /**< Подставленная ширина до явного сохранения параметров. */
        inheritedHeight = 0; /**< Подставленная высота до явного сохранения параметров. */
    bool isolated = false; /**< Запускать отдельный процесс AVD без сохранения изменений. */

    /** @brief Заполняет только пропущенные условия и размеры, сохраняя явные значения. */
    void applyDefaults(const Config &base);

    /** @brief Возвращает четыре стандартных шаблона и текущее устройство. */
    static QList<Profile> templates(const Config &cfg);
    /** @brief Возвращает true для сохранённого или нового набора пользователя. */
    bool editable() const { return id == "custom"; }

    /** @brief Локализованное название встроенного профиля. Для пользовательских наборов возвращает пустую строку. */
    static QString builtinTitle(const QString &id);
    /** @brief Проверяет совпадение названия с русским или английским именем шаблона. */
    static bool reservedTitle(const QString &title);
    /** @brief Переводит только сохранённые названия известных шаблонов, сохраняет произвольный текст. */
    static QString displayTitle(const QString &id, const QString &saved);
    /** @brief Извлекает переключатели из наблюдаемого состояния, исключая проверяемый пакет. */
    static QVariantMap controls(const QVariantMap &snapshot, const QString &tested);
    /**
     * @brief Определяет пакет образа по `imageId` из снимка сеанса.
     *
     * Для прежних записей сопоставляет `mode` с `profileSettings.apiLevel`. Если уровень
     * профиля отсутствует, использует измеренный `api`, а при его отсутствии — 34.
     * При неизвестном пакете или смешении полей двух форматов возвращает пустую строку.
     */
    static QString sessionImageId(const QVariantMap &snapshot);
    /** @brief Создаёт шаблон для просмотра условий сеанса без записи на устройство. */
    static Profile fromSession(const QVariantMap &snapshot);
    /** @brief Возвращает изменившиеся параметры, доступные в текущем окружении. */
    static QVariantMap changes(const QVariantMap &actual, const QVariantMap &desired);
    /** @brief Выбирает AVD и образ, сохраняя имена двух основных профилей. */
    Config target(Config base) const;
    /**
     * @brief Проверяет совместимость AVD и оборудования до установки SDK.
     *
     * Для проверки готовности к запуску вызовите Config::profileError() у результата target().
     */
    bool available(const Config &base) const;
};
}
