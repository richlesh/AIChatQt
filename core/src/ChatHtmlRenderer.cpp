// (c) 2026 Glowing Cat Software
// STUB: replaced by the Stage 3 implementation. Renders escaped text only.
#include "aichat/ChatHtmlRenderer.h"
#include "ChatHtmlInternal.h"

namespace aichat {

ChatHtmlRenderer::ChatHtmlRenderer() = default;

QString ChatHtmlRenderer::renderMarkdown(const QString &markdown) const {
    return chathtml::renderMarkdownToHtml(markdown);
}

QString ChatHtmlRenderer::shellKey(const ChatStyle &s) {
    return QString("%1|%2|%3|%4|%5|%6%7%8%9")
        .arg(s.dark ? "true" : "false", s.fontFamily).arg(s.fontSize)
        .arg(s.codeFontFamily).arg(s.codeFontSize)
        .arg(s.colors.userPromptColor, s.colors.userTextColor, s.colors.aiResponseColor, s.colors.aiTextColor);
}

QString ChatHtmlRenderer::buildRowHtml(const ChatStyle &, int, const ChatEntry &e, const QMap<QString, bool> &) const {
    return "<div class=\"row " + e.role + "\">" + renderMarkdown(e.markdown) + "</div>";
}

QString ChatHtmlRenderer::buildThinkingHtml(const ChatStyle &, bool thinking) const {
    return thinking ? QStringLiteral("<div class=\"thinking\">Thinking...</div>") : QString();
}

QString ChatHtmlRenderer::buildChatHtml(const ChatStyle &style, const QList<ChatEntry> &entries, bool thinking,
                                        const QMap<QString, bool> &cb) const {
    QString h = "<html><head><meta charset=\"utf-8\"></head><body><div id=\"chat\">";
    for (int i = 0; i < entries.size(); ++i) h += buildRowHtml(style, i, entries[i], cb);
    return h + "</div>" + buildThinkingHtml(style, thinking) + "</body></html>";
}

QString ChatHtmlRenderer::buildSyncScript(const ChatStyle &, const QList<ChatEntry> &, bool, bool,
                                          const QMap<QString, bool> &) const {
    return {};
}

QString ChatHtmlRenderer::buildChangePreviewHtml(const QString &diff) { return "<pre>" + escapeHtml(diff) + "</pre>"; }
QString ChatHtmlRenderer::buildChangePreviewText(const QString &diff) { return diff; }

QString ChatHtmlRenderer::escapeHtml(const QString &text) { return text.toHtmlEscaped(); }

QString ChatHtmlRenderer::jsQuote(const QString &text) {
    QString t = text;
    t.replace('\\', "\\\\").replace('"', "\\\"").replace('\n', "\\n").replace('\r', "\\r");
    return '"' + t + '"';
}

}  // namespace aichat
