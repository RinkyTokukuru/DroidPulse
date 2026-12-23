/** @file
 * @ingroup updates
 * @brief Предложение обновления DroidPulse в строке состояния.
 */
#pragma once

#include "updates/inc/releases.hpp"
#include <QPushButton>
#include <QSettings>
#include <functional>

/**
 * @brief Показывает кнопку при наличии более новой стабильной версии DroidPulse.
 * @ingroup updates
 * Фоновая проверка не открывает диалогов. Нажатие повторяет проверку,
 * а загрузка архива и перезапуск требуют явного подтверждения.
 */
class UpdateButton final : public QPushButton {
    Q_OBJECT
public:
    /**
     * @brief Загружает кэш официального выпуска без обращения к сети.
     * @param canRestart Проверка текущих операций, сеанса и несохранённых изменений.
     * @param parent Виджет, которому принадлежит кнопка.
     */
    explicit UpdateButton(std::function<bool()> canRestart, QWidget *parent = nullptr);
    /** @brief Проверяет GitHub при запуске раз в сутки или после перевода часов назад. */
    void checkOnStartup();
    /** @brief Сообщает о загрузке архива или подготовке перезапуска. */
    bool installing() const { return inProgress; }

protected:
    /** @brief Переводит кнопку без повторного запроса к GitHub. */
    void changeEvent(QEvent *event) override;

private:
    /** @brief Обновляет видимость, доступность и текст кнопки на текущем языке. */
    void refresh();
    /** @brief Проверяет версию, показывая результат только при явном запросе. */
    void check(bool fromAction);
    /** @brief Сохраняет ответ GitHub и по запросу предлагает установку. */
    void checked(const Updates::Release &release);
    /** @brief Запрашивает подтверждение и проверяет готовность к перезапуску. */
    void offer(const Updates::Release &release);
    /** @brief Загружает и проверяет архив, возвращает истину после запуска помощника. */
    bool install(const Updates::Release &release, const QString &stage);

    std::function<bool()> canRestart; /**< Согласование перезапуска с главным окном. */
    QSettings settings; /**< Кэш номера версии и времени обращения к официальному источнику. */
    Updates::Releases releases; /**< Клиент проверки выпусков и загрузки архива. */
    QString available; /**< Версия ранее найденного обновления. */
    qint64 lastCheck = 0; /**< Время последней попытки в секундах Unix. */
    bool checking = false; /**< Выполняется проверка метаданных. */
    bool requested = false; /**< Пользователь нажал кнопку обновления. */
    bool inProgress = false; /**< Идёт загрузка или подготовка перезапуска. */
};
