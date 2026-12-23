// (c) 2026 Glowing Cat Software
#include "aichat/JsonUtil.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace aichat {
namespace JsonUtil {

QString jsonString(const QString &s) {
    QString sb = "\"";
    for (QChar ch : s) {
        const ushort c = ch.unicode();
        switch (c) {
        case '\\': sb += "\\\\"; break;
        case '"': sb += "\\\""; break;
        case '\n': sb += "\\n"; break;
        case '\r': sb += "\\r"; break;
        case '\t': sb += "\\t"; break;
        case '\b': sb += "\\b"; break;
        case '\f': sb += "\\f"; break;
        default:
            if (c < 0x20) sb += QString("\\u%1").arg(c, 4, 16, QChar('0'));
            else sb += ch;
        }
    }
    sb += '"';
    return sb;
}

bool extractJsonValue(const QString &json, const QString &key, QString &out) {
    const QString pattern = "\"" + key + "\"";
    const qsizetype idx = json.lastIndexOf(pattern);
    if (idx < 0) return false;
    const qsizetype colon = json.indexOf(':', idx + pattern.size());
    if (colon < 0) return false;
    qsizetype i = colon + 1;
    const qsizetype n = json.size();
    while (i < n && json.at(i).isSpace()) i++;
    if (i >= n || json.at(i) != '"') return false;
    i++;
    QString sb;
    while (i < n) {
        const QChar c = json.at(i);
        if (c == '\\' && i + 1 < n) {
            const QChar next = json.at(i + 1);
            switch (next.unicode()) {
            case 'n': sb += '\n'; break;
            case 'r': sb += '\r'; break;
            case 't': sb += '\t'; break;
            case '"': sb += '"'; break;
            case '\\': sb += '\\'; break;
            case '/': sb += '/'; break;
            case 'u':
                if (i + 5 < n) {
                    bool ok = false;
                    const ushort v = json.mid(i + 2, 4).toUShort(&ok, 16);
                    if (ok) sb += QChar(v);
                    i += 4;
                }
                break;
            default: sb += '\\'; sb += next; break;
            }
            i += 2;
        } else if (c == '"') {
            out = sb;
            return true;
        } else {
            sb += c;
            i++;
        }
    }
    out = sb;
    return true;
}

QString snippet(const QString &s, int max) { return s.left(max); }

QString toCompact(const QJsonValue &v) {
    switch (v.type()) {
    case QJsonValue::Object: return QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
    case QJsonValue::Array: return QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
    case QJsonValue::String: return jsonString(v.toString());
    case QJsonValue::Bool: return v.toBool() ? "true" : "false";
    case QJsonValue::Double: {
        QJsonArray a; a.append(v);
        QString t = QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
        return t.mid(1, t.size() - 2);
    }
    default: return "null";
    }
}

}  // namespace JsonUtil
}  // namespace aichat
