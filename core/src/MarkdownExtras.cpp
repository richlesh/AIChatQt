// (c) 2026 Glowing Cat Software
// Port of MarkdownExtras.java (see MarkdownExtras.h).
#include "MarkdownExtras.h"

#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>

#include <functional>

namespace aichat {

namespace {

struct EmojiRow {
    const char16_t *code;
    const char16_t *emoji;
};

const EmojiRow kBuiltinEmoji[] = {
#include "MarkdownExtrasEmoji.inc"
};

QMutex &emojiMutex() {
    static QMutex m;
    return m;
}

QHash<QString, QString> &emojiMap() {
    static QHash<QString, QString> map = [] {
        QHash<QString, QString> h;
        for (const EmojiRow &r : kBuiltinEmoji) h.insert(QString::fromUtf16(r.code), QString::fromUtf16(r.emoji));
        return h;
    }();
    return map;
}

QHash<QString, QString> &customEmojiMap() {
    static QHash<QString, QString> map;
    return map;
}

// Java regex "." excludes \n, \r, \u0085, \u2028 and \u2029 (no DOTALL).
const QString kDot = QStringLiteral("[^\\n\\r\\x{85}\\x{2028}\\x{2029}]");

const QRegularExpression &shortcodeRe() {
    static const QRegularExpression re(QStringLiteral(":([a-z0-9_+\\-]+):"), QRegularExpression::CaseInsensitiveOption);
    return re;
}
const QRegularExpression &subRe() {
    static const QRegularExpression re(QStringLiteral("(?<!~)~(?!~)([^~\\s]+)(?<!~)~(?!~)"));
    return re;
}
const QRegularExpression &supRe() {
    static const QRegularExpression re(QStringLiteral("\\^([^\\^\\s]+)\\^"));
    return re;
}
const QRegularExpression &fenceRe() {
    static const QRegularExpression re(QStringLiteral("(```.*?```|~~~.*?~~~)"), QRegularExpression::DotMatchesEverythingOption);
    return re;
}
const QRegularExpression &inlineCodeRe() {
    static const QRegularExpression re(QStringLiteral("(`+)(") + kDot + QStringLiteral("+?)\\1"));
    return re;
}
const QRegularExpression &alertRe() {
    static const QRegularExpression re(
        QStringLiteral("<blockquote>\\s*<p>\\s*\\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\\]\\s*(?:<br\\s*/?>)?\\s*(.*?)</blockquote>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    return re;
}
const QRegularExpression &escapedDollarRe() {
    static const QRegularExpression re(QStringLiteral("(?<!\\\\)((?:\\\\\\\\)*)\\\\\\$"));
    return re;
}
const QRegularExpression &nonMathRe() {
    static const QRegularExpression re(QStringLiteral("<!--.*?-->|<(code|pre|script|style|textarea)\\b.*?</\\1\\s*>"),
                                       QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    return re;
}

const QChar kEscapedDollar(0xE024);

// java.lang.Character.isWhitespace(char)
bool javaIsWhitespace(QChar c) {
    const ushort u = c.unicode();
    if ((u >= 0x09 && u <= 0x0D) || (u >= 0x1C && u <= 0x1F)) return true;
    if (u == 0x00A0 || u == 0x2007 || u == 0x202F) return false;
    const QChar::Category cat = c.category();
    return cat == QChar::Separator_Space || cat == QChar::Separator_Line || cat == QChar::Separator_Paragraph;
}

// Regex replaceAll with a callback (the callback's result is inserted literally).
QString replaceAllFn(const QString &text, const QRegularExpression &re,
                     const std::function<QString(const QRegularExpressionMatch &)> &fn) {
    QString out;
    out.reserve(text.size());
    qsizetype last = 0;
    QRegularExpressionMatchIterator it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += QStringView(text).mid(last, m.capturedStart() - last);
        out += fn(m);
        last = m.capturedEnd();
    }
    out += QStringView(text).mid(last);
    return out;
}

QString replaceEmojiShortcodes(const QString &text) {
    QMutexLocker lock(&emojiMutex());
    return replaceAllFn(text, shortcodeRe(), [](const QRegularExpressionMatch &m) {
        const QString code = m.captured(1).toLower();
        const auto e = emojiMap().constFind(code);
        if (e != emojiMap().constEnd()) return e.value();
        const auto c = customEmojiMap().constFind(code);
        if (c != customEmojiMap().constEnd()) {
            return QStringLiteral("<img class=\"emoji\" title=\":") + code + QStringLiteral(":\" alt=\":") + code
                   + QStringLiteral(":\" src=\"") + c.value() + QStringLiteral("\" height=\"20\" width=\"20\">");
        }
        return m.captured(0);
    });
}

QString applyInlineTransforms(const QString &in) {
    QString text = replaceEmojiShortcodes(in);
    text = replaceAllFn(text, subRe(), [](const QRegularExpressionMatch &m) {
        return QStringLiteral("<sub>") + m.captured(1) + QStringLiteral("</sub>");
    });
    text = replaceAllFn(text, supRe(), [](const QRegularExpressionMatch &m) {
        return QStringLiteral("<sup>") + m.captured(1) + QStringLiteral("</sup>");
    });
    return text;
}

QString protectingInlineCode(const QString &text, const std::function<QString(const QString &)> &fn) {
    QString out;
    out.reserve(text.size() + 16);
    qsizetype last = 0;
    QRegularExpressionMatchIterator it = inlineCodeRe().globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += fn(text.mid(last, m.capturedStart() - last));
        out += m.captured(0);
        last = m.capturedEnd();
    }
    out += fn(text.mid(last));
    return out;
}

QString protectingCode(const QString &markdown, const std::function<QString(const QString &)> &fn) {
    QString out;
    out.reserve(markdown.size() + 32);
    qsizetype last = 0;
    QRegularExpressionMatchIterator it = fenceRe().globalMatch(markdown);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += protectingInlineCode(markdown.mid(last, m.capturedStart() - last), fn);
        out += m.captured(1);
        last = m.capturedEnd();
    }
    out += protectingInlineCode(markdown.mid(last), fn);
    return out;
}

QString markInlineMathInText(const QString &text) {
    if (!text.contains(QLatin1Char('$'))) return text;
    QString sb;
    sb.reserve(text.size() + 8);
    qsizetype i = 0;
    const qsizetype n = text.size();
    while (i < n) {
        const QChar c = text.at(i);
        if (c != QLatin1Char('$')) {
            sb += c;
            ++i;
        } else if (i + 1 < n && text.at(i + 1) == QLatin1Char('$')) {
            const qsizetype close = text.indexOf(QStringLiteral("$$"), i + 2);
            const qsizetype end = close < 0 ? i + 2 : close + 2;
            sb += QStringView(text).mid(i, end - i);
            i = end;
        } else {
            const qsizetype close =
                (i + 1 < n && !javaIsWhitespace(text.at(i + 1))) ? text.indexOf(QLatin1Char('$'), i + 1) : -1;
            if (close > 0 && !javaIsWhitespace(text.at(close - 1))
                && (close + 1 >= n || (!text.at(close + 1).isDigit() && text.at(close + 1) != QLatin1Char('$')))) {
                sb += QStringLiteral("\\(");
                sb += QStringView(text).mid(i + 1, close - i - 1);
                sb += QStringLiteral("\\)");
                i = close + 1;
            } else {
                sb += QLatin1Char('$');
                ++i;
            }
        }
    }
    return sb;
}

}  // namespace

QString MarkdownExtras::preprocessMarkdown(const QString &markdown) {
    if (markdown.isEmpty()) return markdown;
    return protectingCode(markdown, applyInlineTransforms);
}

QString MarkdownExtras::postProcessHtml(const QString &html) {
    if (html.isEmpty() || !html.contains(QStringLiteral("[!"))) return html;
    return replaceAllFn(html, alertRe(), [](const QRegularExpressionMatch &m) {
        const QString type = m.captured(1).toUpper();
        const QString inner = m.captured(2);
        const QString title = type.at(0) + type.mid(1).toLower();
        return QStringLiteral("<div class=\"callout callout-") + type.toLower() + QStringLiteral("\">")
               + QStringLiteral("<p class=\"callout-title\">") + title + QStringLiteral("</p>") + QStringLiteral("<p>")
               + inner + QStringLiteral("</div>");
    });
}

QString MarkdownExtras::protectEscapedDollars(const QString &markdown) {
    if (!markdown.contains(QStringLiteral("\\$"))) return markdown;
    return protectingCode(markdown, [](const QString &t) {
        return replaceAllFn(t, escapedDollarRe(),
                            [](const QRegularExpressionMatch &m) { return m.captured(1) + kEscapedDollar; });
    });
}

QString MarkdownExtras::markInlineMath(const QString &html) {
    if (html.isEmpty()) return html;
    if (!html.contains(QLatin1Char('$'))) {
        QString r = html;
        return r.replace(kEscapedDollar, QLatin1Char('$'));
    }
    QString out;
    out.reserve(html.size() + 16);
    qsizetype i = 0;
    const qsizetype n = html.size();
    while (i < n) {
        qsizetype lt = html.indexOf(QLatin1Char('<'), i);
        if (lt < 0) lt = n;
        out += markInlineMathInText(html.mid(i, lt - i));
        if (lt == n) break;
        qsizetype end;
        const QRegularExpressionMatch m =
            nonMathRe().match(html, lt, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
        if (m.hasMatch()) {
            end = m.capturedEnd();
        } else {
            const qsizetype gt = html.indexOf(QLatin1Char('>'), lt);
            end = gt < 0 ? n : gt + 1;
        }
        out += QStringView(html).mid(lt, end - lt);
        i = end;
    }
    return out.replace(kEscapedDollar, QLatin1Char('$'));
}

void MarkdownExtras::registerEmojiShortcodes(const QHash<QString, QString> &mappings) {
    QMutexLocker lock(&emojiMutex());
    for (auto it = mappings.cbegin(); it != mappings.cend(); ++it) {
        if (!it.key().isNull() && !it.value().isEmpty()) emojiMap().insert(it.key().toLower(), it.value());
    }
}

void MarkdownExtras::registerCustomEmojiImages(const QHash<QString, QString> &mappings) {
    QMutexLocker lock(&emojiMutex());
    for (auto it = mappings.cbegin(); it != mappings.cend(); ++it) {
        if (!it.key().isNull() && !it.value().isEmpty()) customEmojiMap().insert(it.key().toLower(), it.value());
    }
}

int MarkdownExtras::emojiShortcodeCount() {
    QMutexLocker lock(&emojiMutex());
    return int(emojiMap().size());
}

int MarkdownExtras::customEmojiCount() {
    QMutexLocker lock(&emojiMutex());
    return int(customEmojiMap().size());
}

bool MarkdownExtras::isKnownShortcode(const QString &code) {
    if (code.isEmpty()) return false;
    const QString key = code.toLower();
    QMutexLocker lock(&emojiMutex());
    return emojiMap().contains(key) || customEmojiMap().contains(key);
}

QSet<QString> MarkdownExtras::knownShortcodes() {
    QMutexLocker lock(&emojiMutex());
    QSet<QString> all;
    for (auto it = emojiMap().cbegin(); it != emojiMap().cend(); ++it) all.insert(it.key());
    for (auto it = customEmojiMap().cbegin(); it != customEmojiMap().cend(); ++it) all.insert(it.key());
    return all;
}

}  // namespace aichat
