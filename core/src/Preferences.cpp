// (c) 2026 Glowing Cat Software
#include "aichat/Preferences.h"
#include "aichat/ConfigPaths.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMutex>
#include <QMutexLocker>
#include <QStringList>

namespace aichat {

namespace {

const char* const kSettingsFilename = "ai-settings.json";
const char* const kLegacySettingsFilename = ".glowingcat-ai-settings.json";

QMutex g_predMutex;
std::function<bool(const QString&)>& predicate() {
    static std::function<bool(const QString&)> p;
    return p;
}

QString pickFont(const QStringList& candidates, const QString& fallback) {
    std::function<bool(const QString&)> p;
    {
        QMutexLocker l(&g_predMutex);
        p = predicate();
    }
    if (p) {
        for (const QString& name : candidates) {
            if (p(name)) return name;
        }
    }
    return fallback;
}

// Gson-style string coercion: strings, numbers and booleans become text; null stays null.
bool readString(const QJsonValue& v, QString& out) {
    switch (v.type()) {
    case QJsonValue::Null: out = QString(); return true;
    case QJsonValue::String: out = v.toString(); return true;
    case QJsonValue::Bool: out = v.toBool() ? QStringLiteral("true") : QStringLiteral("false"); return true;
    case QJsonValue::Double: {
        const double d = v.toDouble();
        out = (d == qint64(d)) ? QString::number(qint64(d)) : QString::number(d, 'g', 17);
        return true;
    }
    default: return false;
    }
}

bool readInt(const QJsonValue& v, int& out) {
    if (v.isNull()) return true; // Gson leaves a primitive field at its default
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (d != qint64(d) || d < -2147483648.0 || d > 2147483647.0) return false;
        out = int(d);
        return true;
    }
    if (v.isString()) {
        bool ok = false;
        const int n = v.toString().toInt(&ok);
        if (!ok) return false;
        out = n;
        return true;
    }
    return false;
}

// Gson's JsonWriter with HTML-safe escaping (the default).
void appendGsonString(QByteArray& out, const QString& s) {
    out += '"';
    QString plain; // run of unescaped chars; kept as QString so surrogate pairs encode correctly
    auto flush = [&] { out += plain.toUtf8(); plain.clear(); };
    auto esc = [&](const char* e) { flush(); out += e; };
    for (const QChar qc : s) {
        const ushort c = qc.unicode();
        switch (c) {
        case '"': esc("\\\""); break;
        case '\\': esc("\\\\"); break;
        case '\n': esc("\\n"); break;
        case '\r': esc("\\r"); break;
        case '\t': esc("\\t"); break;
        case '\b': esc("\\b"); break;
        case '\f': esc("\\f"); break;
        case '<': case '>': case '&': case '=': case '\'':
        case 0x2028: case 0x2029:
            flush();
            out += QByteArray("\\u") + QByteArray::number(c, 16).rightJustified(4, '0');
            break;
        default:
            if (c < 0x20) {
                flush();
                out += QByteArray("\\u") + QByteArray::number(c, 16).rightJustified(4, '0');
            } else {
                plain += qc;
            }
        }
    }
    flush();
    out += '"';
}

} // namespace

Preferences::Preferences() : aiFontFamily(detectAIFont()), aiCodeFontFamily(detectCodeFont()) {}

QString Preferences::webSearchApiKey(const QString& provider) const {
    if (provider.isNull()) return QString();
    for (const auto& kv : m_keys) {
        if (kv.first == provider) return kv.second;
    }
    return QString();
}

void Preferences::setWebSearchApiKey(const QString& provider, const QString& key) {
    if (provider.isNull()) return;
    m_hasKeyMap = true;
    for (int i = 0; i < m_keys.size(); ++i) {
        if (m_keys[i].first == provider) {
            if (key.trimmed().isEmpty()) m_keys.removeAt(i);
            else m_keys[i].second = key.trimmed();
            return;
        }
    }
    if (!key.trimmed().isEmpty()) m_keys.append({provider, key.trimmed()});
}

void Preferences::setFontExistsPredicate(std::function<bool(const QString&)> pred) {
    QMutexLocker l(&g_predMutex);
    predicate() = std::move(pred);
}

QString Preferences::detectAIFont() {
#if defined(Q_OS_LINUX)
    return pickFont({"DejaVu Sans", "Arial", "Helvetica", "SansSerif"}, "SansSerif");
#elif defined(Q_OS_WIN)
    return pickFont({"Calibri", "Arial", "Helvetica", "SansSerif"}, "SansSerif");
#else
    return pickFont({"Calibri", "DejaVu Sans", "Arial", "Helvetica", "SansSerif"}, "SansSerif");
#endif
}

QString Preferences::detectCodeFont() {
#if defined(Q_OS_MACOS)
    return pickFont({"JetBrains Mono", "Consolas", "Menlo", "SF Mono", "Monaco", "Monospaced"}, "Monospaced");
#elif defined(Q_OS_WIN)
    return pickFont({"JetBrains Mono", "Cascadia Mono", "Consolas", "Courier New", "Monospaced"}, "Monospaced");
#else
    return pickFont({"JetBrains Mono", "DejaVu Sans Mono", "Liberation Mono", "Monospaced"}, "Monospaced");
#endif
}

QString Preferences::settingsPath() {
    return ConfigPaths::file(QString::fromLatin1(kSettingsFilename), QString::fromLatin1(kLegacySettingsFilename));
}

Preferences Preferences::fromJson(const QByteArray& json, bool* okOut) {
    Preferences defaults;
    if (okOut) *okOut = false;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return defaults;
    const QJsonObject o = doc.object();

    Preferences p;
    struct S { const char* key; QString* field; };
    const S strings[] = {
        {"llmVendor", &p.llmVendor}, {"llmModel", &p.llmModel}, {"llmApiKey", &p.llmApiKey},
        {"llmEndpoint", &p.llmEndpoint}, {"webSearchProvider", &p.webSearchProvider},
        {"aiFontFamily", &p.aiFontFamily}, {"aiCodeFontFamily", &p.aiCodeFontFamily},
        {"userPromptColor", &p.userPromptColor}, {"userTextColor", &p.userTextColor},
        {"aiResponseColor", &p.aiResponseColor}, {"aiTextColor", &p.aiTextColor},
    };
    for (const S& s : strings) {
        const auto it = o.find(QLatin1String(s.key));
        if (it != o.end() && !readString(it.value(), *s.field)) return defaults;
    }
    struct I { const char* key; int* field; };
    const I ints[] = {{"aiFontSize", &p.aiFontSize}, {"aiCodeFontSize", &p.aiCodeFontSize}};
    for (const I& i : ints) {
        const auto it = o.find(QLatin1String(i.key));
        if (it != o.end() && !readInt(it.value(), *i.field)) return defaults;
    }
    const auto km = o.find(QLatin1String("webSearchApiKeys"));
    if (km != o.end() && !km.value().isNull()) {
        if (!km.value().isObject()) return defaults;
        p.m_hasKeyMap = true;
        const QJsonObject keys = km.value().toObject();
        for (auto it = keys.begin(); it != keys.end(); ++it) {
            QString v;
            if (!readString(it.value(), v)) return defaults;
            p.m_keys.append({it.key(), v});
        }
    }
    if (okOut) *okOut = true;
    return p;
}

QByteArray Preferences::toJson() const {
    QByteArray out = "{";
    bool first = true;
    auto sep = [&] { out += first ? "\n  " : ",\n  "; first = false; };
    auto str = [&](const char* key, const QString& v) {
        if (v.isNull()) return;
        sep();
        out += '"' + QByteArray(key) + "\": ";
        appendGsonString(out, v);
    };
    auto num = [&](const char* key, int v) {
        sep();
        out += '"' + QByteArray(key) + "\": " + QByteArray::number(v);
    };
    str("llmVendor", llmVendor);
    str("llmModel", llmModel);
    str("llmApiKey", llmApiKey);
    str("llmEndpoint", llmEndpoint);
    str("webSearchProvider", webSearchProvider);
    if (m_hasKeyMap) {
        sep();
        out += "\"webSearchApiKeys\": ";
        if (m_keys.isEmpty()) {
            out += "{}";
        } else {
            out += "{";
            for (int i = 0; i < m_keys.size(); ++i) {
                out += i ? ",\n    " : "\n    ";
                appendGsonString(out, m_keys[i].first);
                out += ": ";
                appendGsonString(out, m_keys[i].second);
            }
            out += "\n  }";
        }
    }
    str("aiFontFamily", aiFontFamily);
    num("aiFontSize", aiFontSize);
    str("aiCodeFontFamily", aiCodeFontFamily);
    num("aiCodeFontSize", aiCodeFontSize);
    str("userPromptColor", userPromptColor);
    str("userTextColor", userTextColor);
    str("aiResponseColor", aiResponseColor);
    str("aiTextColor", aiTextColor);
    out += first ? "}" : "\n}";
    return out;
}

Preferences Preferences::load() {
    const QString path = settingsPath();
    QFile f(path);
    if (f.exists() && f.open(QIODevice::ReadOnly)) {
        const QByteArray data = f.readAll();
        bool ok = false;
        const Preferences p = fromJson(data, &ok);
        if (ok) return p;
    }
    return Preferences();
}

bool Preferences::save() const {
    return ConfigPaths::writeString(settingsPath(), QString::fromUtf8(toJson()));
}

} // namespace aichat
