#include "core/inc/localization.hpp"
#include "core/inc/paths.hpp"
#include "core/inc/settings_keys.hpp"

#include <QCoreApplication>
#include <QEvent>
#include <QPointer>
#include <QSettings>
#include <QThread>
#include <QTranslator>
#include <atomic>

namespace Lab {
namespace {
std::atomic_bool english = false;
thread_local std::optional<bool> scopedEnglish;

bool supported(const QString &code)
{
    return code == "ru" || code == "en";
}

bool useEnglish()
{
    return scopedEnglish ? *scopedEnglish : english.load(std::memory_order_relaxed);
}

// Оба каталога неизменяемы после загрузки. Qt видит один переводчик и получает
// ровно одно событие на смену языка, без промежуточного возврата к исходному тексту.
class Catalogs final : public QTranslator {
public:
    using QTranslator::QTranslator;

    bool loadBoth()
    {
        return russian.load(":/i18n/droidpulse_ru.qm") && englishCatalog.load(":/i18n/droidpulse_en.qm");
    }

    bool isEmpty() const override
    {
        return russian.isEmpty() || englishCatalog.isEmpty();
    }

    QString translate(const char *context, const char *source, const char *comment, int n) const override
    {
        return (useEnglish() ? englishCatalog : russian).translate(context, source, comment, n);
    }

private:
    QTranslator russian, englishCatalog;
};

QPointer<Catalogs> catalogs;

void activate(QCoreApplication &app, const QString &code)
{
    const bool next = code == "en";
    if (english.exchange(next) == next) return;
    QEvent event(QEvent::LanguageChange);
    QCoreApplication::sendEvent(&app, &event);
}
}

QString languagePreference()
{
    const QSettings settings(settingsPath(), QSettings::IniFormat);
    const auto value = settings.value(SettingsKeys::language).toString();
    return supported(value) ? value : QString{};
}

QString resolveLanguage(const QString &preference, const QLocale &system)
{
    if (supported(preference)) return preference;
    const auto languages = system.uiLanguages();
    const auto language = languages.isEmpty() ? system.language() : QLocale(languages.first()).language();
    return language == QLocale::Russian ? QStringLiteral("ru") : QStringLiteral("en");
}

bool saveLanguagePreference(const QString &preference)
{
    if (!supported(preference)) return false;
    QSettings settings(settingsPath(), QSettings::IniFormat);
    const auto before = settings.value(SettingsKeys::language);
    if (before == preference) return true;
    if (!settings.isWritable() || settings.status() != QSettings::NoError) return false;
    settings.setValue(SettingsKeys::language, preference);
    settings.sync();
    if (settings.status() == QSettings::NoError) return true;
    // QSettings разделяет кэш между объектами даже при неудачной записи на диск.
    if (before.isValid()) settings.setValue(SettingsKeys::language, before);
    else settings.remove(SettingsKeys::language);
    return false;
}

void installTranslations(QCoreApplication &app, const QLocale &system)
{
    const auto code = resolveLanguage(languagePreference(), system);
    if (catalogs) return activate(app, code);
    auto *next = new Catalogs(&app);
    if (next->loadBoth()) {
        english = code == "en";
        if (app.installTranslator(next)) {
            catalogs = next;
            return;
        }
    }
    english = false;
    delete next;
    qWarning() << "Unable to install translation catalogs";
}

bool initializeLanguagePreference()
{
    return !languagePreference().isEmpty() || (catalogs && saveLanguagePreference(languageCode()));
}

bool setLanguage(const QString &code)
{
    auto *app = QCoreApplication::instance();
    if (!app || app->thread() != QThread::currentThread() || scopedEnglish || !supported(code)) return false;
    if (!catalogs) installTranslations(*app);
    if (!catalogs || !saveLanguagePreference(code)) return false;
    activate(*app, code);
    return true;
}

QString languageCode()
{
    return useEnglish() ? QStringLiteral("en") : QStringLiteral("ru");
}

LanguageScope::LanguageScope(const QString &code) : previous(scopedEnglish)
{
    if (supported(code)) scopedEnglish = code == "en";
}

LanguageScope::~LanguageScope()
{
    scopedEnglish = previous;
}
}
