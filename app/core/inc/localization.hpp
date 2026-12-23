/** @file
 * @ingroup core
 * @brief Выбор языка интерфейса и подключение встроенных каталогов Qt.
 */
#pragma once

#include <QLocale>
#include <QString>
#include <optional>

class QCoreApplication;

namespace Lab {
/** @brief Сохранённый код ru/en или пустая строка, если профиль ещё не инициализирован. */
QString languagePreference();
/** @brief Без сохранённого выбора берёт язык интерфейса Windows. Для остальных языков используется английский. */
QString resolveLanguage(const QString &preference, const QLocale &system = QLocale::system());
/** @brief Записывает ru/en без оповещения окон. Для смены из интерфейса используйте setLanguage(). */
bool saveLanguagePreference(const QString &preference);
/** @brief Загружает встроенные переводы до обработки командной строки, без записи в профиль. */
void installTranslations(QCoreApplication &app, const QLocale &system = QLocale::system());
/** @brief После захвата блокировки профиля однократно сохраняет язык для новых и старых настроек. */
bool initializeLanguagePreference();
/** @brief Из потока интерфейса сохраняет выбор и уведомляет открытые окна через LanguageChange. */
bool setLanguage(const QString &code);
/** @brief Текущий язык перевода в вызывающем потоке. До загрузки каталогов используется русский. */
QString languageCode();

/** @ingroup core
 * @brief Закрепляет язык в потоке на время операции, например экспорта длинного отчёта.
 * Вложенная область восстанавливает предыдущий выбор. Интерфейс и другие потоки независимы.
 */
class LanguageScope final {
public:
    /** @brief Использует код ru/en, полученный в момент запроса операции. */
    explicit LanguageScope(const QString &code);
    /** @brief Возвращает прежний язык потока или общий язык приложения. */
    ~LanguageScope();
private:
    Q_DISABLE_COPY_MOVE(LanguageScope)
    std::optional<bool> previous; /**< Предыдущее переопределение языка текущего потока. */
};
}
