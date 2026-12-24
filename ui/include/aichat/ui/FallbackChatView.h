// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/AgentRunner.h"
#include "aichat/ChatModel.h"

#include <QFont>
#include <QList>
#include <QPointer>
#include <QScrollArea>
#include <QTimer>

class QLabel;

namespace aichat::ui {

/// Plain-text chat view used when QtWebEngine cannot start (Java: initFallback /
/// renderFallbackChat / buildFallbackToolCard). Text rows, tool cards with Allow/Always/Deny
/// and Accept/Reject buttons for change proposals. No highlighting or Markdown.
class FallbackChatView : public QScrollArea {
    Q_OBJECT
public:
    explicit FallbackChatView(QWidget *parent = nullptr);

    void render(const QList<ChatEntry> &entries, bool thinking, const QFont &chatFont, const QFont &codeFont,
                bool scrollToBottom = true);

signals:
    void acceptRequested(int index);
    void rejectRequested(int index);
    void toolDecisionRequested(int index, aichat::ToolDecision decision);
    void cancelRequested();

private:
    QTimer m_dotsTimer;
    QPointer<QLabel> m_thinkingLabel;
    int m_dots = 3;
};

}  // namespace aichat::ui
