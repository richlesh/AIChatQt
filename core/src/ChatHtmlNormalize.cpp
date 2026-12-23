// (c) 2026 Glowing Cat Software
// Post-pass turning cmark-gfm HTML into commonmark-java 0.24.0 HTML.
//
// Differences from commonmark-java that the AST pass (ChatHtmlMarkdown.cpp) and this pass remove:
//  1. Autolinks: cmark-gfm's autolink extension (www. links, fixed scheme list, other trailing
//     punctuation rules) is not used. The nibor autolink scanners are ported instead (ChatHtmlAutolink.cpp).
//  2. Task list items: Java renders `<input type="checkbox" disabled="" [checked=""]>` followed by a space and
//     BEFORE the item's paragraph (also in loose lists), requires `[ ]`/`[x]` to be followed by whitespace, and
//     has no self-closing slash. The AST pass leaves a placeholder (kTaskStart, 'x'|' ', kTaskEnd); rendered here.
//  3. Link and image destinations: Java 0.24.0 does not percent-encode them (cmark does, and writes &#x27; for
//     the single quote). The AST pass hides such characters as %~<hex>~%; they are restored here, escaped the
//     way Java's Escaping.escapeHtml does (& < > ").
//  4. Image alt text: raw inline HTML inside it is dropped by the AST pass (Java alt text is text-only).
//  5. Adjacent Text nodes are merged by the AST pass (Java merges them; cmark keeps "[" or entities apart).
// Everything else (tables with align attributes, <del>, <br />, <hr />, code language classes, entities, newline
// placement) is identical between the two renderers and verified by the golden tests.
#include "ChatHtmlInternal.h"

#include <QRegularExpression>

namespace aichat {
namespace chathtml {

namespace {

QString htmlEscapeChar(QChar c) {
    switch (c.unicode()) {
    case '&': return QStringLiteral("&amp;");
    case '<': return QStringLiteral("&lt;");
    case '>': return QStringLiteral("&gt;");
    case '"': return QStringLiteral("&quot;");
    default: return QString(c);
    }
}

QString checkbox(QChar kind) {
    return QStringLiteral("<input type=\"checkbox\" disabled=\"\"") + (kind == QLatin1Char('x') ? QStringLiteral(" checked=\"\"") : QString())
           + QStringLiteral(">");
}

}  // namespace

QString normalizeCmarkHtml(const QString &input) {
    QString html = input;

    // 3. Restore hidden destination characters.
    if (html.contains(QLatin1String("%~"))) {
        static const QRegularExpression re(QStringLiteral("%~([0-9a-f]{1,4})~%"));
        QString out;
        out.reserve(html.size());
        qsizetype last = 0;
        QRegularExpressionMatchIterator it = re.globalMatch(html);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            out += QStringView(html).mid(last, m.capturedStart() - last);
            out += htmlEscapeChar(QChar(m.captured(1).toUShort(nullptr, 16)));
            last = m.capturedEnd();
        }
        out += QStringView(html).mid(last);
        html = out;
    }

    // 2. Task list placeholders.
    if (html.contains(QChar(kTaskStart))) {
        static const QRegularExpression tight(QStringLiteral("<li>\\x{E010}([x ])\\x{E011}"));
        static const QRegularExpression loose(QStringLiteral("<li>\\n<p>\\x{E010}([x ])\\x{E011}"));
        for (int pass = 0; pass < 2; ++pass) {
            const QRegularExpression &re = pass == 0 ? loose : tight;
            QString out;
            out.reserve(html.size());
            qsizetype last = 0;
            QRegularExpressionMatchIterator it = re.globalMatch(html);
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                out += QStringView(html).mid(last, m.capturedStart() - last);
                const QChar kind = m.captured(1).at(0);
                out += pass == 0 ? QStringLiteral("<li>") + checkbox(kind) + QStringLiteral(" \n<p>")
                                 : QStringLiteral("<li>") + checkbox(kind) + QLatin1Char(' ');
                last = m.capturedEnd();
            }
            out += QStringView(html).mid(last);
            html = out;
        }
    }
    return html;
}

}  // namespace chathtml
}  // namespace aichat
