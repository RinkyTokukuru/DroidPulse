/** @file
 * @ingroup setup
 * @brief Управление установленными образами DroidPulse.
 */
#pragma once

#include "android/inc/platform.hpp"

class ImagesTest;
class SdkInstaller;
namespace Lab {
/** @ingroup setup
 * @brief Состояние одного образа в локальном SDK и доступность операций.
 */
struct ImageStatus {
    bool present = false; /**< Целевой каталог уже существует. */
    bool installed = false; /**< Основные файлы доступны. */
    bool managed = false; /**< Проверена запись установки DroidPulse. */
    int revision = 0; /**< Ревизия пакета или ноль, если она неизвестна. */
    qint64 bytes = 0; /**< Сумма размеров установленных файлов в байтах. */
    QString block; /**< Причина запрета изменения файлов. */
    QString device; /**< Имя зависимого AVD, даже если он выключен. */
};

/** @ingroup setup
 * @brief Изменяет только образы, установленные в собственный SDK и совпадающие с описью.
 */
class SystemImageManager {
public:
    /** Возвращает состояние без скачивания и записи на диск. */
    static ImageStatus inspect(const Config &config);
    /** Повторяет проверки и удаляет только файлы подтверждённой установки. */
    static QString remove(const Config &config);
    /** Проверяет отсутствие перенаправлений в пути установки. */
    static bool safePath(const QString &path);

private:
    friend class ::SdkInstaller;
    friend class ::ImagesTest;
    /** Удерживает блокировки зависимых AVD на время проверки и замены. */
    static ImageStatus inspect(const Config &config, AvdGuard &guard);
    /** Повторяет проверку под блокировкой SDK перед заменой или удалением. */
    static QString detach(const Config &config, const QString &prepared);
    /** Формирует запись выпуска в проверенной временной распаковке. */
    static bool record(const QString &dir, const AndroidImage &image);
    /** Перемещает проверенный каталог на место старого с откатом при ошибке. */
    static QString replace(const Config &config, const QString &prepared);
};
}
