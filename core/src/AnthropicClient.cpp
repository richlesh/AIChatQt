// (c) 2026 Glowing Cat Software
#include "aichat/AnthropicClient.h"

#include "aichat/JsonUtil.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace aichat {
namespace {

QPair<QByteArray, QByteArray> hdr(const QByteArray &n, const QByteArray &v) { return {n, v}; }

bool parseObject(const QString &text, QJsonObject &out) {
    QJsonParseError err;
    const QJsonDocument d = QJsonDocument::fromJson(text.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !d.isObject()) return false;
    out = d.object();
    return true;
}

}  // namespace

AnthropicClient::AnthropicClient(QString apiKey, QString model, QString baseUrl,
                                 std::shared_ptr<HttpClient> http, int timeoutMs)
    : m_apiKey(std::move(apiKey)), m_model(std::move(model)),
      m_baseUrl(baseUrl.isEmpty() ? QString("https://api.anthropic.com/v1") : std::move(baseUrl)),
      m_http(http ? std::move(http) : makeDefaultHttpClient()), m_timeoutMs(timeoutMs) {}

HttpResponse AnthropicClient::send(const QString &method, const QString &path, const QByteArray &body) {
    HttpRequest req;
    req.method = method;
    req.url = QUrl(m_baseUrl + path);
    if (method == "POST") req.headers.append(hdr("Content-Type", "application/json"));
    req.headers.append(hdr("x-api-key", m_apiKey.toUtf8()));
    req.headers.append(hdr("anthropic-version", "2023-06-01"));
    req.body = body;
    req.timeoutMs = m_timeoutMs;
    HttpResponse resp = m_http->send(req, m_cancel);
    if (!resp.error.isEmpty()) throw LLMError(resp.error);
    return resp;
}

QString AnthropicClient::chat(const QList<ChatMessage> &messages, const QString &) {
    QString body = "{\"model\":\"" + m_model + "\",\"max_tokens\":128000,";
    QString sys;
    for (const ChatMessage &m : messages) {
        if (m.role == "system") { sys = m.content; break; }
    }
    // System prompt goes out as a content block with a cache_control breakpoint (only when non-empty).
    if (sys.isEmpty()) {
        body += "\"system\":" + JsonUtil::jsonString(sys) + ",\"messages\":[";
    } else {
        body += "\"system\":[{\"type\":\"text\",\"text\":" + JsonUtil::jsonString(sys)
                + ",\"cache_control\":{\"type\":\"ephemeral\"}}],\"messages\":[";
    }
    bool first = true;
    for (const ChatMessage &m : messages) {
        if (m.role == "system") continue;
        if (!first) body += ",";
        body += "{\"role\":\"" + m.role + "\",\"content\":" + JsonUtil::jsonString(m.content) + "}";
        first = false;
    }
    body += "]}";

    const HttpResponse resp = send("POST", "/messages", body.toUtf8());
    const QString respBody = QString::fromUtf8(resp.body);
    QString content;
    if (!JsonUtil::extractJsonValue(respBody, "text", content))
        throw LLMError("Unexpected response: " + JsonUtil::snippet(respBody));
    return content;
}

AgentReply AnthropicClient::chatWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                                          const QList<ToolSpec> &tools) {
    QJsonObject body;
    body["model"] = m_model;
    body["max_tokens"] = 128000;
    if (!systemPrompt.isEmpty()) {
        body["system"] = QJsonArray{QJsonObject{{"type", "text"}, {"text", systemPrompt},
                                                {"cache_control", QJsonObject{{"type", "ephemeral"}}}}};
    }
    QJsonArray msgs;
    QJsonArray pendingResults;
    bool hasPending = false;   // consecutive tool results go in one user message
    auto flush = [&] {
        if (!hasPending) return;
        msgs.append(QJsonObject{{"role", "user"}, {"content", pendingResults}});
        pendingResults = QJsonArray();
        hasPending = false;
    };
    for (const AgentMessage &m : messages) {
        if (m.role == "tool") {
            hasPending = true;
            pendingResults.append(QJsonObject{{"type", "tool_result"}, {"tool_use_id", m.toolCallId}, {"content", m.text}});
            continue;
        }
        flush();
        QJsonObject o;
        o["role"] = m.role;
        if (m.role == "assistant" && !m.toolCalls.isEmpty()) {
            QJsonArray content;
            if (!m.text.trimmed().isEmpty()) content.append(QJsonObject{{"type", "text"}, {"text", m.text}});
            for (const ToolCall &tc : m.toolCalls) {
                QJsonObject input;
                QJsonObject parsed;
                if (parseObject(tc.argumentsJson, parsed)) input = parsed;
                content.append(QJsonObject{{"type", "tool_use"}, {"id", tc.id}, {"name", tc.name}, {"input", input}});
            }
            o["content"] = content;
        } else {
            o["content"] = m.text;
        }
        msgs.append(o);
    }
    flush();
    body["messages"] = msgs;
    QJsonArray toolArr;
    for (const ToolSpec &t : tools) {
        toolArr.append(QJsonObject{{"name", t.name}, {"description", t.description}, {"input_schema", t.parameters}});
    }
    if (!toolArr.isEmpty()) body["tools"] = toolArr;

    const HttpResponse resp = send("POST", "/messages", QJsonDocument(body).toJson(QJsonDocument::Compact));
    const QString respBody = QString::fromUtf8(resp.body);
    const QString snip = JsonUtil::snippet(respBody);
    if (resp.status != 200) throw LLMError(QString("HTTP %1: %2").arg(resp.status).arg(snip));
    QJsonObject root;
    if (!parseObject(respBody, root)) throw LLMError("Unexpected response: " + snip);
    if (!root["content"].isArray()) throw LLMError("Unexpected response: " + snip);
    AgentReply reply;
    for (const QJsonValue &el : root["content"].toArray()) {
        const QJsonObject block = el.toObject();
        const QString type = block["type"].toString();
        if (type == "text") {
            if (!reply.text.isEmpty()) reply.text += "\n";
            reply.text += block["text"].toString();
        } else if (type == "tool_use") {
            reply.toolCalls.append({block["id"].toString(), block["name"].toString(),
                                    block.contains("input") ? JsonUtil::toCompact(block["input"]) : QString("{}")});
        }
    }
    return reply;
}

QStringList AnthropicClient::listModels() {
    try {
        const HttpResponse resp = send("GET", "/models?limit=1000", {});
        if (!resp.ok()) return {};
        QJsonObject root;
        if (!parseObject(QString::fromUtf8(resp.body), root)) return {};
        QStringList out;
        for (const QJsonValue &v : root["data"].toArray()) {
            const QString id = v.toObject()["id"].toString();
            if (!id.isEmpty()) out << id;
        }
        return out;
    } catch (...) {
        return {};
    }
}

}  // namespace aichat
