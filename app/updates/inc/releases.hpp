/** @file
 * @ingroup updates
 * @brief Получение сведений о выпусках GitHub и проверка загруженного архива.
 */
#pragma once

#include <QObject>
#include <QUrl>
#include <atomic>
#include <functional>

class QThread;
class QNetworkAccessManager;

/**
 * @brief Проверка выпусков, установка обновлений и перезапуск DroidPulse.
 * @ingroup updates
 */
namespace Updates {
/**
 * @brief Сведения о более новом стабильном выпуске GitHub.
 * @ingroup updates
 * Если автоматическая установка недоступна, у найденного выпуска остаются версия и ссылка на страницу.
 */
struct Release {
    /** @brief Номер вида 1.2.3 без префикса v. Пустая строка означает отсутствие обновления. */
    QString version;
    /** @brief Страница выпуска в проверенном репозитории. */
    QUrl page;
    /** @brief Адрес ZIP для Windows x64 или пустой URL при отсутствии подходящего архива. */
    QUrl download;
    /** @brief Ожидаемая сумма SHA-256 архива в виде 64 шестнадцатеричных символов нижнего регистра. */
    QByteArray sha256;
    /** @brief Ожидаемый размер архива в байтах или ноль, если загрузка недоступна. */
    qint64 size = 0;
};

/**
 * @brief Выполняет одну проверку или загрузку за раз в отдельном потоке.
 * @ingroup updates
 * Пока операция активна, новые вызовы check() и download() игнорируются.
 */
class Releases final : public QObject {
    Q_OBJECT
public:
    /**
     * @brief Создаёт клиент GitHub без сетевого запроса.
     * @param parent Родитель объекта в Qt.
     */
    explicit Releases(QObject *parent = nullptr);
    /** @brief Запрашивает отмену и ждёт завершения рабочего потока. */
    ~Releases() override;

    /** @brief Возвращает единственный источник выпусков и ключ его кэша. */
    static QString repository() { return QStringLiteral("RinkyTokukuru/DroidPulse"); }
    /**
     * @brief Сбрасывает предыдущее предложение и запрашивает последний стабильный выпуск DroidPulse.
     * @param currentVersion Установленная версия вида 1.2, 1.2.3 или v1.2.3.
     */
    void check(const QString &currentVersion);
    /**
     * @brief Загружает архив последнего предложенного выпуска и проверяет размер, SHA-256 и сигнатуру ZIP.
     * @param release Неизменённые сведения из последнего сигнала checked() с доступным архивом.
     * @param path Свободный абсолютный путь в существующем каталоге для проверенного файла.
     */
    void download(const Release &release, const QString &path);
    /** @brief Запрашивает остановку сетевой операции. О выполненной отмене сообщает failed(). */
    void cancel();
    /** @return Причина последней ошибки на текущем языке или пустая строка после успеха. */
    QString errorString() const;

signals:
    /**
     * @brief Сообщает результат проверки GitHub.
     * @param release Сведения о выпуске или пустая версия, если более нового стабильного выпуска нет.
     */
    void checked(Updates::Release release);
    /** @brief Передаёт текст ошибки проверки, загрузки или сообщение об отмене. */
    void failed(QString error);
    /**
     * @brief Сообщает о ходе загрузки архива.
     * @param done Число записанных байтов.
     * @param total Ожидаемый размер архива в байтах.
     */
    void progress(qint64 done, qint64 total);
    /** @brief Подтверждает сохранение проверенного архива по пути, переданному в download(). */
    void downloaded();

private:
    friend class ReleasesTest;
    /**
     * @brief Создаёт сетевой менеджер в рабочем потоке и передаёт итог в поток объекта.
     * @param checking При успехе выбирает checked() для проверки или downloaded() для загрузки.
     * @param task Сетевая операция. Исключения типа QString передаются через failed().
     */
    void run(bool checking, std::function<Release(QNetworkAccessManager &)> task);
    /** @brief Фабрика сетевого менеджера. Рабочий поток владеет созданным объектом до конца задачи. */
    std::function<QNetworkAccessManager *()> makeNetwork;
    /** @brief Поток текущей операции. Указатель сбрасывается до отправки итогового сигнала. */
    QThread *job = nullptr;
    /** @brief Общий для сетевого запроса и вызывающего потока признак отмены. */
    std::atomic_bool canceled{false};
    /** @brief Последнее предложение, с которым сверяются параметры загрузки. */
    Release offered;
    QByteArray lastError; /**< Исходная строка каталога для повторного перевода при смене языка. */
};
} // namespace Updates

Q_DECLARE_METATYPE(Updates::Release)
