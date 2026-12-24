// (c) 2026 Glowing Cat Software
#include "AgentToolsUtil.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace aichat::detail {

QString compactJson(const QJsonValue &v) {
    if (v.isArray()) return QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
    return QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
}

QString jsonStr(const QJsonObject &o, const QString &key) {
    const QJsonValue v = o.value(key);
    switch (v.type()) {
    case QJsonValue::String: return v.toString();
    case QJsonValue::Bool: return v.toBool() ? "true" : "false";
    case QJsonValue::Double: {
        const double d = v.toDouble();
        if (d == static_cast<double>(static_cast<qint64>(d))) return QString::number(static_cast<qint64>(d));
        return QString::number(d, 'g', 17);
    }
    case QJsonValue::Array:
    case QJsonValue::Object: return compactJson(v);
    default: return QString();
    }
}

QString javaTrim(const QString &s) {
    qsizetype b = 0, e = s.size();
    while (b < e && s[b].unicode() <= ' ') ++b;
    while (e > b && s[e - 1].unicode() <= ' ') --e;
    return s.mid(b, e - b);
}

namespace {

/// Small recursive-descent parser for what Gson's lenient JsonReader accepts in practice:
/// single-quoted strings/keys, unquoted keys and bare values, trailing commas, // # and /* */ comments.
class LenientJson {
public:
    explicit LenientJson(const QString &t) : s(t) {}
    bool parse(QJsonValue *out, QString *err) {
        try {
            *out = value();
            ws();
            if (i < s.size()) fail("Did not consume the entire document");
            return true;
        } catch (const QString &e) {
            if (err) *err = e;
            return false;
        }
    }

private:
    const QString &s;
    qsizetype i = 0;
    int depth = 0;

    [[noreturn]] void fail(const QString &m) const { throw QString(m + " at character " + QString::number(i)); }
    bool atEnd() const { return i >= s.size(); }
    void ws() {
        while (i < s.size()) {
            const QChar c = s[i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { ++i; continue; }
            if (c == '#') { while (i < s.size() && s[i] != '\n') ++i; continue; }
            if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') { while (i < s.size() && s[i] != '\n') ++i; continue; }
            if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') {
                const qsizetype e = s.indexOf(QStringLiteral("*/"), i + 2);
                if (e < 0) fail("Unterminated comment");
                i = e + 2;
                continue;
            }
            break;
        }
    }
    static bool isLiteralEnd(QChar c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',' || c == ':' || c == '[' || c == ']'
               || c == '{' || c == '}' || c == '/' || c == '#' || c == '=' || c == ';';
    }
    QString quoted(QChar q) {
        ++i;
        QString r;
        while (true) {
            if (atEnd()) fail("Unterminated string");
            const QChar c = s[i++];
            if (c == q) return r;
            if (c != '\\') { r += c; continue; }
            if (atEnd()) fail("Unterminated escape sequence");
            const QChar e = s[i++];
            switch (e.unicode()) {
            case 'n': r += '\n'; break;
            case 't': r += '\t'; break;
            case 'r': r += '\r'; break;
            case 'b': r += '\b'; break;
            case 'f': r += '\f'; break;
            case 'u': {
                if (i + 4 > s.size()) fail("Unterminated escape sequence");
                bool ok = false;
                const ushort cp = s.mid(i, 4).toUShort(&ok, 16);
                if (!ok) fail("Malformed escape sequence");
                r += QChar(cp);
                i += 4;
                break;
            }
            default: r += e; break;   // \" \' \\ \/ and Gson's lenient unknown escapes
            }
        }
    }
    QString literal() {
        const qsizetype b = i;
        while (i < s.size() && !isLiteralEnd(s[i])) ++i;
        if (i == b) fail("Expected value");
        return s.mid(b, i - b);
    }
    QString name() {
        ws();
        if (atEnd()) fail("Unterminated object");
        if (s[i] == '"' || s[i] == '\'') return quoted(s[i]);
        return literal();
    }
    QJsonValue value() {
        ws();
        if (atEnd()) fail("End of input");
        if (++depth > 200) fail("Nesting too deep");
        struct Guard { int &d; ~Guard() { --d; } } g{depth};
        const QChar c = s[i];
        if (c == '{') {
            ++i;
            QJsonObject o;
            while (true) {
                ws();
                if (atEnd()) fail("Unterminated object");
                if (s[i] == '}') { ++i; return o; }
                const QString k = name();
                ws();
                if (!atEnd() && s[i] == '=') { ++i; if (!atEnd() && s[i] == '>') ++i; }
                else if (!atEnd() && s[i] == ':') ++i;
                else fail("Expected ':'");
                o.insert(k, value());
                ws();
                if (atEnd()) fail("Unterminated object");
                if (s[i] == ',' || s[i] == ';') { ++i; continue; }
                if (s[i] == '}') { ++i; return o; }
                fail("Unterminated object");
            }
        }
        if (c == '[') {
            ++i;
            QJsonArray a;
            while (true) {
                ws();
                if (atEnd()) fail("Unterminated array");
                if (s[i] == ']') { ++i; return a; }
                a.append(value());
                ws();
                if (atEnd()) fail("Unterminated array");
                if (s[i] == ',' || s[i] == ';') { ++i; continue; }
                if (s[i] == ']') { ++i; return a; }
                fail("Unterminated array");
            }
        }
        if (c == '"' || c == '\'') return quoted(c);
        const QString lit = literal();
        if (lit == "true") return true;
        if (lit == "false") return false;
        if (lit == "null") return QJsonValue::Null;
        bool ok = false;
        const double d = lit.toDouble(&ok);
        if (ok) return d;
        return lit;     // Gson lenient: bare token is a string
    }
};

}  // namespace

bool parseLenientJson(const QString &text, QJsonValue *out, QString *error) {
    return LenientJson(text).parse(out, error);
}

bool isBlank(const QString &s) {
    // Java String.isBlank(): Character.isWhitespace, which excludes the non-breaking spaces.
    for (const QChar c : s) {
        const char16_t u = c.unicode();
        if (u == 0x00A0 || u == 0x2007 || u == 0x202F || u == 0x0085) return false;
        if (!c.isSpace() && !(u >= 0x1C && u <= 0x1F)) return false;
    }
    return true;
}

QString decodeEntities(const QString &s) {
    static const QRegularExpression re("&(#x?[0-9a-fA-F]+|[a-zA-Z]+);");
    QString out;
    qsizetype last = 0;
    auto it = re.globalMatch(s);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString e = m.captured(1);
        QString rep = m.captured(0);
        if (e.startsWith('#')) {
            bool ok = false;
            const bool hex = e.startsWith("#x") || e.startsWith("#X");
            const char32_t cp = e.mid(hex ? 2 : 1).toUInt(&ok, hex ? 16 : 10);
            if (ok && cp <= 0x10FFFF) rep = (cp >= 0xD800 && cp <= 0xDFFF) ? QString(QChar(static_cast<char16_t>(cp)))
                                                                              : QString::fromUcs4(&cp, 1);
        } else if (e == "amp") rep = "&";
        else if (e == "lt") rep = "<";
        else if (e == "gt") rep = ">";
        else if (e == "quot") rep = "\"";
        else if (e == "apos") rep = "'";
        else if (e == "nbsp") rep = " ";
        else if (e == "mdash") rep = QStringLiteral("\u2014");
        else if (e == "ndash") rep = QStringLiteral("\u2013");
        else if (e == "hellip") rep = QStringLiteral("\u2026");
        else if (e == "copy") rep = QStringLiteral("\u00A9");
        else if (e == "rsquo") rep = QStringLiteral("\u2019");
        else if (e == "lsquo") rep = QStringLiteral("\u2018");
        else if (e == "rdquo") rep = QStringLiteral("\u201D");
        else if (e == "ldquo") rep = QStringLiteral("\u201C");
        out += s.mid(last, m.capturedStart() - last) + rep;
        last = m.capturedEnd();
    }
    out += s.mid(last);
    return out;
}

QString stripTags(const QString &s) {
    static const QRegularExpression tag("<[^>]+>");
    QString t = s;
    return decodeEntities(t.remove(tag));
}

QString headerValue(const HttpResponse &r, const QByteArray &name) {
    for (const auto &h : r.headers)
        if (h.first.compare(name, Qt::CaseInsensitive) == 0) return QString::fromLatin1(h.second);
    return QString();
}

}  // namespace aichat::detail
