#pragma once
// (c) 2026 Glowing Cat Software
#include <QList>
#include <QString>

namespace aichat {

/// A plain chat history entry (Java: Map with "role" and "content").
struct ChatMessage {
    QString role;      // "user" | "assistant" | "system"
    QString content;
};

/// A tool call requested by the model. `argumentsJson` is a JSON object string.
struct ToolCall {
    QString id;
    QString name;
    QString argumentsJson;
};

/// Vendor-neutral message in an agent (tool-calling) conversation. Port of AgentMessage.java.
/// Roles: "user", "assistant" (may carry toolCalls), "tool" (result; toolCallId links it).
struct AgentMessage {
    QString role;
    QString text;
    QList<ToolCall> toolCalls;
    QString toolCallId;

    static AgentMessage user(const QString &text) { return {"user", text, {}, {}}; }
    static AgentMessage assistant(const QString &text, const QList<ToolCall> &calls = {}) {
        return {"assistant", text, calls, {}};
    }
    static AgentMessage toolResult(const QString &toolCallId, const QString &result) {
        return {"tool", result, {}, toolCallId};
    }
};

/// The model's reply to one agent step.
struct AgentReply {
    QString text;
    QList<ToolCall> toolCalls;
    bool hasToolCalls() const { return !toolCalls.isEmpty(); }
};

}  // namespace aichat
