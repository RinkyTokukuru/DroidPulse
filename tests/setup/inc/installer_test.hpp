/** @file
 * @ingroup tests
 * @brief Подбор и проверка компонентов Android SDK.
 */
#pragma once

#include <QObject>
#include <QString>

/**
 * @brief Подбор и проверка компонентов Android SDK.
 * @ingroup tests
 *
 * Набор CTest — `installer`.
 */
class InstallerTest final : public QObject
{
    Q_OBJECT

    /** @brief Создаёт файл в тестовой структуре SDK. */
    static void touch(const QString &path);

private slots:
    /** @brief Проверяет состав компонентов для установки. */
    void selection();
    /** Проверяет все пакеты и отклоняет неизвестные ID и пути до обращения к сети. */
    void catalog();
    /** Устанавливает уменьшенную локальную копию структуры AOSP 36 r02 без userdata.img. */
    void generatedDataDisk();
    /** @brief Проверяет, что образ AOSP не заменяет образ с Google APIs. */
    void aospDoesNotProvideGoogleApis();
    /** @brief Проверяет метаданные пакетов SDK. */
    void metadataVerification();
    /** @brief Воспроизводит отмену установки и ошибки подготовки. */
    void cancellationAndErrors();
    /** @brief Сетевая установка образа Google APIs только при явном включении APKLAB_TEST_GOOGLE. */
    void googleDownload();
    /** @brief Сетевая установка образа AOSP только при явном включении APKLAB_TEST_AOSP. */
    void aospDownload();
};
