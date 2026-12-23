/** @file
 * @ingroup setup
 * @brief Загрузка и установка недостающих компонентов Android SDK.
 */
#pragma once

#include "android/inc/platform.hpp"
#include <QObject>
#include <QStringList>
#include <atomic>

class QThread;

/**
 * @brief Устанавливает компоненты Android SDK по одному в рабочем потоке.
 * @ingroup setup
 * Готовые компоненты сохраняются при отмене или ошибке следующего шага.
 */
class SdkInstaller final : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief Создаёт установщик без запуска загрузки.
     * @param parent Родитель объекта в Qt.
     */
    explicit SdkInstaller(QObject *parent = nullptr);
    /** @brief Запрашивает отмену и ждёт завершения рабочего потока. */
    ~SdkInstaller() override;

    /**
     * @brief Проверяет наличие обязательных непустых файлов каждого компонента.
     * @param sdkRoot Абсолютный путь к SDK. При относительном пути нужны все компоненты.
     * @param imageId Идентификатор пакета образа из каталога SDK.
     * @param update Включить новую ревизию уже установленного образа.
     * @return Названия недостающих компонентов в порядке установки.
     */
    static QStringList missing(const QString &sdkRoot, const QString &imageId, bool update = false);
    /**
     * @brief Суммирует размеры архивов недостающих компонентов.
     * @param sdkRoot Каталог Android SDK.
     * @param imageId Идентификатор пакета образа из каталога SDK.
     * @param update Учитывать полную загрузку замены образа.
     * @return Объём загрузки в байтах без учёта места для распаковки.
     */
    static qint64 downloadSize(const QString &sdkRoot, const QString &imageId, bool update = false);
    /**
     * @brief Планирует установку в фоне. Повторный запуск до finished() игнорируется.
     * @param sdkRoot Абсолютный путь к отдельному каталогу SDK.
     * @param imageId Идентификатор пакета образа из каталога SDK.
     */
    void start(const QString &sdkRoot, const QString &imageId);
    /** @brief Загружает новую ревизию выбранного образа для управляемого SDK. */
    void updateImage(const Lab::Config &config);
    /** @brief Запрашивает отмену без ожидания. Итог операции передаёт finished(). */
    void cancel();

signals:
    /**
     * @brief Сообщает о ходе загрузки или распаковки.
     * @param component Название текущего компонента.
     * @param doneBytes Суммарное число загруженных байтов, включая текущий архив.
     * @param totalBytes Суммарный размер всех запланированных архивов в байтах.
     * @param extracting Истина во время распаковки архива.
     */
    void progress(QString component, qint64 doneBytes, qint64 totalBytes, bool extracting);
    /**
     * @brief Сообщает итог после завершения рабочего потока.
     * @param success Истина при успешной подготовке SDK, ложь при отмене или ошибке.
     * @param text Описание результата для пользователя.
     */
    void finished(bool success, QString text);

private:
    friend class InstallerTest;
    /**
     * @brief Сверяет полученный архив со встроенным описанием компонента.
     * @param index Индекс компонента в списке пакетов.
     * @param size Фактический размер архива в байтах.
     * @param sha1Hex Контрольная сумма SHA-1 в шестнадцатеричном виде.
     * @return Истина при известном индексе и совпадении обоих значений.
     */
    static bool verified(int index, qint64 size, const QByteArray &sha1Hex);
    /**
     * @brief Проверяет путь и место на диске, загружает, проверяет и распаковывает компоненты.
     * @throws QString При отмене, ошибке загрузки или установки, включая конфликт с существующей папкой.
     */
    void install(const Lab::Config &config, bool update);
    /** @brief Планирует операцию с копией параметров и отдельным флагом обновления. */
    void begin(const Lab::Config &config, bool update);
    /** @brief Распаковывает уже проверенный ZIP на том же диске и размещает готовый компонент. */
    void deployPackage(const Lab::Config &config, const QString &stage, int index, bool update);
    /** @brief Поток текущей установки. Указатель сбрасывается до отправки finished(). */
    QThread *job = nullptr;
    /** @brief Запрос отмены, который проверяют загрузчик и распаковщик. */
    std::atomic_bool canceled{false};
};
