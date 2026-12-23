#pragma once
// (c) 2026 Glowing Cat Software
#include "aichat/AgentMessage.h"
#include "aichat/HttpClient.h"
#include "aichat/ToolSpec.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <stdexcept>

namespace aichat {

/// Any request failure. what() is the user-visible message (same text the Java version shows).
class LLMError : public std::runtime_error {
public:
    explicit LLMError(const QString &message)
        : std::runtime_error(message.toStdString()), m_message(message) {}
    QString message() const { return m_message; }
private:
    QString m_message;
};

/// The model or server rejected the request because it does not support tools.
class ToolsUnsupportedError : public LLMError {
public:
    using LLMError::LLMError;
};

/// Strategy interface for calling LLM APIs. Port of LLMClient.java. All calls block; run them on
/// a worker thread. Throw LLMError / ToolsUnsupportedError on failure.
class LLMClient {
public:
    virtual ~LLMClient() = default;

    virtual QString chat(const QList<ChatMessage> &messages, const QString &systemPrompt) = 0;

    virtual bool supportsTools() const { return false; }

    virtual AgentReply chatWithTools(const QString &systemPrompt, const QList<AgentMessage> &messages,
                                     const QList<ToolSpec> &tools) {
        Q_UNUSED(systemPrompt); Q_UNUSED(messages); Q_UNUSED(tools);
        throw ToolsUnsupportedError("This AI vendor does not support tools.");
    }

    /// Vendor model list; empty if unsupported or on failure.
    virtual QStringList listModels() { return {}; }

    /// Token checked by in-flight requests so the UI can cancel.
    void setCancelToken(CancelToken token) { m_cancel = std::move(token); }
    CancelToken cancelToken() const { return m_cancel; }

protected:
    CancelToken m_cancel;
};

}  // namespace aichat
