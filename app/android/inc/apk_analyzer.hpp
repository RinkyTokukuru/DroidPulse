/** @file
 * @ingroup android
 * @brief Чтение метаданных APK средствами Android SDK и системного архиватора.
 */
#pragma once

#include "core/inc/process_runner.hpp"
#include <QVariantMap>

/**
 * @brief Собирает сведения о приложении до установки на устройство.
 * @ingroup android
 * Ответы независимых запросов могут приходить в разном порядке. Их различают по номеру запроса.
 */
class ApkAnalyzer final : public QObject
{
    Q_OBJECT
public:
    /** @brief Создаёт анализатор с указанным родителем QObject. */
    using QObject::QObject;
    /** @brief Задаёт путь к aapt2.exe для последующих запросов. */
    void configure(const QString &aapt) { m_aapt = aapt; }
    /**
     * @brief Читает описание APK, компоненты и доступные ресурсы архива.
     * При недоступном файле или отсутствующем aapt2.exe сигнал analyzed() приходит сразу.
     * @param path Путь к APK, который возвращается вместе с результатом.
     * @param request Номер запроса от AndroidController.
     */
    void analyze(const QString &path, quint64 request);

signals:
    /**
     * @brief Возвращает путь к APK и собранные сведения.
     * Пустой словарь означает ошибку чтения основного описания. Отсутствие значка или списка
     * библиотек не мешает вернуть остальные поля.
     */
    void analyzed(QString path, QVariantMap info, quint64 request);
    /** @brief Сообщает об ошибке чтения файла, манифеста или списка компонентов. */
    void message(QString text, bool error);

private:
    /**
     * @brief Дополняет результат списком библиотек и значком, если доступен системный tar.exe.
     * @param path Исходный путь к APK.
     * @param info Уже полученные данные манифеста и размер файла.
     * @param iconPath Путь к растровому значку внутри APK. Пустое значение пропускает извлечение.
     * @param request Номер исходного запроса.
     * @note Для значка действует ограничение вывода в 2 МиБ.
     */
    void analyzeArchive(const QString &path, QVariantMap info, const QString &iconPath, quint64 request);
    /** @brief Путь к инструменту чтения манифеста из Android SDK Build-Tools. */
    QString m_aapt;
    /** @brief Владеет процессами aapt2 и tar на время работы анализатора. */
    ProcessRunner m_runner{this};
};
