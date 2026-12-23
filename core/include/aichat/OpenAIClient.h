#pragma once
// (c) 2026 Glowing Cat Software
#include "aichat/LLMClient.h"

#include <atomic>
#include <memory>

namespace aichat {

/// LLMClient for OpenAI-compatible APIs (OpenAI, DeepSeek, Groq, Ollama, ...). Port of OpenAIClient.java.
class OpenAIClient : public LLMClient {
public:
    /// timeoutMs: per-request timeout (Java default 600 s; the factory uses 1200 s).
    OpenAIClient(QString baseUrl, QString apiKey, QString model, int timeoutMs = 600000,
                 std::shared_ptr<HttpClient> http = nullptr);

    QString chat(const QList<ChatMessage> &messages, const QString &systemPrompt) override;
    bool supportsTools() const override { return true; }
    AgentReply chatWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                             const QList<ToolSpec> &tools) override;
    /// GET {baseUrl}/models, returns data[].id; empty on any failure. (Not in the Java client.)
    QStringList listModels() override;

    /// Send agent requests to the Responses API (/responses) instead of Chat Completions.
    OpenAIClient &withResponsesApi(bool enabled) { m_useResponsesApi = enabled; return *this; }
    bool usesResponsesApi() const { return m_useResponsesApi; }

private:
    AgentReply chatCompletionsWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                                        const QList<ToolSpec> &tools);
    AgentReply responsesWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                                  const QList<ToolSpec> &tools);
    HttpResponse post(const QString &path, const QByteArray &body);

    QString m_baseUrl, m_apiKey, m_model;
    int m_timeoutMs;
    std::shared_ptr<HttpClient> m_http;
    std::atomic_bool m_useResponsesApi{false};
};

}  // namespace aichat
