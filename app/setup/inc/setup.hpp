/** @file
 * @ingroup setup
 * @brief Диалог подготовки Android SDK для заданного образа.
 */
#pragma once
#include <QDialog>
#include <QString>
#include <memory>
#include <optional>
#include "android/inc/platform.hpp"
namespace Ui { class SetupDialog; }
class SdkInstaller;
class QCloseEvent;

/**
 * @brief Показывает состав загрузки и запрашивает согласие с лицензией Android SDK.
 * @ingroup setup
 * Если компоненты уже есть, загрузка не требуется.
 */
class SetupDialog final : public QDialog {
public:
    /**
     * @brief Подготавливает диалог и проверяет комплектность SDK для заданного образа.
     * @param sdk Каталог SDK, который будет проверен и при необходимости дополнен.
     * @param imageId Идентификатор пакета SDK из профиля или менеджера образов.
     * @param parent Родительское окно.
     */
    explicit SetupDialog(const QString &sdk, const QString &imageId, QWidget *parent=nullptr);
    /** @brief Освобождает форму и дочерние элементы. */
    ~SetupDialog() override;
    /** @brief При активной установке запрашивает отмену и откладывает закрытие до получения результата. */
    void reject() override;
    /** @brief Возвращает путь к каталогу SDK внутри каталога данных DroidPulse. */
    static QString managedSdk();
    /** @brief Открывает автономный менеджер образов без смены текущего профиля. */
    static void manageImages(const Lab::Config &config, QWidget *parent);
protected:
    /** @brief Обновляет перевод, сохраняя согласие и ход установки. */
    void changeEvent(QEvent *event) override;
    /** @brief Откладывает закрытие окна на время отмены установки. */
    void closeEvent(QCloseEvent *event) override;
private:
    friend class SystemImagesDialog;
    /** @brief Обновляет сведения о комплекте и тексты кнопок. */
    void updatePackages();
    /** @brief Отображает текущий этап и объём загрузки на выбранном языке. */
    void updateProgress();
    std::unique_ptr<Ui::SetupDialog> ui; /**< Форма установки Android. */
    const QString sdk; /**< Путь к выбранному Android SDK. */
    const Lab::AndroidImage &image; /**< Запись из неизменяемого каталога SDK. */
    std::optional<Lab::Config> replacement; /**< При обновлении хранит пути проверки AVD. */
    QByteArray terms; /**< Исходный текст лицензии Android SDK. */
    QString failure; /**< Последняя ошибка установщика с исходными сведениями о сбое. */
    QString component; /**< Пакет, который сейчас загружается или распаковывается. */
    qint64 doneBytes=0, /**< Объём уже загруженных данных. */
           totalBytes=0; /**< Размер всех запланированных архивов. */
    bool extracting=false; /**< Сейчас идёт распаковка архива. */
    bool saveFailed=false; /**< Не удалось сохранить согласие с лицензией. */
    /** @brief Дочерний установщик, который сообщает о ходе и результате операции. */
    SdkInstaller *installer;
    /** @brief Установка запущена, итоговый сигнал ещё не обработан. */
    bool running=false;
    /** @brief Отмена уже запрошена, повторные запросы игнорируются. */
    bool cancelling=false;
};
