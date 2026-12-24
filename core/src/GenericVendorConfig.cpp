// (c) 2026 Glowing Cat Software
// Port of GenericVendorConfig.java.
#include "aichat/GenericVendorConfig.h"

#include "aichat/ConfigPaths.h"
#include "aichat/LLMClient.h"
#include "aichat/TrustStore.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSslConfiguration>
#include <QUuid>
#include <mutex>
#include <optional>
#include <yaml-cpp/yaml.h>

static void initGenericResources() { Q_INIT_RESOURCE(generic); }

namespace aichat {

namespace {

const QString kConfigFilename = QStringLiteral("generic.yml");
const QString kLegacyConfigFilename = QStringLiteral(".glowingcat-generic.yml");

using Opt = std::optional<QString>;  // nullopt = Java null

// ---- Java string helpers ----------------------------------------------------------------

bool isJavaWhitespace(QChar ch) {
    const ushort c = ch.unicode();
    if (c == 0x00A0 || c == 0x2007 || c == 0x202F) return false;  // non-breaking spaces
    if ((c >= 0x09 && c <= 0x0D) || (c >= 0x1C && c <= 0x1F)) return true;
    if (c == 0x20) return true;
    if (c < 0x80) return false;
    return c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x205F ||
           c == 0x3000;
}

/// String.trim(): removes everything <= U+0020.
QString jtrim(const QString &s) {
    int b = 0, e = s.size();
    while (b < e && s.at(b).unicode() <= 0x20) b++;
    while (e > b && s.at(e - 1).unicode() <= 0x20) e--;
    return s.mid(b, e - b);
}

bool isBlank(const QString &s) {
    for (QChar c : s)
        if (!isJavaWhitespace(c)) return false;
    return true;
}

QString jsonEscape(const QString &s) {
    QString sb;
    sb.reserve(s.size() + 16);
    for (QChar ch : s) {
        const ushort c = ch.unicode();
        switch (c) {
        case '\\': sb += QStringLiteral("\\\\"); break;
        case '"': sb += QStringLiteral("\\\""); break;
        case '\n': sb += QStringLiteral("\\n"); break;
        case '\r': sb += QStringLiteral("\\r"); break;
        case '\t': sb += QStringLiteral("\\t"); break;
        case '\b': sb += QStringLiteral("\\b"); break;
        case '\f': sb += QStringLiteral("\\f"); break;
        default:
            if (c < 0x20) sb += QStringLiteral("\\u%1").arg(c, 4, 16, QLatin1Char('0'));
            else sb += ch;
        }
    }
    return sb;
}

// ---- Minimal JSON path evaluation (string based, exactly as Java) ---------------------------

int findValueEnd(const QString &json, int pos) {
    const int n = json.size();
    while (pos < n && isJavaWhitespace(json.at(pos))) pos++;
    if (pos >= n) return -1;
    const QChar c = json.at(pos);
    if (c == '"') {
        int i = pos + 1;
        while (i < n) {
            if (json.at(i) == '\\') { i += 2; continue; }
            if (json.at(i) == '"') return i + 1;
            i++;
        }
        return -1;
    } else if (c == '{' || c == '[') {
        const QChar open = c;
        const QChar close = (c == '{') ? QChar('}') : QChar(']');
        int depth = 1;
        int i = pos + 1;
        bool inStr = false;
        while (i < n && depth > 0) {
            const QChar ch = json.at(i);
            if (inStr) {
                if (ch == '\\') i++;
                else if (ch == '"') inStr = false;
            } else {
                if (ch == '"') inStr = true;
                else if (ch == open) depth++;
                else if (ch == close) depth--;
            }
            i++;
        }
        return i;  // may exceed n for unbalanced input, like Java (substring would then throw)
    } else {
        int i = pos;
        while (i < n) {
            const QChar ch = json.at(i);
            if (ch == ',' || ch == '}' || ch == ']' || isJavaWhitespace(ch)) break;
            i++;
        }
        return i;
    }
}

/// Java substring(start, end) with bounds failure reported as LLMError (StringIndexOutOfBounds).
QString jsubstring(const QString &s, int start, int end) {
    if (start < 0 || end > s.size() || start > end)
        throw LLMError(QStringLiteral("begin %1, end %2, length %3").arg(start).arg(end).arg(s.size()));
    return s.mid(start, end - start);
}

Opt extractJsonValue(const QString &json, int start) {
    const int end = findValueEnd(json, start);
    if (end < 0) return std::nullopt;
    return jtrim(jsubstring(json, start, end));
}

Opt getObjectField(const QString &json, const QString &field) {
    if (!json.startsWith('{')) return std::nullopt;
    const QString pattern = "\"" + field + "\"";
    int idx = -1;
    int searchFrom = 0;
    while (searchFrom < json.size()) {
        const int candidate = json.indexOf(pattern, searchFrom);
        if (candidate < 0) return std::nullopt;
        int depth = 0;
        bool inString = false;
        for (int i = 1; i < candidate; i++) {
            const QChar c = json.at(i);
            if (inString) {
                if (c == '\\') { i++; continue; }
                if (c == '"') inString = false;
            } else {
                if (c == '"') inString = true;
                else if (c == '{' || c == '[') depth++;
                else if (c == '}' || c == ']') depth--;
            }
        }
        if (depth == 0) { idx = candidate; break; }
        searchFrom = candidate + 1;
    }
    if (idx < 0) return std::nullopt;
    const int colonIdx = json.indexOf(':', idx + pattern.size());
    if (colonIdx < 0) return std::nullopt;
    int valStart = colonIdx + 1;
    while (valStart < json.size() && isJavaWhitespace(json.at(valStart))) valStart++;
    if (valStart >= json.size()) return std::nullopt;
    return extractJsonValue(json, valStart);
}

Opt getArrayElement(const QString &json, int index) {
    if (!json.startsWith('[')) return std::nullopt;
    int pos = 1;
    int currentIndex = 0;
    while (pos < json.size()) {
        while (pos < json.size() && isJavaWhitespace(json.at(pos))) pos++;
        if (pos >= json.size() || json.at(pos) == ']') return std::nullopt;
        const int valueStart = pos;
        const int valueEnd = findValueEnd(json, pos);
        if (valueEnd < 0) return std::nullopt;
        if (currentIndex == index) return jtrim(jsubstring(json, valueStart, valueEnd));
        pos = valueEnd;
        while (pos < json.size() && isJavaWhitespace(json.at(pos))) pos++;
        if (pos < json.size() && json.at(pos) == ',') pos++;
        currentIndex++;
    }
    return std::nullopt;
}

QString unescapeJsonString(const QString &jsonStr) {
    if (jsonStr.size() < 2) return jsonStr;
    const QString inner = jsonStr.mid(1, jsonStr.size() - 2);
    QString sb;
    int i = 0;
    while (i < inner.size()) {
        const QChar c = inner.at(i);
        if (c == '\\' && i + 1 < inner.size()) {
            const QChar next = inner.at(i + 1);
            switch (next.unicode()) {
            case 'n': sb += '\n'; break;
            case 'r': sb += '\r'; break;
            case 't': sb += '\t'; break;
            case '"': sb += '"'; break;
            case '\\': sb += '\\'; break;
            case '/': sb += '/'; break;
            case 'u':
                if (i + 5 < inner.size()) {
                    const QString hex = inner.mid(i + 2, 4);
                    bool ok = false;
                    const uint v = hex.toUInt(&ok, 16);
                    if (!ok || hex.startsWith('+') || hex.startsWith('-'))
                        throw LLMError(QStringLiteral("For input string: \"%1\"").arg(hex));
                    sb += QChar(static_cast<ushort>(v));
                    i += 4;
                }
                break;
            default: sb += '\\'; sb += next; break;
            }
            i += 2;
        } else {
            sb += c;
            i++;
        }
    }
    return sb;
}

/// Port of evaluateJsonPath: field.field, field[index].field.
Opt evaluateJsonPath(const QString &json, const QString &path) {
    Opt cur = jtrim(json);

    static const QRegularExpression re(QStringLiteral("([^.\\[]+)|\\[(\\d+)]"));
    QStringList segments;
    QRegularExpressionMatchIterator it = re.globalMatch(path);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        if (m.capturedStart(1) >= 0) segments << m.captured(1);
        else if (m.capturedStart(2) >= 0) segments << "[" + m.captured(2) + "]";
    }

    for (const QString &seg : segments) {
        if (!cur) return std::nullopt;
        const QString c = jtrim(*cur);
        if (seg.startsWith('[') && seg.endsWith(']')) {
            const QString num = seg.mid(1, seg.size() - 2);
            bool ok = false;
            const int index = num.toInt(&ok);
            if (!ok) throw LLMError(QStringLiteral("For input string: \"%1\"").arg(num));
            cur = getArrayElement(c, index);
        } else {
            cur = getObjectField(c, seg);
        }
    }

    if (!cur) return std::nullopt;
    const QString result = jtrim(*cur);
    if (result.startsWith('"')) return unescapeJsonString(result);
    return result;
}

// ---- YAML helpers -------------------------------------------------------------------------

QString fromStd(const std::string &s) { return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size())); }

/// A config section: a YAML map, or "absent".
struct Section {
    YAML::Node node;
    bool present = false;

    Opt str(const char *key) const {
        if (!present) return std::nullopt;
        const YAML::Node v = static_cast<const YAML::Node &>(node)[key];
        if (!v.IsDefined() || v.IsNull() || !v.IsScalar()) return std::nullopt;
        return fromStd(v.Scalar());
    }
    Section sub(const char *key) const {
        Section s;
        if (!present) return s;
        const YAML::Node v = static_cast<const YAML::Node &>(node)[key];
        if (v.IsDefined() && v.IsMap()) { s.node = v; s.present = true; }
        return s;
    }
    /// Headers map, in file order. Values: toString, null -> "".
    QList<QPair<QString, QString>> headers() const {
        QList<QPair<QString, QString>> out;
        const Section h = sub("Headers");
        if (!h.present) return out;
        for (auto it = h.node.begin(); it != h.node.end(); ++it) {
            const YAML::Node v = it->second;
            const QString val = (v.IsNull() || !v.IsDefined() || !v.IsScalar()) ? QString() : fromStd(v.Scalar());
            out.append({fromStd(it->first.Scalar()), val});
        }
        return out;
    }
};

Section sectionOf(const YAML::Node &root, const char *key) {
    Section s;
    const YAML::Node v = static_cast<const YAML::Node &>(root)[key];
    if (!v.IsDefined() || v.IsNull()) return s;
    if (!v.IsMap()) throw std::runtime_error("ClassCastException");
    s.node = v;
    s.present = true;
    return s;
}

QString configPath() { return ConfigPaths::file(kConfigFilename, kLegacyConfigFilename); }

QByteArray toBytes(const QString &s) { return s.toUtf8(); }
QPair<QByteArray, QByteArray> hdr(const QString &n, const QString &v) { return {n.toUtf8(), v.toUtf8()}; }

QUrl parseUrl(const QString &uri) {
    const QUrl u(uri, QUrl::StrictMode);
    if (!u.isValid() || u.scheme().isEmpty()) throw LLMError(QStringLiteral("Illegal URI: ") + uri);
    return u;
}

QString snippet(const QByteArray &body, int max) { return QString::fromUtf8(body).left(max); }

}  // namespace

// ---- Impl ---------------------------------------------------------------------------------

struct GenericVendorConfig::Impl {
    QString guid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    std::shared_ptr<HttpClient> http;

    Section prompt, models, auth, embedding;

    QString cachedAccessToken;
    bool hasCachedToken = false;
    qint64 tokenExpiryTime = 0;

    QString substituteVars(const Opt &tmpl, const QString &authToken, const QString &model, const QString &prompt_,
                           const QList<ChatMessage> *messages, const QString &systemPrompt = QString()) const {
        if (!tmpl) return QString();
        const QString &t = *tmpl;
        QString result = t;
        result.replace(QStringLiteral("${AUTH_TOKEN}"), authToken);
        result.replace(QStringLiteral("${MODEL}"), model);
        result.replace(QStringLiteral("${PROMPT}"), jsonEscape(prompt_));
        result.replace(QStringLiteral("${GUID}"), guid);

        if (messages) {
            if (t.contains(QStringLiteral("${SYSTEM_PROMPT}"))) {
                QString sys;
                bool found = false;
                for (const ChatMessage &m : *messages)
                    if (m.role == "system") { sys = m.content; found = true; break; }
                if (!found) sys = systemPrompt;
                result.replace(QStringLiteral("${SYSTEM_PROMPT}"), jsonEscape(sys));
            }
            if (t.contains(QStringLiteral("${MESSAGES}"))) {
                QString sb = "[";
                for (int i = 0; i < messages->size(); i++) {
                    if (i > 0) sb += ",";
                    const ChatMessage &m = (*messages)[i];
                    sb += "{\"role\":\"" + jsonEscape(m.role) + "\",\"content\":\"" + jsonEscape(m.content) + "\"}";
                }
                sb += "]";
                result.replace(QStringLiteral("${MESSAGES}"), sb);
            }
            if (t.contains(QStringLiteral("${MESSAGES_NO_SYSTEM}"))) {
                QString sb = "[";
                bool first = true;
                for (const ChatMessage &m : *messages) {
                    if (m.role == "system") continue;
                    if (!first) sb += ",";
                    sb += "{\"role\":\"" + jsonEscape(m.role) + "\",\"content\":\"" + jsonEscape(m.content) + "\"}";
                    first = false;
                }
                sb += "]";
                result.replace(QStringLiteral("${MESSAGES_NO_SYSTEM}"), sb);
            }
        }
        return result;
    }

    QList<QPair<QString, QString>> getHeaders(const Section &cfg, const QString &authToken, const QString &model,
                                              const QString &prompt_, const QList<ChatMessage> *messages,
                                              const QString &systemPrompt = QString()) const {
        QList<QPair<QString, QString>> out;
        for (const auto &h : cfg.headers())
            out.append({h.first, substituteVars(h.second, authToken, model, prompt_, messages, systemPrompt)});
        return out;
    }

    HttpResponse send(const HttpRequest &req, CancelToken cancel) const {
        HttpResponse r = http->send(req, cancel);
        if (!r.error.isEmpty()) throw LLMError(r.error);
        return r;
    }

    QString resolveAuthToken(const QString &raw, CancelToken cancel) {
        if (!auth.present) return raw;

        if (hasCachedToken && QDateTime::currentMSecsSinceEpoch() < (tokenExpiryTime - 60000))
            return cachedAccessToken;

        const Opt tokenUri = auth.str("TokenURI");
        if (!tokenUri || isBlank(*tokenUri)) return raw;

        const QString method = auth.str("Method").value_or(QStringLiteral("POST"));

        Opt bodyT = auth.str("Body");
        QString body;
        if (bodyT) body = bodyT->replace(QStringLiteral("${AUTH_TOKEN}"), raw);

        HttpRequest req;
        req.url = parseUrl(*tokenUri);
        req.timeoutMs = 15000;
        req.connectTimeoutMs = 10000;   // Java: token exchange connectTimeout 10 s
        for (const auto &h : auth.headers()) {
            QString v = h.second;
            v.replace(QStringLiteral("${AUTH_TOKEN}"), raw);
            req.headers.append(hdr(h.first, v));
        }
        if (method.compare("POST", Qt::CaseInsensitive) == 0) {
            req.method = "POST";
            req.body = toBytes(body);
        } else {
            req.method = "GET";
        }

        const HttpResponse resp = send(req, cancel);
        if (resp.status != 200) {
            throw LLMError(QStringLiteral("Auth token exchange failed (HTTP %1): %2")
                               .arg(resp.status).arg(snippet(resp.body, 200)));
        }

        const Section responseConfig = auth.sub("Response");
        if (!responseConfig.present) throw LLMError("Auth section missing Response configuration");

        const Opt tokenPath = responseConfig.str("TokenPath");
        if (!tokenPath || isBlank(*tokenPath)) throw LLMError("Auth section missing Response.TokenPath");

        const QString respBody = QString::fromUtf8(resp.body);
        const Opt token = evaluateJsonPath(respBody, *tokenPath);
        if (!token || isBlank(*token)) throw LLMError("Failed to extract token from auth response");

        cachedAccessToken = *token;
        hasCachedToken = true;

        const Opt expiresInPath = responseConfig.str("ExpiresInPath");
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (expiresInPath && !isBlank(*expiresInPath)) {
            const Opt expiresStr = evaluateJsonPath(respBody, *expiresInPath);
            if (expiresStr) {
                bool ok = false;
                const qint64 expiresIn = jtrim(*expiresStr).toLongLong(&ok);
                if (ok) {
                    // > 1e9: epoch seconds; otherwise a duration in seconds
                    if (expiresIn > 1000000000LL) tokenExpiryTime = expiresIn * 1000;
                    else tokenExpiryTime = now + expiresIn * 1000;
                } else {
                    tokenExpiryTime = now + 50 * 60 * 1000;
                }
            }
        } else {
            tokenExpiryTime = now + 50 * 60 * 1000;  // assume valid for 50 minutes
        }
        return cachedAccessToken;
    }
};

// ---- Public API ---------------------------------------------------------------------------

GenericVendorConfig::GenericVendorConfig(std::shared_ptr<HttpClient> http) : d(std::make_shared<Impl>()) {
    initGenericResources();
    d->http = http ? std::move(http) : makeDefaultHttpClient();
    load();
}

QString GenericVendorConfig::defaultYaml() {
    initGenericResources();
    QFile f(QStringLiteral(":/generic_vendor.yml"));
    if (f.open(QIODevice::ReadOnly)) return QString::fromUtf8(f.readAll());
    return QStringLiteral("# Generic LLM Vendor Configuration\n# See documentation for setup instructions.\n");
}

QString GenericVendorConfig::loadYamlString() {
    const QString path = configPath();
    if (QFileInfo::exists(path)) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) return QString::fromUtf8(f.readAll());
        return defaultYaml();
    }
    return defaultYaml();
}

bool GenericVendorConfig::saveYamlString(const QString &yaml) {
    return ConfigPaths::writeString(configPath(), yaml);
}

GenericVendorConfig::TrustStoreSettings GenericVendorConfig::trustStoreSettings() {
    TrustStoreSettings s;
    try {
        const YAML::Node root = YAML::Load(loadYamlString().toUtf8().toStdString());
        if (root.IsNull() || !root.IsMap()) return {};
        const YAML::Node ts = static_cast<const YAML::Node &>(root)["TrustStore"];
        if (!ts.IsDefined() || !ts.IsMap()) return {};
        auto get = [&](const char *k) -> Opt {
            const YAML::Node v = static_cast<const YAML::Node &>(ts)[k];
            if (!v.IsDefined() || v.IsNull() || !v.IsScalar()) return std::nullopt;
            return fromStd(v.Scalar());
        };
        const Opt path = get("Path");
        if (!path || isBlank(*path)) return {};
        s.path = *path;
        if (s.path.startsWith('~')) s.path = ConfigPaths::homeDir() + s.path.mid(1);
        s.password = get("Password").value_or(QString());
        if (isBlank(s.password)) s.password.clear();   // Java: isBlank() password means none
        s.type = get("Type").value_or(QStringLiteral("JKS"));
    } catch (...) {
        return {};
    }
    return s;
}

namespace {
std::mutex &trustErrMutex() { static std::mutex m; return m; }
QString &trustErr() { static QString e; return e; }
void setTrustError(const QString &e) { std::lock_guard<std::mutex> l(trustErrMutex()); trustErr() = e; }

/// Java: an unusable javax.net.ssl.trustStore makes every HTTPS handshake fail. Install an empty CA set.
void installEmptyTrust() {
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setCaCertificates({});
    QSslConfiguration::setDefaultConfiguration(cfg);
}
}  // namespace

QString GenericVendorConfig::lastTrustStoreError() {
    std::lock_guard<std::mutex> l(trustErrMutex());
    return trustErr();
}

bool GenericVendorConfig::applyTrustStore() {
    setTrustError(QString());
    try {
        const TrustStoreSettings s = trustStoreSettings();
        if (!s.isSet()) return false;
        if (!QFileInfo::exists(s.path)) return false;   // Java ignores a missing file
        const TrustStore::Result r = TrustStore::load(s.path, s.password, s.type);
        if (!r.ok() || r.certificates.isEmpty()) {
            // Fail closed like Java: every HTTPS request now fails instead of using the system roots.
            setTrustError(!r.ok() ? r.error : QStringLiteral("Trust store %1 contains no certificates").arg(s.path));
            installEmptyTrust();
            return false;
        }
        return TrustStore::installAsDefault(r.certificates);
    } catch (...) {
        return false;
    }
}

void GenericVendorConfig::load() {
    const QString yamlContent = loadYamlString();
    try {
        const YAML::Node root = YAML::Load(yamlContent.toUtf8().toStdString());
        if (root.IsNull() || !root.IsDefined()) return;  // Java: root == null leaves sections untouched
        if (!root.IsMap()) throw std::runtime_error("ClassCastException");
        Section p = sectionOf(root, "Prompt");
        Section m = sectionOf(root, "Models");
        Section a = sectionOf(root, "Auth");
        Section e = sectionOf(root, "Embedding");
        d->prompt = p; d->models = m; d->auth = a; d->embedding = e;
    } catch (...) {
        d->prompt = d->models = d->auth = d->embedding = Section();
    }
}

bool GenericVendorConfig::isValid() const { return d->prompt.present; }

QString GenericVendorConfig::embeddingUri() const {
    if (!d->embedding.present) return QString();
    const Opt v = d->embedding.str("URI");
    return v ? jtrim(*v) : QString();
}

QString GenericVendorConfig::embeddingModel() const {
    if (!d->embedding.present) return QString();
    const Opt v = d->embedding.str("Model");
    return v ? jtrim(*v) : QString();
}

bool GenericVendorConfig::hasEmbeddingConfig() const {
    if (!d->embedding.present) return false;
    return !isBlank(embeddingUri()) && !isBlank(embeddingModel());
}

QString GenericVendorConfig::conversationMode() const {
    if (!d->prompt.present) return QStringLiteral("single-shot");
    const Opt mode = d->prompt.str("ConversationMode");
    if (mode) return jtrim(*mode).toLower();
    return QStringLiteral("single-shot");
}

void GenericVendorConfig::resetGuid() { d->guid = QUuid::createUuid().toString(QUuid::WithoutBraces); }
QString GenericVendorConfig::guid() const { return d->guid; }

QString GenericVendorConfig::callPrompt(const QString &authToken, const QString &model, const QString &prompt,
                                        const QList<ChatMessage> &messages, const QString &systemPrompt,
                                        CancelToken cancel) {
    if (!d->prompt.present) throw LLMError("Generic vendor not configured. Use Configure... in Preferences.");

    const QString token = d->resolveAuthToken(authToken, cancel);

    const QString uri = d->substituteVars(d->prompt.str("URI"), token, model, prompt, &messages, systemPrompt);
    const QString method = d->prompt.str("Method").value_or(QStringLiteral("POST"));
    const auto headers = d->getHeaders(d->prompt, token, model, prompt, &messages, systemPrompt);
    const QString body = d->substituteVars(d->prompt.str("Body"), token, model, prompt, &messages, systemPrompt);

    HttpRequest req;
    req.url = parseUrl(uri);
    req.timeoutMs = 1200 * 1000;
    for (const auto &h : headers) req.headers.append(hdr(h.first, h.second));
    if (method.compare("POST", Qt::CaseInsensitive) == 0) {
        req.method = "POST";
        req.body = toBytes(body);
    } else {
        req.method = "GET";
    }

    const HttpResponse resp = d->send(req, cancel);
    if (resp.status != 200)
        throw LLMError(QStringLiteral("HTTP %1: %2").arg(resp.status).arg(snippet(resp.body, 300)));

    const QString respBody = QString::fromUtf8(resp.body);
    const Section responseConfig = d->prompt.sub("Response");
    if (!responseConfig.present) throw LLMError("No Response section in Generic vendor config");
    const Opt contentPath = responseConfig.str("ContentPath");
    if (!contentPath || isBlank(*contentPath)) return respBody;

    const Opt out = evaluateJsonPath(respBody, *contentPath);
    if (!out) return QString();                           // Java null
    return out->isNull() ? QString(QLatin1String("")) : *out;  // "" stays distinguishable from null
}

QStringList GenericVendorConfig::fetchModels(const QString &authToken) {
    QStringList result;
    if (!d->models.present) return result;
    try {
        const QString token = d->resolveAuthToken(authToken, nullptr);
        const QString uri = d->substituteVars(d->models.str("URI"), token, QString(), QString(), nullptr);
        const QString method = d->models.str("Method").value_or(QStringLiteral("GET"));
        const auto headers = d->getHeaders(d->models, token, QString(), QString(), nullptr);

        HttpRequest req;
        req.url = parseUrl(uri);
        req.timeoutMs = 15000;
        req.connectTimeoutMs = 10000;   // Java: models connectTimeout 10 s
        for (const auto &h : headers) req.headers.append(hdr(h.first, h.second));
        if (method.compare("POST", Qt::CaseInsensitive) == 0) {
            req.method = "POST";
            req.body = toBytes(d->substituteVars(d->models.str("Body"), token, QString(), QString(), nullptr));
        } else {
            req.method = "GET";
        }

        const HttpResponse resp = d->send(req, nullptr);
        if (resp.status != 200) return result;

        const Section responseConfig = d->models.sub("Response");
        if (!responseConfig.present) return result;
        const Opt listPath = responseConfig.str("ListPath");
        const QString idField = responseConfig.str("IdField").value_or(QStringLiteral("id"));

        const QString body = jtrim(QString::fromUtf8(resp.body));
        Opt arrayJson;
        if (!listPath || isBlank(*listPath)) arrayJson = body;
        else arrayJson = evaluateJsonPath(body, *listPath);

        if (arrayJson && jtrim(*arrayJson).startsWith('[')) {
            const QRegularExpression re("\"" + QRegularExpression::escape(idField) + "\"\\s*:\\s*\"([^\"]+)\"");
            QRegularExpressionMatchIterator it = re.globalMatch(*arrayJson);
            while (it.hasNext()) result << it.next().captured(1);
        }
    } catch (...) {
        // empty list on any failure
    }
    return result;
}

}  // namespace aichat
