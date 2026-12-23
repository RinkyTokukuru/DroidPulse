/** @file
 * @ingroup android
 * @brief Настройки Android SDK, профили AVD и контрольная сумма APK.
 */
#pragma once
#include "android/inc/hardware_limits.hpp"
#include "images/inc/image_catalog.hpp"
#include "core/inc/log_levels.hpp"
#include <QHash>
#include <QSize>
#include <QString>
#include <QVariantMap>
#include <QSettings>
namespace Lab {
/**
 * @brief Проверяет занятость AVD перед изменением его параметров или образа.
 * @ingroup android
 * В Windows удерживает найденные multiinstance.lock до конца операции.
 * Один объект можно использовать для всех устройств, зависящих от образа.
 */
class AvdGuard final {
public:
    AvdGuard() = default;
    ~AvdGuard();
    /** @brief Возвращает false при признаках работы эмулятора или небезопасном файле блокировки. */
    bool tryLock(const QString &dir);
private:
    Q_DISABLE_COPY_MOVE(AvdGuard)
#ifdef Q_OS_WIN
    QHash<QString, void *> handles; ///< Дескрипторы по полным путям, без повторного открытия одного файла.
#endif
};

/**
 * @brief Хранит пути Android SDK и AVD и параметры запуска выбранного профиля.
 * @ingroup android
 * Метод read() восстанавливает прежние имена AVD для встроенных шаблонов.
 * Профиль по умолчанию и настройки собственных устройств определяет ProfileManager.
 */
struct Config {
    QString sdk, /**< Корневой каталог Android SDK. */
            avd, /**< Каталог профилей виртуальных устройств. */
            name; /**< Имя текущего профиля. */
    QString imageId = ImageCatalog::google34Id(); /**< Идентификатор пакета SDK выбранного профиля. */
    /** @brief Описание выбранного образа или пустая запись для неизвестного пакета. */
    const AndroidImage &image() const { return ImageCatalog::get(imageId); }
    /** @brief Имя прежнего устройства AOSP для встроенного шаблона. */
    QString lightName = "APK_Lab_34_AOSP";
    /** @brief Имя прежнего устройства Google APIs для встроенного шаблона. */
    QString compatibleName = "APK_Lab_34";
    QString profileUuid = {}; /**< Применённый профиль проверки, пустая строка для обычных настроек. */
    int ramMiB = 0, /**< Оперативная память в МиБ. Ноль оставляет выбор устройству. */
        cores = 0, /**< Число виртуальных ядер. Ноль означает автоматический выбор. */
        width = 0, /**< Ширина экрана в пикселях или ноль. */
        height = 0, /**< Высота экрана в пикселях или ноль. */
        dpi = 0; /**< Плотность пикселей на дюйм или ноль. */
    bool coldBoot = false; /**< Загружать систему без восстановления снимка. */
    int logLevels = LogLevels::all; /**< Начальный набор видимых уровней журнала. */
    bool isolated = false; /**< Для нового процесса использовать изоляцию и отключить снимки. */
    /** @brief Учитывает флаг профиля и прежний выделенный AVD. */
    bool isIsolated() const { return isolated || name == isolatedAvd; }
    /** @brief Сравнивает все параметры профиля и пути, исключая лишнюю перерисовку. */
    bool operator==(const Config &) const = default;
    /** @brief Проверяет имя AVD с учётом правил имён файлов Windows. */
    static bool validAvdName(const QString &name);
    static constexpr int minDimension = Android::HardwareLimits::minDimension; /**< Минимальная сторона экрана в пикселях. */
    static constexpr int maxDimension = Android::HardwareLimits::maxDimension; /**< Максимальная сторона экрана в пикселях. */
    /** @brief Размер экрана должен быть чётным и находиться в допустимом диапазоне. */
    static constexpr bool validDimension(int pixels) {
        return Android::HardwareLimits::validDimension(pixels);
    }
    /** @brief Возвращает общую подсказку о допустимых размерах экрана. */
    static QString dimensionError();
    /** @brief Проверяет диапазоны аппаратных параметров, не обращаясь к SDK. */
    QString hardwareError() const;
    /** @brief Возвращает допустимые размеры выбранного AVD, для отсутствующих значений — 720 × 1280. */
    QSize screenSize() const;
    /** @brief Проверяет соответствие AVD выбранному образу, даже если SDK ещё не установлен. */
    QString avdError() const;
    /**
     * @brief Перед запуском остановленного AVD применяет явно заданные аппаратные настройки.
     * Вызывать после обнаружения устройств. Существующий профиль должен быть уже создан.
     * @param changed При изменении config.ini получает true для загрузки без старого снимка.
     * @return Ошибка чтения, проверки, блокировки или записи. При успехе строка пуста.
     */
    QString prepareLaunch(bool *changed = nullptr) const;
    /**
     * @brief Читает пути, старые имена устройств и прежний выбор для профилей без явного приоритета.
     * @param error При ошибке чтения получает сообщение для служебной команды.
     * @return Начальные условия для шаблонов. Новым установкам соответствует «Минимальный».
     */
    static Config read(QString *error = nullptr);
    /** @brief Имя выделенного AVD для работы без записи изменений на диск. */
    static constexpr auto isolatedAvd = "DroidPulse_Isolated_34";
    /** @brief Имя отдельного AVD для проверки взаимодействия приложений. */
    static constexpr auto integrationAvd = "DroidPulse_Integration_34";
    /** @brief Выбран один из двух дополнительных AVD, у которых свои данные. */
    bool dedicated() const { return name == isolatedAvd || name == integrationAvd; }
    /** @brief Сохраняет пути SDK и AVD без смены профиля. Возвращает false при ошибке записи. */
    bool savePaths() const;
    /**
     * @brief Проверяет пути, инструменты SDK и параметры профиля без записи на диск.
     * Для нового AVD проверяет наличие образа, для существующего сверяет тип и путь образа.
     * @param connecting Для уже запущенного совместимого AVD достаточно ADB и локального описания.
     * @return Описание первой найденной проблемы или пустая строка при успешной проверке.
     */
    QString profileError(bool connecting = false) const;
    /**
     * @brief Создаёт каталог и файлы нового AVD либо проверяет существующий профиль без перезаписи.
     * @return Пустая строка при успехе или описание ошибки. При ошибке записи могут остаться
     * уже созданные файлы и каталог профиля.
     */
    QString createProfile() const;
    /**
     * @brief Определяет каталог выбранного образа без проверки его наличия.
     * @return Путь в SDK или пустая строка для неизвестного пакета.
     */
    QString imageDir() const;
    /** @brief Проверяет полноту образа в SDK или по явному пути из настроек AVD. */
    bool imageInstalled() const;
private:
    /** @brief Проверяет описание AVD и при необходимости возвращает действительный каталог образа. */
    QString inspectAvd(QString *imageRoot) const;
};
/**
 * @brief Синхронно читает файл и вычисляет SHA-256 по его содержимому.
 * @ingroup android
 * @param path Путь к проверяемому файлу.
 * @return Поля `sha256` в шестнадцатеричном виде и `size` в байтах либо пустой словарь при ошибке чтения.
 */
QVariantMap fingerprint(const QString &path);
}
