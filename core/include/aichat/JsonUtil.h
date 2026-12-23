#pragma once
// (c) 2026 Glowing Cat Software
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace aichat {
namespace JsonUtil {

/// Quote and escape a string as a JSON string literal (same escaping as the Java jsonString helper).
QString jsonString(const QString &s);

/// Minimal extractor used by the Java clients: finds the LAST occurrence of "key", and returns the
/// string value following it, unescaped. Returns false (and leaves out untouched) if not found or the
/// value is not a string.
bool extractJsonValue(const QString &json, const QString &key, QString &out);

/// First `max` characters (Java: substring(0, min(max, length))).
QString snippet(const QString &s, int max = 300);

/// Compact JSON text of a value (Gson toString equivalent).
QString toCompact(const QJsonValue &v);

}  // namespace JsonUtil
}  // namespace aichat
