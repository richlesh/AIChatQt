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

bool isBlank(const QString &s) { return s.trimmed().isEmpty(); }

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
            if (ok && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF)) rep = QString::fromUcs4(&cp, 1);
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
