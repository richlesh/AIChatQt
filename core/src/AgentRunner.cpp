// (c) 2026 Glowing Cat Software
#include "aichat/AgentRunner.h"

namespace aichat {

namespace {
bool isCancelled(const CancelToken &c) { return c && c->load(); }
}  // namespace

AgentRunner::AgentRunner(std::shared_ptr<LLMClient> client, std::shared_ptr<AgentTools> tools,
                         QString systemPrompt)
    : m_client(std::move(client)), m_tools(std::move(tools)), m_systemPrompt(std::move(systemPrompt)) {}

// English text in one place so i18n can be added later (AIChatMessages.properties).
QString AgentRunner::toolsUnsupportedText() {
    return QStringLiteral(
        "This model doesn't support tools, so it is answering without web search, files or commands.");
}
QString AgentRunner::maxStepsText() {
    return QStringLiteral("Stopped after %1 tool steps without a final answer.").arg(kMaxAgentSteps);
}
QString AgentRunner::deniedResultText() { return QStringLiteral("The user denied this tool call."); }

QString AgentRunner::agentNote(const QString &workDir) {
    QString sb = "Agent tools: you can call tools to search the web, fetch web pages";
    if (!workDir.isEmpty()) {
        sb += ", list, read and write files, and run shell commands. File paths are relative to the working folder "
              + workDir + ", and commands run there. Files outside this folder cannot be accessed.";
    } else {
        sb += ". No working folder is set, so file and command tools are unavailable.";
    }
    sb += " The user approves each file write and command, and may deny it."
          " To change the current document, use the change format described above instead of write_file."
          " Use tools only when they help answer the request.";
    return sb;
}

AgentRunResult AgentRunner::run(const QList<ChatMessage> &outbound, AgentObserver &observer, CancelToken cancel) {
    if (cancel) m_client->setCancelToken(cancel);
    const QList<ToolSpec> specs = m_tools->specs();
    QList<AgentMessage> conv;
    for (const ChatMessage &m : outbound) {
        if (m.role == "user") conv.append(AgentMessage::user(m.content));
        else if (m.role == "assistant") conv.append(AgentMessage::assistant(m.content, {}));
    }

    const auto cancelled = [] { AgentRunResult r; r.cancelled = true; return r; };

    for (int step = 0; step < kMaxAgentSteps; ++step) {
        if (isCancelled(cancel)) return cancelled();
        AgentReply reply;
        try {
            reply = m_client->chatWithTools(m_systemPrompt, conv, specs);
        } catch (const ToolsUnsupportedError &) {
            if (step > 0) throw;
            // The model can't use tools: answer without them from now on.
            m_toolsUnsupported = true;
            observer.onNotice(toolsUnsupportedText());
            AgentRunResult r;
            r.text = m_client->chat(outbound, m_systemPrompt);
            return r;
        }
        if (isCancelled(cancel)) return cancelled();
        if (!reply.hasToolCalls()) {
            AgentRunResult r;
            r.text = reply.text;
            return r;
        }

        conv.append(AgentMessage::assistant(reply.text, reply.toolCalls));
        if (!reply.text.trimmed().isEmpty()) observer.onAssistantText(reply.text);

        for (const ToolCall &call : reply.toolCalls) {
            if (isCancelled(cancel)) return cancelled();
            const bool ask = AgentTools::needsApproval(call.name) && !m_always.contains(call.name);

            ToolRequest req;
            req.call = call;
            req.spec.name = call.name;
            for (const ToolSpec &s : specs)
                if (s.name == call.name) { req.spec = s; break; }
            req.description = AgentTools::describeArguments(call.name, call.argumentsJson);
            req.awaitingApproval = ask;
            const ToolDecision decision = observer.onToolRequested(req);
            if (isCancelled(cancel)) return cancelled();

            bool approved = true;
            if (ask) {
                if (decision == ToolDecision::Always) m_always.insert(call.name);
                approved = decision != ToolDecision::Deny;
            }

            QString result;
            if (approved) {
                result = m_tools->execute(call.name, call.argumentsJson, cancel);
                if (isCancelled(cancel)) return cancelled();
                observer.onToolResult(call, result, false);
            } else {
                result = deniedResultText();
                observer.onToolResult(call, result, true);
            }
            conv.append(AgentMessage::toolResult(call.id, result));
        }
    }
    AgentRunResult r;
    r.text = maxStepsText();
    return r;
}

}  // namespace aichat
