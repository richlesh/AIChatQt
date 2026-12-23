// (c) 2026 Glowing Cat Software
#pragma once
#include <QList>
#include <QPair>
#include <QString>
#include <functional>

namespace aichat {

/**
 * AI Chat preferences stored in <config dir>/ai-settings.json (owner-only, 600), shared with the
 * Java AIChatPreferences class: the file format (field names, order, Gson pretty-printing and
 * HTML-safe escaping) is byte-compatible.
 *
 * String fields use null QStrings for "not configured" (JSON null / omitted). Colors are hex
 * strings such as "#88FF88".
 */
class Preferences {
public:
    /** Defaults; font families come from detectAIFont()/detectCodeFont(). */
    Preferences();

    QString llmVendor = QStringLiteral("OpenAI");
    QString llmModel = QStringLiteral("gpt-4o");
    QString llmApiKey;        ///< null = not configured
    QString llmEndpoint;      ///< custom endpoint for "Generic OpenAI API"
    QString webSearchProvider;

    QString aiFontFamily;
    int aiFontSize = 14;
    QString aiCodeFontFamily;
    int aiCodeFontSize = 13;

    QString userPromptColor = QStringLiteral("#88FF88");
    QString userTextColor = QStringLiteral("#555555");
    QString aiResponseColor = QStringLiteral("#33BB00");
    QString aiTextColor = QStringLiteral("#DDFFDD");

    /** API key for the given search provider, or a null string if none is set. */
    QString webSearchApiKey(const QString& provider) const;
    /** Sets (or, when blank, removes) the API key for the given search provider. The key is trimmed. */
    void setWebSearchApiKey(const QString& provider, const QString& key);
    /** True once a key was ever set (the JSON map is non-null, possibly empty). */
    bool hasWebSearchApiKeyMap() const { return m_hasKeyMap; }
    const QList<QPair<QString, QString>>& webSearchApiKeys() const { return m_keys; }

    /** Location of the settings file; moves a legacy ~/.glowingcat-ai-settings.json there. */
    static QString settingsPath();
    /** Loads the settings; any missing/corrupt file yields defaults. */
    static Preferences load();
    /** Saves the settings (owner-only). Returns false on failure. */
    bool save() const;

    /** Parses Gson-format JSON. Returns defaults and sets *ok=false when Gson would have failed. */
    static Preferences fromJson(const QByteArray& json, bool* ok = nullptr);
    /** Serializes exactly like Gson's pretty-printing writer (null fields omitted). */
    QByteArray toJson() const;

    /**
     * Headless builds cannot probe installed fonts. A GUI layer may install a predicate telling
     * whether a font family exists; detect*Font() then picks the first existing candidate like
     * Java. Without it they return Java's last-resort names "SansSerif" / "Monospaced".
     */
    static void setFontExistsPredicate(std::function<bool(const QString&)> pred);
    static QString detectAIFont();
    static QString detectCodeFont();

private:
    QList<QPair<QString, QString>> m_keys; ///< insertion order, like LinkedHashMap
    bool m_hasKeyMap = false;
};

} // namespace aichat
