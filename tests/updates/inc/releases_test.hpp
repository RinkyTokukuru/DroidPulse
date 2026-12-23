/** @file
 * @ingroup tests
 * @brief Проверка выпусков и загрузок на подставных ответах GitHub.
 */
#pragma once

#include <QByteArray>
#include <QObject>
#include <QUrl>
#include <functional>

namespace Updates {
class Releases;
struct Release;

/** @brief Ответ тестового сервера с кодом HTTP, содержимым и адресом перенаправления.
 * @ingroup tests
 */
struct Response {
    int code;        /**< Код состояния HTTP. */
    QByteArray data; /**< Тело ответа. */
    QUrl redirect{}; /**< Адрес перехода для ответа с перенаправлением. */
};

/** @brief Обработчик запроса без подключения к сети. */
using Handler = std::function<Response(const QUrl &)>;

/**
 * @brief Проверка выпусков и загрузок на подставных ответах GitHub.
 * @ingroup tests
 *
 * Набор CTest — `releases`.
 */
class ReleasesTest final : public QObject
{
    Q_OBJECT

    /** @brief Подключает обработчик тестовых ответов. */
    static void useFake(Releases &client, Handler handler);
    /** @brief Получает предложение обновления от тестового клиента. */
    static void offer(Releases &client, Release &result);

private slots:
    /** @brief Игнорирует чужой кэш и старые флаги, использует только официальный источник. */
    void officialUpdates();
    /** @brief Учитывает проверку прежней версии только для известного официального источника. */
    void previousCache();
    /** @brief Проверяет ошибки фонового запроса, смену версии и суточный интервал. */
    void checkSchedule();
    /** @brief Ждёт подтверждения установки и повторно проверяет готовность к перезапуску. */
    void confirmation();
    /** @brief Проверяет отмену, ожидание проверки архива и переключение языка без сети. */
    void installDialog();
    /** @brief Выбирает стабильный выпуск с подходящей версией. */
    void stableReleaseOnly();
    /** @brief Проверяет максимальные размеры метаданных и ZIP с точностью до байта. */
    void sizeLimits();
    /** @brief Проверяет возможность перехода на страницу выпуска при недоступном автоматическом обновлении. */
    void manualFallback();
    /** @brief Проверяет отказ при некорректных метаданных выпуска. */
    void rejectBadMetadata();
    /** @brief Проверяет загрузку без перезаписи существующего файла. */
    void downloadAndNoOverwrite();
    /** @brief Проверяет отсутствие частично загруженного архива после отказа. */
    void rejectedDownloadsLeaveNoFiles();
    /** @brief Прерывает выполняющуюся загрузку. */
    void cancellation();
};
} // namespace Updates
