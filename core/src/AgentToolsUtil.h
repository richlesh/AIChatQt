#pragma once
// (c) 2026 Glowing Cat Software
// Internal helpers shared by AgentTools.cpp and AgentToolsWeb.cpp (not a public header).
#include "aichat/HttpClient.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace aichat::detail {

QString jsonStr(const QJsonObject &o, const QString &key);   // Java str(): primitive -> string
QString compactJson(const QJsonValue &v);
QString javaTrim(const QString &s);
/// Lenient (Gson-like) JSON parse; false + error text on failure.
bool parseLenientJson(const QString &text, QJsonValue *out, QString *error);
bool isBlank(const QString &s);
QString decodeEntities(const QString &s);
QString stripTags(const QString &s);
QString headerValue(const HttpResponse &r, const QByteArray &name);

}  // namespace aichat::detail
