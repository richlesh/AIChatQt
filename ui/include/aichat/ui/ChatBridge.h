// (c) 2026 Glowing Cat Software
#pragma once
#include <QObject>
#include <QPointer>
#include <QString>

namespace aichat::ui {

class AIChatPanel;

/// The object the chat page talks to (registered on the QWebChannel as "chatBridge"; the page
/// sees it as window.javaBridge). Port of AIChatPanel.ChatBridge. Every call is handled on a
/// later event-loop turn, like Java's SwingUtilities.invokeLater.
class ChatBridge : public QObject {
    Q_OBJECT
public:
    explicit ChatBridge(AIChatPanel *panel);

    /// The method names the page may call (also the names the JS shim defines on javaBridge).
    static QStringList methodNames();

public slots:
    void saveImage(const QString &kind, const QString &data, const QString &suggestedName);
    void acceptChanges(int index);
    void rejectChanges(int index);
    void copyMarkdown(int index);
    void copyText(const QString &text);
    void setCodeBlockExpanded(const QString &key, bool expanded);
    void openLink(const QString &url);
    /// decision: "allow", "always" or "deny"
    void toolDecision(int index, const QString &decision);
    void cancelRequest();

private:
    QPointer<AIChatPanel> m_panel;
};

}  // namespace aichat::ui
