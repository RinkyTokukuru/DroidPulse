/** @file
 * @ingroup window
 * @brief Общая тема, значки и оформление элементов окна DroidPulse.
 */

#pragma once

#include <QIcon>

class QApplication;
class QLabel;
class QPlainTextEdit;
class QAbstractButton;
class QWidget;

/**
 * @ingroup window
 * @brief Оформление приложения и виджеты с собственной отрисовкой.
 */
namespace UiLab {
/** @brief Палитры основного окна, панелей и диалогов. */
enum class Theme {
    Light, ///< Светлая тема по умолчанию для нового профиля.
    Dark   ///< Тёмная тема для окон, панелей и диалогов.
};

/** @brief Возвращает текущую тему интерфейса. */
Theme currentTheme();

/** @brief Переключает открытые окна и сохраняет выбор в профиле. Возвращает результат записи. */
bool setTheme(Theme theme);

/**
 * @ingroup window
 * @brief При старте применяет Fusion, шрифт и сохранённую тему. По умолчанию используется светлая.
 * @param app Экземпляр приложения, для которого меняется оформление.
 */
void applyTheme(QApplication &app);

/**
 * @ingroup window
 * @brief Загружает значок из ресурсов SVG в нескольких размерах.
 * @param key Имя файла из каталога icons без расширения.
 * @param color Цвет для перекраски. Некорректный цвет оставляет исходные цвета SVG.
 * @return Значок или пустой объект при ошибке чтения SVG.
 */
QIcon icon(const QString &key, const QString &color="#563c59");

/**
 * @ingroup window
 * @brief Загружает логотип DroidPulse в исходных цветах.
 * @return Значок приложения или пустой объект при ошибке чтения SVG.
 */
QIcon brand();

/**
 * @ingroup window
 * @brief Создаёт метку с обычным текстом без обработки разметки.
 * @param text Отображаемая строка.
 * @param role Значение свойства styleRole для селекторов QSS.
 * @return Метка без родителя. Вызывающий код передаёт её родителю Qt либо удаляет сам.
 */
QLabel *label(const QString &text,const QString &role={});

/** Обновляет текст отчёта, сохраняя позицию чтения и выделение в соответствующих строках. */
void updateReadOnlyText(QPlainTextEdit *box,const QString &text);

/**
 * @ingroup window
 * @brief Обновляет свойство tone и повторно применяет стиль при изменении значения.
 * @param label Метка, которой назначается оформление.
 * @param tone Значение для селектора QSS.
 */
void setTone(QLabel *label,const QString &tone);

/**
 * @ingroup window
 * @brief Обновляет роль оформления виджета, сохраняя имя из Qt Designer.
 * @param widget Элемент интерфейса.
 * @param role Значение свойства styleRole для селекторов QSS.
 */
void setRole(QWidget *widget,const QString &role);

/**
 * @ingroup window
 * @brief Назначает кнопке значок из ресурсов.
 * @param button Кнопка, которую нужно оформить.
 * @param symbol Имя значка без расширения.
 * @param primary При true задаёт роль primary и контрастный цвет значка на акцентном фоне.
 */
void setButtonIcon(QAbstractButton *button,const QString &symbol,bool primary=false);

/** @brief Ставит заменитель значка APK с учётом темы. При size == 0 снимает привязку. */
void setPackageIcon(QLabel *label,int size);
}
