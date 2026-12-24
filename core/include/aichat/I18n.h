// (c) 2026 Glowing Cat Software
#pragma once
// Translation of the library's user-visible texts (port of Java AIChatMessages). The seven Java
// bundles (en, de, fr, it, ja, es, zh) are embedded as Qt translations under ":/aichat/i18n/", so
// hosts need no files. English is the source text and the fallback.
#include <QCoreApplication>
#include <QLocale>
#include <QString>
#include <QStringList>

namespace aichat {

class I18n {
public:
    /// Installs the embedded translation for `locale`'s language (Java: ResourceBundle lookup by
    /// language, e.g. de_AT and zh_TW use the "de" and "zh" bundles). Any other language falls back to
    /// English. Replaces a translation installed earlier by this class. Returns true when a translation
    /// file was loaded, false when English is in effect.
    static bool install(const QLocale &locale);

    /// install() for the default language: the environment variable AICHAT_LANG ("en", "de", "ja_JP", ...)
    /// when set, otherwise QLocale::system(). Does nothing if install() already ran in this process.
    /// Returns true when a translation file is active.
    static bool installDefaultOnce();

    /// True once install() or installDefaultOnce() has run.
    static bool isInstalled();

    /// Language code of the active translation ("en" when English is in effect).
    static QString currentLanguage();

    /// Language codes of the embedded translations (besides English).
    static QStringList availableLanguages();

    /// Java aichat.languageName: the English name of the active language ("English", "German", ...);
    /// used in the system prompt line "Responses should be in <languageName>.".
    static QString languageName();
};

namespace detail {
/// One-pass substitution of %1..%99 (a substituted value is never rescanned); unknown markers stay.
QString substitutePlaceholders(const QString &text, const QStringList &args);
inline QString argToString(const QString &v) { return v; }
inline QString argToString(const char *v) { return QString::fromUtf8(v); }
inline QString argToString(qint64 v) { return QString::number(v); }
inline QString argToString(int v) { return QString::number(v); }
}  // namespace detail

/// Translates an English source text (context "AIChat"). Placeholders are %1, %2, ... as in the
/// translation files. Unknown texts are returned unchanged.
inline QString tr(const char *english) { return QCoreApplication::translate("AIChat", english); }

/// tr() followed by substitution of %1, %2, ... with the arguments (Java MessageFormat.format).
template <typename... Args>
QString tr(const char *english, const Args &...args) {
    const QString s = QCoreApplication::translate("AIChat", english);
    return detail::substitutePlaceholders(s, QStringList{detail::argToString(args)...});
}

}  // namespace aichat
