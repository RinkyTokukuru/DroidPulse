/** @file
 * @ingroup window
 * @brief Библиотека ранее открытых APK.
 */
#pragma once

#include <QVariantList>
#include <QWidget>
#include <memory>

namespace Ui { class LibraryPage; }

/** @ingroup window
 * @brief Показывает сведения об APK и передаёт команды для выбранного пути.
 */
class LibraryPage final : public QWidget {
    Q_OBJECT
public:
    /** Создаёт таблицу и подключает команды библиотеки. */
    explicit LibraryPage(QWidget *parent=nullptr);
    /** Освобождает обёртку формы Qt. */
    ~LibraryPage() override;
    /** Обновляет список, сохраняя выбор по пути к APK. */
    void setItems(const QVariantList &items);

signals:
    /** Пользователь запросил открытие выбранного файла APK. */
    void apkRequested(const QString &path);
    /** Пользователь запросил выделение файла в Проводнике. */
    void revealRequested(const QString &path);
    /** Пользователь удаляет только запись библиотеки, сохраняя исходный файл. */
    void removeRequested(const QString &path);

protected:
    /** Открывает меню для строки под указателем или выделенной с клавиатуры. */
    bool eventFilter(QObject *watched,QEvent *event) override;
    /** Переводит заголовки и команду открытия без потери выделения. */
    void changeEvent(QEvent *event) override;

private:
    /** Передаёт исходный путь выбранного файла главному окну. */
    void openSelected();
    std::unique_ptr<Ui::LibraryPage> ui; /**< Обёртка формы Qt. */
};
