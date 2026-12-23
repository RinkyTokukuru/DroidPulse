/** @file
 * @ingroup tests
 * @brief Автономные проверки менеджера образов.
 */
#pragma once

#include "android/inc/platform.hpp"

#include <QObject>
#include <QTemporaryDir>

/** @ingroup tests
 * @brief Временные установки с имитацией содержимого образа без сетевых обращений.
 */
class ImagesTest final : public QObject {
    Q_OBJECT
    QTemporaryDir tmp; /**< Изолированные настройки тестового процесса. */
    Lab::Config cfg; /**< Отдельные SDK и AVD в каждом сценарии. */
    /** Создаёт небольшой файл с содержимым для фикстуры. */
    static void file(const QString &path, const QByteArray &data);
    /** Подготавливает проверяемый пакет с заданной ревизией. */
    static void image(const Lab::Config &config, const QString &path, int revision, bool managed = true);
private slots:
    /** Включает изолированные пути и локализацию. */
    void initTestCase();
    /** Выделяет свежую папку для каждого теста. */
    void init();
    /** Неподтверждённое владение, внешние SDK и изменения после установки. */
    void ownership();
    /** Зависимости AVD, блокировка активного устройства и сохранение старой ревизии. */
    void replacement();
    /** Проверяет каждый зависимый AVD и одинаковые пути в индексе и каталоге. */
    void deviceLocks();
    /** Идентификатор выбранного пакета остаётся точным при поиске, сортировке и обновлении. */
    void selection();
    /** Проверяет явное согласие, доступность кнопок и перевод существующего диалога. */
    void dialog();
};
