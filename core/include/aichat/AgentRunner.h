#pragma once
// (c) 2026 Glowing Cat Software
#include "aichat/AgentTools.h"
#include "aichat/LLMClient.h"

#include <QSet>
#include <QString>
#include <memory>

namespace aichat {

enum class ToolDecision { Allow, Always, Deny };

/// What a GUI needs to render one tool call card.
struct ToolRequest {
    ToolCall call;
    ToolSpec spec;             // the matching spec (name only, if the model invented a tool)
    QString description;       // AgentTools::describeArguments()
    bool awaitingApproval = false;  // true: the return value of onToolRequested decides
};

/// Callbacks of the agent loop. All are invoked on the thread that calls AgentRunner::run().
/// A GUI marshals them to its own thread; onToolRequested may block until the user decides.
class AgentObserver {
public:
    virtual ~AgentObserver() = default;
    /// Called for every tool call before it runs. The result matters only if awaitingApproval.
    /// The default denies, so an observer that ignores approvals can never run a write or command.
    virtual ToolDecision onToolRequested(const ToolRequest &request) {
        Q_UNUSED(request);
        return ToolDecision::Deny;
    }
    /// Intermediate assistant text that accompanied tool calls.
    virtual void onAssistantText(const QString &text) { Q_UNUSED(text); }
    /// A tool finished (denied == true: it never ran and `result` is the denial text).
    virtual void onToolResult(const ToolCall &call, const QString &result, bool denied) {
        Q_UNUSED(call); Q_UNUSED(result); Q_UNUSED(denied);
    }
    /// Informational assistant-style notice (for example "model doesn't support tools").
    virtual void onNotice(const QString &text) { Q_UNUSED(text); }
};

struct AgentRunResult {
    QString text;
    bool cancelled = false;
};

/// The tool-calling loop (port of AIChatPanel.runAgent). One runner per chat session: it keeps
/// the per-session "Always" approvals and the tools-unsupported flag. Synchronous; run it on a
/// worker thread. LLMError and ToolsUnsupportedError (after the first step) propagate.
class AgentRunner {
public:
    static constexpr int kMaxAgentSteps = 25;

    AgentRunner(std::shared_ptr<LLMClient> client, std::shared_ptr<AgentTools> tools, QString systemPrompt);

    /// Whether the next request should offer tools.
    bool useTools() const { return m_client->supportsTools() && !m_toolsUnsupported; }

    /// `outbound`: the chat history (user/assistant entries are sent as agent messages).
    AgentRunResult run(const QList<ChatMessage> &outbound, AgentObserver &observer, CancelToken cancel = nullptr);

    bool toolsUnsupported() const { return m_toolsUnsupported; }
    void resetToolsUnsupported() { m_toolsUnsupported = false; }
    bool isAlwaysAllowed(const QString &tool) const { return m_always.contains(tool); }
    void clearAlwaysAllowed() { m_always.clear(); }
    void setSystemPrompt(const QString &p) { m_systemPrompt = p; }

    /// Per-turn instructions describing the agent tools and the working folder (Java agentNote).
    static QString agentNote(const QString &workDir);

    static QString toolsUnsupportedText();
    static QString maxStepsText();
    static QString deniedResultText();

private:
    std::shared_ptr<LLMClient> m_client;
    std::shared_ptr<AgentTools> m_tools;
    QString m_systemPrompt;
    QSet<QString> m_always;
    bool m_toolsUnsupported = false;
};

}  // namespace aichat
