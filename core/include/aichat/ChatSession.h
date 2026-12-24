// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/AgentRunner.h"
#include "aichat/ChatModel.h"
#include "aichat/LLMClient.h"
#include "aichat/Preferences.h"

#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

namespace aichat {

class DocumentRetriever;

/// The headless chat controller: everything AIChatPanel.java does except drawing. It owns
/// the transcript (entries) and the LLM history, builds each turn's context (date/time,
/// document, context providers, RAG, agent note), runs the request on a worker thread
/// (plain chat or AgentRunner), processes the response (diff proposal vs full replacement
/// vs plain answer, fence handling), and applies Accept/Reject. Port of sendMessage,
/// processResponse, acceptChanges/rejectChanges, cancelCurrentRequest, buildSystemPrompt,
/// currentWorkingDir, ensureRetrieverInitialized, writeDevFile, the prompt nag.
///
/// Lives on (and must be used from) the GUI thread; signals are emitted there too. While
/// a request runs, tool approvals arrive as toolApprovalNeeded(index) and the worker waits
/// until toolDecision(index, ...) is called. Fixed interface; Stage 3 implements it.
class ChatSession : public QObject {
    Q_OBJECT
public:
    struct Config {
        DocumentEditor *editor = nullptr;    ///< not owned; must outlive the session
        QString contentType = QStringLiteral("text");
        QString systemPrompt;                ///< base prompt (Java builder systemPrompt)
        QStringList systemPromptDocs;        ///< resource index paths appended to the system prompt
        std::shared_ptr<DocumentRetriever> retriever;  ///< optional RAG
        QList<QPair<QString, std::function<QString()>>> contextProviders;
        std::function<void()> onPromptNag;   ///< called every 10th prompt
    };

    ChatSession(Config config, std::shared_ptr<Preferences> prefs, QObject *parent = nullptr);
    ~ChatSession() override;

    const QList<ChatEntry> &entries() const;
    bool isBusy() const;           ///< a request is running ("Thinking...")
    /// "Thinking..." is shown: busy and no tool card is waiting for approval (Java pulsing = !ask).
    bool isThinking() const;
    bool isIndexing() const;       ///< RAG index is being built

    /// Send a prompt (Java sendMessage). scope: the document this message is about (null =
    /// config.editor). Returns false if ignored (empty, busy or indexing).
    bool submit(const QString &prompt, DocumentEditor *scope = nullptr);
    void cancel();
    void clear();                  ///< Clear: empty transcript and history, new Generic GUID

    void acceptChanges(int index);
    void rejectChanges(int index);
    void toolDecision(int index, ToolDecision decision);
    /// What the copy button of entry `index` copies (Java copyMarkdown).
    QString copyText(int index) const;

    void setLlmClient(std::shared_ptr<LLMClient> client);  ///< null: recreate from preferences on next send
    void refreshPreferences();                             ///< drop the client, reset toolsUnsupported; prefs object is kept (Java)
    std::shared_ptr<Preferences> preferences() const;

    /// Working folder for tools: override, else the document's folder, else null.
    QString workingDir() const;
    void setWorkingDirOverride(const QString &dir);

    /// Status line text (Java statusUpdater): "Document: N bytes ... System: N bytes  RAG: N bytes".
    QString statusText() const;
    /// Folder label text ("Folder: ..." / "Folder: none (save the document or click Set Directory)").
    QString folderText() const;

signals:
    void entriesChanged(bool scrollToBottom);
    void busyChanged(bool busy);
    void thinkingChanged(bool thinking);
    void indexingChanged(bool indexing);
    void statusChanged();
    void toolApprovalNeeded(int index);
    /// One-time, non-modal message for the user (Java showNonModalMessage).
    void notice(const QString &title, const QString &message);

public:
    struct Impl;

private:
    std::unique_ptr<Impl> d;
};

}  // namespace aichat
