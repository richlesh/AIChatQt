// (c) 2026 Glowing Cat Software
// Port of MarkdownExtras.java: emoji shortcodes, ~sub~ / ^sup^, GitHub alert callouts and
// $...$ inline-math marking. Private to aichat-core (used by ChatHtmlRenderer).
#pragma once

#include <QHash>
#include <QSet>
#include <QString>

namespace aichat {

class MarkdownExtras {
public:
    /// Emoji shortcodes, subscript and superscript; applied before parsing, outside code.
    static QString preprocessMarkdown(const QString &markdown);
    /// Rewrites `> [!NOTE]` blockquotes in rendered HTML into callout divs.
    static QString postProcessHtml(const QString &html);
    /// Replaces Markdown-escaped `\$` (outside code) with a placeholder (U+E024).
    static QString protectEscapedDollars(const QString &markdown);
    /// Rewrites valid `$...$` to `\(...\)` in rendered HTML text and restores escaped dollars.
    static QString markInlineMath(const QString &html);

    /// Adds or overrides unicode emoji shortcodes (keys without colons, lower-cased on insert).
    static void registerEmojiShortcodes(const QHash<QString, QString> &mappings);
    /// Adds image-only shortcodes (shortcode -> image URL).
    static void registerCustomEmojiImages(const QHash<QString, QString> &mappings);
    static int emojiShortcodeCount();
    static int customEmojiCount();
    static bool isKnownShortcode(const QString &code);
    static QSet<QString> knownShortcodes();
};

}  // namespace aichat
