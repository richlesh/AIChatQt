// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/ChatHtmlRenderer.h"
#include "aichat/ChatModel.h"
#include "aichat/ChatSession.h"
#include "aichat/LLMClient.h"
#include "aichat/Preferences.h"

#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>
#include <memory>

class QWebEnginePage;

namespace aichat {
class DocumentRetriever;
}

namespace aichat::ui {

/// The Qt chat panel: Qt equivalent of AIChatPanel.java's Swing side. Hosts a ChatSession
/// (all behavior) and draws it: a QWebEngineView page (or, when WebEngine is unavailable or
/// AICHAT_NO_WEBENGINE=1 is set, a plain-text FallbackChatView), the input box, Send/Clear,
/// the status line and the working-folder row.
class AIChatPanel : public QWidget {
    Q_OBJECT
public:
    /// Port of AIChatPanel.Builder.
    class Builder {
    public:
        Builder &editor(DocumentEditor *e) { m_config.editor = e; return *this; }
        Builder &contentType(const QString &t) { m_config.contentType = t; return *this; }
        Builder &systemPrompt(const QString &p) { m_config.systemPrompt = p; return *this; }
        Builder &preferences(std::shared_ptr<Preferences> p) { m_prefs = std::move(p); return *this; }
        Builder &chatColors(const ChatColors &c) { m_colors = c; return *this; }
        Builder &llmClient(std::shared_ptr<LLMClient> c) { m_client = std::move(c); return *this; }
        Builder &onPromptNag(std::function<void()> cb) { m_nag = std::move(cb); return *this; }
        Builder &documentRetriever(std::shared_ptr<DocumentRetriever> r) { m_config.retriever = std::move(r); return *this; }
        Builder &systemPromptDocs(const QStringList &paths) { m_config.systemPromptDocs = paths; return *this; }
        Builder &contextProvider(const QString &name, std::function<QString()> supplier) {
            m_config.contextProviders.append({name, std::move(supplier)});
            return *this;
        }
        /// Returns nullptr if no editor was set. The caller owns the panel (or gives it a parent).
        AIChatPanel *build(QWidget *parent = nullptr) const;

    private:
        friend class AIChatPanel;
        ChatSession::Config m_config;
        std::shared_ptr<Preferences> m_prefs;
        ChatColors m_colors;
        std::shared_ptr<LLMClient> m_client;
        std::function<void()> m_nag;
    };

    ~AIChatPanel() override;

    ChatSession *session() const { return m_session; }
    /// False once the panel has switched to the plain-text view (AICHAT_NO_WEBENGINE or a runtime WebEngine failure).
    bool usesWebView() const { return m_usesWebView; }
    /// The chat page (null in the fallback view). For tests and hosts that need to script it.
    QWebEnginePage *webPage() const;
    /// True once the current page has finished loading and been synced.
    bool isChatPageLoaded() const { return m_loaded; }

    /// True if keyboard focus is inside this panel.
    bool isChatFocusOwner() const;
    /// Copies the selection of whichever part of the panel has focus. Returns true if something was copied.
    bool copySelection();

    /// Submits a prompt as if typed and sent. Safe to call from any thread. scope: see ChatSession::submit.
    void submitPrompt(const QString &prompt, DocumentEditor *scope = nullptr);
    void setLlmClient(std::shared_ptr<LLMClient> client);
    void refreshPreferences();
    void setPromptNagCallback(std::function<void()> callback);
    /// Host bubble colors; all-empty colors mean "use the preferences".
    void setChatColors(const ChatColors &colors);
    void setDarkMode(bool dark);
    /// Re-reads fonts from the preferences and re-renders.
    void updateFont();

    QSize sizeHint() const override { return {380, 480}; }

signals:
    /// The page finished loading and the transcript was pushed into it.
    void chatPageLoaded();

private:
    friend class ChatBridge;
    friend class ChatPage;
    class Impl;
    AIChatPanel(const Builder &b, QWidget *parent);

    void renderChat();
    void switchToFallback();
    void connectFallback();
    void onPageLoadFinished(bool ok);
    ChatStyle currentStyle() const;
    void send();
    void chooseWorkingDir();
    void updateFolderLabel();
    void updateIndexingDialog(bool indexing);
    void showNotice(const QString &title, const QString &message);
    bool eventFilter(QObject *watched, QEvent *event) override;

    // Bridge handlers (GUI thread)
    void handleSaveImage(const QString &kind, const QString &data, const QString &name);
    void handleCopyMarkdown(int index);
    void handleCopyText(const QString &text);
    void handleSetCodeBlockExpanded(const QString &key, bool expanded);
    void handleOpenLink(const QString &url);
    void handleToolDecision(int index, const QString &decision);

    ChatSession *m_session = nullptr;
    std::unique_ptr<Impl> d;
    bool m_usesWebView = false;
    bool m_loaded = false;
};

}  // namespace aichat::ui
