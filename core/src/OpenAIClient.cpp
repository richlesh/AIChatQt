// (c) 2026 Glowing Cat Software
#include "aichat/OpenAIClient.h"

#include "aichat/JsonUtil.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace aichat {
namespace {

QPair<QByteArray, QByteArray> hdr(const QByteArray &n, const QByteArray &v) { return {n, v}; }

QString generatedCallId(int n) {
    return QString("call_%1_%2").arg(QDateTime::currentMSecsSinceEpoch() * 1000000LL).arg(n);
}

QByteArray toBytes(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

bool parseObject(const QString &text, QJsonObject &out) {
    QJsonParseError err;
    const QJsonDocument d = QJsonDocument::fromJson(text.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !d.isObject()) return false;
    out = d.object();
    return true;
}

}  // namespace

OpenAIClient::OpenAIClient(QString baseUrl, QString apiKey, QString model, int timeoutMs,
                           std::shared_ptr<HttpClient> http)
    : m_baseUrl(std::move(baseUrl)), m_apiKey(std::move(apiKey)), m_model(std::move(model)),
      m_timeoutMs(timeoutMs), m_http(http ? std::move(http) : makeDefaultHttpClient()) {}

HttpResponse OpenAIClient::post(const QString &path, const QByteArray &body) {
    HttpRequest req;
    req.method = "POST";
    req.url = QUrl(m_baseUrl + path);
    req.headers.append(hdr("Content-Type", "application/json"));
    if (!m_apiKey.isEmpty()) req.headers.append(hdr("Authorization", ("Bearer " + m_apiKey).toUtf8()));
    req.body = body;
    req.timeoutMs = m_timeoutMs;
    HttpResponse resp = m_http->send(req, m_cancel);
    if (!resp.error.isEmpty()) throw LLMError(resp.error);
    return resp;
}

QString OpenAIClient::chat(const QList<ChatMessage> &messages, const QString &) {
    // Built by hand exactly like the Java client (the system prompt is expected inside messages).
    QString body = "{\"model\":\"" + m_model + "\",\"max_completion_tokens\":128000,\"messages\":[";
    for (int i = 0; i < messages.size(); i++) {
        if (i > 0) body += ",";
        body += "{\"role\":\"" + messages[i].role + "\",\"content\":" + JsonUtil::jsonString(messages[i].content) + "}";
    }
    body += "]}";

    const HttpResponse resp = post("/chat/completions", body.toUtf8());
    const QString respBody = QString::fromUtf8(resp.body);
    QString content;
    if (!JsonUtil::extractJsonValue(respBody, "content", content))
        throw LLMError("Unexpected response: " + JsonUtil::snippet(respBody));
    return content;
}

AgentReply OpenAIClient::chatWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                                       const QList<ToolSpec> &tools) {
    if (m_useResponsesApi) return responsesWithTools(systemPrompt, messages, tools);
    // chatCompletionsWithTools switches to the Responses API (permanently) if the server says tools need it.
    return chatCompletionsWithTools(systemPrompt, messages, tools);
}

AgentReply OpenAIClient::chatCompletionsWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                                                  const QList<ToolSpec> &tools) {
    QJsonObject body;
    body["model"] = m_model;
    body["max_completion_tokens"] = 128000;
    QJsonArray msgs;
    if (!systemPrompt.isEmpty()) msgs.append(QJsonObject{{"role", "system"}, {"content", systemPrompt}});
    for (const AgentMessage &m : messages) {
        QJsonObject o;
        if (m.role == "tool") {
            o["role"] = "tool";
            o["tool_call_id"] = m.toolCallId;
            o["content"] = m.text;
        } else if (m.role == "assistant") {
            o["role"] = "assistant";
            if (!m.text.isEmpty()) o["content"] = m.text;
            else o["content"] = QJsonValue(QJsonValue::Null);
            if (!m.toolCalls.isEmpty()) {
                QJsonArray calls;
                for (const ToolCall &tc : m.toolCalls) {
                    calls.append(QJsonObject{{"id", tc.id}, {"type", "function"},
                                             {"function", QJsonObject{{"name", tc.name}, {"arguments", tc.argumentsJson}}}});
                }
                o["tool_calls"] = calls;
            }
        } else {
            o["role"] = m.role;
            o["content"] = m.text;
        }
        msgs.append(o);
    }
    body["messages"] = msgs;
    QJsonArray toolArr;
    for (const ToolSpec &t : tools) {
        toolArr.append(QJsonObject{{"type", "function"},
                                   {"function", QJsonObject{{"name", t.name}, {"description", t.description},
                                                            {"parameters", t.parameters}}}});
    }
    if (!toolArr.isEmpty()) body["tools"] = toolArr;

    const HttpResponse resp = post("/chat/completions", toBytes(body));
    const QString respBody = QString::fromUtf8(resp.body);
    const QString snip = JsonUtil::snippet(respBody);
    if (resp.status != 200) {
        const QString lower = respBody.toLower();
        if (lower.contains("/v1/responses") || lower.contains("use /responses")) {
            m_useResponsesApi = true;
            return responsesWithTools(systemPrompt, messages, tools);
        }
        if (lower.contains("does not support tools") || lower.contains("tools are not supported")
            || lower.contains("tool use is not supported") || lower.contains("does not support function")) {
            throw ToolsUnsupportedError(snip);
        }
        throw LLMError(QString("HTTP %1: %2").arg(resp.status).arg(snip));
    }
    QJsonObject root;
    if (!parseObject(respBody, root)) throw LLMError("Unexpected response: " + snip);
    if (root.contains("error")) throw LLMError("Error: " + JsonUtil::toCompact(root["error"]));
    const QJsonArray choices = root["choices"].toArray();
    if (choices.isEmpty()) throw LLMError("Unexpected response: " + snip);
    const QJsonObject message = choices.at(0).toObject()["message"].toObject();
    AgentReply reply;
    const QJsonValue content = message["content"];
    reply.text = content.isString() ? content.toString() : QString();
    if (message["tool_calls"].isArray()) {
        int n = 0;
        for (const QJsonValue &el : message["tool_calls"].toArray()) {
            const QJsonObject call = el.toObject();
            if (!call["function"].isObject()) continue;
            const QJsonObject fn = call["function"].toObject();
            const QString id = call["id"].isString() ? call["id"].toString() : generatedCallId(n++);
            const QJsonValue args = fn["arguments"];
            // Arguments are a JSON string per the spec; some servers send an object.
            QString argsJson;
            if (args.isUndefined() || args.isNull()) argsJson = "{}";
            else if (args.isString()) argsJson = args.toString();
            else argsJson = JsonUtil::toCompact(args);
            reply.toolCalls.append({id, fn["name"].toString(), argsJson});
        }
    }
    return reply;
}

AgentReply OpenAIClient::responsesWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                                            const QList<ToolSpec> &tools) {
    QJsonObject body;
    body["model"] = m_model;
    body["store"] = false;
    if (!systemPrompt.isEmpty()) body["instructions"] = systemPrompt;
    QJsonArray input;
    for (const AgentMessage &m : messages) {
        if (m.role == "tool") {
            input.append(QJsonObject{{"type", "function_call_output"}, {"call_id", m.toolCallId}, {"output", m.text}});
        } else if (m.role == "assistant") {
            if (!m.text.trimmed().isEmpty()) input.append(QJsonObject{{"role", "assistant"}, {"content", m.text}});
            for (const ToolCall &tc : m.toolCalls) {
                input.append(QJsonObject{{"type", "function_call"}, {"call_id", tc.id}, {"name", tc.name},
                                         {"arguments", tc.argumentsJson.isNull() ? QString("{}") : tc.argumentsJson}});
            }
        } else {
            input.append(QJsonObject{{"role", m.role}, {"content", m.text}});
        }
    }
    body["input"] = input;
    QJsonArray toolArr;
    for (const ToolSpec &t : tools) {
        toolArr.append(QJsonObject{{"type", "function"}, {"name", t.name}, {"description", t.description},
                                   {"parameters", t.parameters}});
    }
    if (!toolArr.isEmpty()) body["tools"] = toolArr;

    const HttpResponse resp = post("/responses", toBytes(body));
    const QString respBody = QString::fromUtf8(resp.body);
    const QString snip = JsonUtil::snippet(respBody);
    if (resp.status != 200) {
        const QString lower = respBody.toLower();
        if (lower.contains("does not support tools") || lower.contains("tools are not supported")
            || lower.contains("does not support function")) {
            throw ToolsUnsupportedError(snip);
        }
        throw LLMError(QString("HTTP %1: %2").arg(resp.status).arg(snip));
    }
    QJsonObject root;
    if (!parseObject(respBody, root)) throw LLMError("Unexpected response: " + snip);
    if (root.contains("error") && !root["error"].isNull()) throw LLMError("Error: " + JsonUtil::toCompact(root["error"]));
    AgentReply reply;
    int callCount = 0;
    for (const QJsonValue &el : root["output"].toArray()) {
        if (!el.isObject()) continue;
        const QJsonObject item = el.toObject();
        const QString type = item["type"].toString();
        if (type == "message" && item["content"].isArray()) {
            for (const QJsonValue &c : item["content"].toArray()) {
                const QJsonObject part = c.toObject();
                if (part["text"].isString()) {
                    if (!reply.text.isEmpty()) reply.text += "\n";
                    reply.text += part["text"].toString();
                }
            }
        } else if (type == "function_call") {
            const QString callId = item.contains("call_id") ? item["call_id"].toString() : generatedCallId(callCount);
            const QString args = item["arguments"].isString() ? item["arguments"].toString() : QString("{}");
            reply.toolCalls.append({callId, item["name"].toString(), args});
            callCount++;
        }
        // "reasoning" items are the model's private reasoning; nothing to show
    }
    return reply;
}

QStringList OpenAIClient::listModels() {
    try {
        HttpRequest req;
        req.method = "GET";
        req.url = QUrl(m_baseUrl + "/models");
        if (!m_apiKey.isEmpty()) req.headers.append(hdr("Authorization", ("Bearer " + m_apiKey).toUtf8()));
        req.timeoutMs = m_timeoutMs;
        const HttpResponse resp = m_http->send(req, m_cancel);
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
