#pragma once
// (c) 2026 Glowing Cat Software
#include "aichat/LLMClient.h"

#include <memory>

namespace aichat {

/// LLMClient for the Anthropic Messages API. Port of AnthropicClient.java.
class AnthropicClient : public LLMClient {
public:
    /// baseUrl: the registry's Anthropic base URL (Java falls back to https://api.anthropic.com/v1).
    AnthropicClient(QString apiKey, QString model, QString baseUrl = "https://api.anthropic.com/v1",
                    std::shared_ptr<HttpClient> http = nullptr, int timeoutMs = 1200000);

    QString chat(const QList<ChatMessage> &messages, const QString &systemPrompt) override;
    bool supportsTools() const override { return true; }
    AgentReply chatWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                             const QList<ToolSpec> &tools) override;
    /// GET {baseUrl}/models, returns data[].id; empty on any failure. (Not in the Java client.)
    QStringList listModels() override;

private:
    HttpResponse send(const QString &method, const QString &path, const QByteArray &body);

    QString m_apiKey, m_model, m_baseUrl;
    std::shared_ptr<HttpClient> m_http;
    int m_timeoutMs;
};

}  // namespace aichat
