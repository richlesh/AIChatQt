// (c) 2026 Glowing Cat Software
#include "aichat/I18n.h"

#include <QMutex>
#include <QMutexLocker>
#include <QTranslator>
#include <memory>

// The .qm files are compiled into this static library by rcc (resource name aichat_i18n).
// Q_INIT_RESOURCE must be used outside any namespace.
static void aichatInitI18nResources() { Q_INIT_RESOURCE(aichat_i18n); }

namespace aichat {

namespace {
QMutex &mutex() {
    static QMutex m;
    return m;
}
struct State {
    std::unique_ptr<QTranslator> translator;
    QString language = QStringLiteral("en");
    bool installed = false;
};
State &state() {
    static State s;
    return s;
}
const QStringList &languages() {
    static const QStringList l{QStringLiteral("de"), QStringLiteral("fr"), QStringLiteral("it"),
                               QStringLiteral("ja"), QStringLiteral("es"), QStringLiteral("zh")};
    return l;
}

QString languageCode(const QLocale &locale) {
    // QLocale::name() is "de_AT"; the language part selects the bundle (Java ResourceBundle fallback).
    return locale.name().section(QLatin1Char('_'), 0, 0).toLower();
}

void initI18nResources() {
    static const bool done = [] { aichatInitI18nResources(); return true; }();
    (void)done;
}

bool installLocked(const QLocale &locale) {
    State &s = state();
    if (s.translator) {
        QCoreApplication::removeTranslator(s.translator.get());
        s.translator.reset();
    }
    s.installed = true;
    s.language = QStringLiteral("en");
    const QString lang = languageCode(locale);
    if (!languages().contains(lang)) return false;
    initI18nResources();
    auto t = std::make_unique<QTranslator>();
    if (!t->load(QStringLiteral(":/aichat/i18n/aichat_%1.qm").arg(lang))) return false;
    QCoreApplication::installTranslator(t.get());
    s.translator = std::move(t);
    s.language = lang;
    return true;
}
}  // namespace

bool I18n::install(const QLocale &locale) {
    QMutexLocker lock(&mutex());
    return installLocked(locale);
}

bool I18n::installDefaultOnce() {
    QMutexLocker lock(&mutex());
    if (state().installed) return state().translator != nullptr;
    const QString env = qEnvironmentVariable("AICHAT_LANG");
    return installLocked(env.isEmpty() ? QLocale::system() : QLocale(env));
}

bool I18n::isInstalled() {
    QMutexLocker lock(&mutex());
    return state().installed;
}

QString I18n::currentLanguage() {
    QMutexLocker lock(&mutex());
    return state().language;
}

QStringList I18n::availableLanguages() { return languages(); }

QString I18n::languageName() { return tr("English"); }

namespace detail {
QString substitutePlaceholders(const QString &text, const QStringList &args) {
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c == QLatin1Char('%') && i + 1 < text.size() && text[i + 1].isDigit()) {
            qsizetype j = i + 1;
            int n = 0;
            int digits = 0;
            while (j < text.size() && text[j].isDigit() && digits < 2) {
                n = n * 10 + text[j].digitValue();
                ++j;
                ++digits;
            }
            if (n >= 1 && n <= args.size()) {
                out += args[n - 1];
                i = j - 1;
                continue;
            }
        }
        out += c;
    }
    return out;
}
}  // namespace detail

}  // namespace aichat
