// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/ChatModel.h"

#include <QList>
#include <QMap>
#include <QString>

namespace aichat {

/// Everything that affects the page's styles rather than its messages (Java: shellKey inputs).
struct ChatStyle {
    bool dark = false;
    QString fontFamily;
    int fontSize = 14;
    QString codeFontFamily;
    int codeFontSize = 13;
    ChatColors colors;
    QString humanIconSrc;   ///< data: URI or URL; empty = built-in icon (renderer's default)
    QString aiIconSrc;
};

/// Builds the chat page HTML exactly like AIChatPanel.java (buildChatHtml, buildRowHtml,
/// buildToolCardHtml, buildThinkingHtml, buildSyncScript, buildChangePreviewHtml/Text,
/// renderMarkdownToHtml with MarkdownExtras, EmojiReplacer, SymbolReplacer). Headless.
///
/// The page calls back into the host through a JS object named `javaBridge` with the Java
/// ChatBridge methods (saveImage, acceptChanges, rejectChanges, copyMarkdown, copyText,
/// setCodeBlockExpanded, openLink, toolDecision, cancelRequest). The Qt view provides that
/// object over QWebChannel. Fixed interface; Stage 3 implements it.
class ChatHtmlRenderer {
public:
    ChatHtmlRenderer();

    /// Markdown to HTML (CommonMark + GFM tables, strikethrough, task lists, autolink, plus
    /// MarkdownExtras pre/post-processing), as Java renderMarkdownToHtml.
    QString renderMarkdown(const QString &markdown) const;

    static QString shellKey(const ChatStyle &style);

    /// Whole page (head, styles, scripts, initial rows). Scripts/CSS are referenced from
    /// qrc:/aichat/web/... (see resources) rather than inlined.
    QString buildChatHtml(const ChatStyle &style, const QList<ChatEntry> &entries, bool thinking,
                          const QMap<QString, bool> &codeBlockExpanded) const;

    /// JS call `syncChat(rows, thinkingHtml, forceScroll)` that updates a loaded page.
    QString buildSyncScript(const ChatStyle &style, const QList<ChatEntry> &entries, bool thinking,
                            bool scrollToBottom, const QMap<QString, bool> &codeBlockExpanded) const;

    QString buildRowHtml(const ChatStyle &style, int index, const ChatEntry &entry,
                         const QMap<QString, bool> &codeBlockExpanded) const;
    QString buildThinkingHtml(const ChatStyle &style, bool thinking) const;

    static QString buildChangePreviewHtml(const QString &diff);
    static QString buildChangePreviewText(const QString &diff);
    static QString escapeHtml(const QString &text);
    static QString jsQuote(const QString &text);
};

}  // namespace aichat
