// (c) 2026 Glowing Cat Software
// Markdown to HTML for the chat: port of AIChatPanel.renderMarkdownToHtml on top of cmark-gfm.
#include "ChatHtmlInternal.h"

#include "ChatHtmlAutolink.h"
#include "MarkdownExtras.h"
#include "aichat/EmojiReplacer.h"

#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>

#include <vector>

extern "C" {
#include <cmark-gfm-core-extensions.h>
#include <cmark-gfm-extension_api.h>
#include <cmark-gfm.h>
#include <registry.h>
}

namespace aichat {
namespace chathtml {

namespace {

// Java "." (no DOTALL) excludes line terminators.
const char *const kDot = "[^\\n\\r\\x{85}\\x{2028}\\x{2029}]";

QString replaceMathParens(const QString &in) {
    // Java: replaceAll("\\\\\\(\\s*(.+?)\\s*\\\\\\)", "\\$$1\\$")   i.e. \( x \)  ->  $x$
    static const QRegularExpression re(QStringLiteral("\\\\\\(\\s*(") + QLatin1String(kDot) + QStringLiteral("+?)\\s*\\\\\\)"));
    QString out;
    qsizetype last = 0;
    QRegularExpressionMatchIterator it = re.globalMatch(in);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += QStringView(in).mid(last, m.capturedStart() - last);
        out += QLatin1Char('$') + m.captured(1) + QLatin1Char('$');
        last = m.capturedEnd();
    }
    out += QStringView(in).mid(last);
    return out;
}

QString replaceMathBrackets(const QString &in) {
    // Java: replaceAll("(?s)\\\\\\[(.+?)\\\\\\]", "\\$\\$$1\\$\\$")   i.e. \[ x \]  ->  $$x$$
    static const QRegularExpression re(QStringLiteral("\\\\\\[(.+?)\\\\\\]"), QRegularExpression::DotMatchesEverythingOption);
    QString out;
    qsizetype last = 0;
    QRegularExpressionMatchIterator it = re.globalMatch(in);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += QStringView(in).mid(last, m.capturedStart() - last);
        out += QStringLiteral("$$") + m.captured(1) + QStringLiteral("$$");
        last = m.capturedEnd();
    }
    out += QStringView(in).mid(last);
    return out;
}

std::vector<cmark_node *> collectNodes(cmark_node *root, bool (*pred)(cmark_node *)) {
    std::vector<cmark_node *> out;
    cmark_iter *it = cmark_iter_new(root);
    cmark_event_type ev;
    while ((ev = cmark_iter_next(it)) != CMARK_EVENT_DONE) {
        if (ev != CMARK_EVENT_ENTER) continue;
        cmark_node *n = cmark_iter_get_node(it);
        if (pred(n)) out.push_back(n);
    }
    cmark_iter_free(it);
    return out;
}

QString nodeLiteral(cmark_node *n) { return QString::fromUtf8(cmark_node_get_literal(n)); }

// commonmark-java merges adjacent Text nodes after inline parsing; cmark keeps e.g. "[" and entities apart.
void mergeAdjacentText(cmark_node *root) {
    for (cmark_node *parent : collectNodes(root, [](cmark_node *n) { return cmark_node_first_child(n) != nullptr; })) {
        cmark_node *cur = cmark_node_first_child(parent);
        while (cur) {
            cmark_node *next = cmark_node_next(cur);
            if (cmark_node_get_type(cur) == CMARK_NODE_TEXT && next && cmark_node_get_type(next) == CMARK_NODE_TEXT) {
                const QByteArray merged = (nodeLiteral(cur) + nodeLiteral(next)).toUtf8();
                cmark_node_set_literal(cur, merged.constData());
                cmark_node_free(next);
                continue;
            }
            cur = next;
        }
    }
}

cmark_node *newTextNode(const QString &text) {
    cmark_node *t = cmark_node_new(CMARK_NODE_TEXT);
    cmark_node_set_literal(t, text.toUtf8().constData());
    return t;
}

// AutolinkPostProcessor: link URLs and e-mail addresses in Text nodes that are not inside a link.
void autolinkTree(cmark_node *root) {
    std::vector<cmark_node *> texts;
    int inLink = 0;
    cmark_iter *it = cmark_iter_new(root);
    cmark_event_type ev;
    while ((ev = cmark_iter_next(it)) != CMARK_EVENT_DONE) {
        cmark_node *n = cmark_iter_get_node(it);
        const cmark_node_type type = cmark_node_get_type(n);
        if (type == CMARK_NODE_LINK) {
            inLink += (ev == CMARK_EVENT_ENTER) ? 1 : -1;
        } else if (type == CMARK_NODE_TEXT && ev == CMARK_EVENT_ENTER && inLink == 0) {
            texts.push_back(n);
        }
    }
    cmark_iter_free(it);
    for (cmark_node *text : texts) {
        const QString literal = nodeLiteral(text);
        const QList<AutolinkSpan> spans = autolinkSpans(literal);
        bool any = false;
        for (const AutolinkSpan &s : spans) any = any || s.kind != AutolinkSpan::Text;
        if (!any) continue;
        for (const AutolinkSpan &s : spans) {
            const QString part = literal.mid(s.begin, s.end - s.begin);
            cmark_node *node = newTextNode(part);
            if (s.kind != AutolinkSpan::Text) {
                cmark_node *link = cmark_node_new(CMARK_NODE_LINK);
                const QString dest = s.kind == AutolinkSpan::Email ? QStringLiteral("mailto:") + part : part;
                cmark_node_set_url(link, dest.toUtf8().constData());
                cmark_node_append_child(link, node);
                node = link;
            }
            cmark_node_insert_before(text, node);
        }
        cmark_node_free(text);
    }
}

// TaskListItemPostProcessor: "[ ] text" / "[x] text" at the start of a list item's first paragraph.
// The checkbox itself is produced by normalizeCmarkHtml from the placeholder written here.
void taskListItems(cmark_node *root) {
    static const QRegularExpression re(QStringLiteral("^\\[([xX \\t\\n\\x{0B}\\f\\r])\\]\\s+(.*)$"),
                                       QRegularExpression::DotMatchesEverythingOption);
    for (cmark_node *item : collectNodes(root, [](cmark_node *n) { return cmark_node_get_type(n) == CMARK_NODE_ITEM; })) {
        cmark_node *para = cmark_node_first_child(item);
        if (!para || cmark_node_get_type(para) != CMARK_NODE_PARAGRAPH) continue;
        cmark_node *text = cmark_node_first_child(para);
        if (!text || cmark_node_get_type(text) != CMARK_NODE_TEXT) continue;
        const QRegularExpressionMatch m = re.match(nodeLiteral(text));
        if (!m.hasMatch()) continue;
        const QString c = m.captured(1);
        const bool checked = c == QLatin1String("x") || c == QLatin1String("X");
        const QString marker = QString(QChar(kTaskStart)) + (checked ? QLatin1Char('x') : QLatin1Char(' ')) + QChar(kTaskEnd);
        cmark_node_set_literal(text, (marker + m.captured(2)).toUtf8().constData());
    }
}

// commonmark-java 0.24.0 does not percent-encode link destinations (cmark does). Hide every character cmark
// would encode (or entity-escape: the single quote) behind an ASCII marker; normalizeCmarkHtml restores it.
QString hideUnsafeUrlChars(const QString &url) {
    static const QByteArray safeSymbols("!#$%&()*+,-./:;=?@_~");
    QString out;
    out.reserve(url.size());
    for (const QChar qc : url) {
        const ushort c = qc.unicode();
        const bool safe = c < 0x80 && ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                                       || safeSymbols.contains(char(c)));
        if (safe) out += qc;
        else out += QStringLiteral("%~") + QString::number(c, 16) + QStringLiteral("~%");
    }
    return out;
}

void adjustLinksAndImages(cmark_node *root) {
    auto isLinkOrImage = [](cmark_node *n) {
        const cmark_node_type t = cmark_node_get_type(n);
        return t == CMARK_NODE_LINK || t == CMARK_NODE_IMAGE;
    };
    for (cmark_node *n : collectNodes(root, isLinkOrImage)) {
        const char *url = cmark_node_get_url(n);
        if (url && *url) cmark_node_set_url(n, hideUnsafeUrlChars(QString::fromUtf8(url)).toUtf8().constData());
        if (cmark_node_get_type(n) == CMARK_NODE_IMAGE) {
            // Alt text in commonmark-java contains only text, code and breaks: raw inline HTML is dropped.
            for (cmark_node *h : collectNodes(n, [](cmark_node *x) { return cmark_node_get_type(x) == CMARK_NODE_HTML_INLINE; })) {
                cmark_node_free(h);
            }
        }
    }
}

}  // namespace

QString commonMarkToHtml(const QString &markdown) {
    static QMutex mutex;   // extension registration is global state
    QMutexLocker lock(&mutex);
    static bool registered = false;
    if (!registered) {
        cmark_gfm_core_extensions_ensure_registered();
        registered = true;
    }
    // CMARK_OPT_UNSAFE: raw HTML passes through like commonmark-java (which has no escapeHtml / sanitizeUrls).
    const int options = CMARK_OPT_UNSAFE | CMARK_OPT_VALIDATE_UTF8;
    cmark_parser *parser = cmark_parser_new(options);
    for (const char *name : {"table", "strikethrough"}) {
        if (cmark_syntax_extension *ext = cmark_find_syntax_extension(name)) cmark_parser_attach_syntax_extension(parser, ext);
    }
    const QByteArray utf8 = markdown.toUtf8();
    cmark_parser_feed(parser, utf8.constData(), size_t(utf8.size()));
    cmark_node *doc = cmark_parser_finish(parser);
    mergeAdjacentText(doc);
    autolinkTree(doc);
    taskListItems(doc);
    adjustLinksAndImages(doc);
    char *html = cmark_render_html(doc, options, cmark_parser_get_syntax_extensions(parser));
    const QString result = QString::fromUtf8(html);
    cmark_get_default_mem_allocator()->free(html);
    cmark_node_free(doc);
    cmark_parser_free(parser);
    return normalizeCmarkHtml(result);
}

QString renderMarkdownToHtml(const QString &markdown) {
    if (markdown.isEmpty()) return {};
    QString converted = replaceMathParens(markdown);
    converted = replaceMathBrackets(converted);
    converted = MarkdownExtras::preprocessMarkdown(converted);
    converted = MarkdownExtras::protectEscapedDollars(converted);
    QString html = commonMarkToHtml(converted);
    html = MarkdownExtras::postProcessHtml(html);
    html = MarkdownExtras::markInlineMath(html);
    return EmojiReplacer::replaceEmoji(html);
}

QString rowHash(const QString &rowHtml) {
    quint32 h = 0;
    for (const QChar c : rowHtml) h = 31u * h + c.unicode();
    return QString::number(h, 16) + QLatin1Char('-') + QString::number(rowHtml.size());
}

// Normalisation lives in ChatHtmlNormalize.cpp.

}  // namespace chathtml
}  // namespace aichat
