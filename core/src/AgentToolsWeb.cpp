// (c) 2026 Glowing Cat Software
// Web tools (web_search, web_fetch) and HTML-to-text of AgentTools.
#include "AgentToolsUtil.h"
#include "aichat/AgentTools.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>

namespace aichat {

using namespace detail;

QString AgentTools::webSearch(const QString &query, CancelToken cancel) {
    if (!webSearchEnabled()) return "Error: web search is not configured (AI Settings > Web Search).";
    if (isBlank(query)) return "Error: query is empty";
    if (!m_http) return "Error: no HTTP client available";
    const QString type = m_provider.type.toLower();
    HttpRequest req;
    req.timeoutMs = 30000;
    req.followRedirects = true;
    if (type == "tavily") {
        const QJsonObject body{{"query", query}, {"max_results", 5}};
        req.method = "POST";
        req.url = QUrl(m_provider.endpoint);
        req.headers = {{"Content-Type", "application/json"}, {"Authorization", ("Bearer " + m_apiKey).toUtf8()}};
        req.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
    } else if (type == "brave") {
        QString enc = QString::fromLatin1(QUrl::toPercentEncoding(query, "*"));  // keep '*' like URLEncoder
        enc.replace("%20", "+");
        req.url = QUrl(m_provider.endpoint + "?q=" + enc + "&count=5", QUrl::StrictMode);
        req.headers = {{"Accept", "application/json"}, {"X-Subscription-Token", m_apiKey.toUtf8()}};
    } else {
        return "Error: unsupported search provider type '" + m_provider.type + "'";
    }
    const HttpResponse resp = m_http->send(req, cancel);
    if (resp.cancelled) return "Error: cancelled";
    if (resp.status == 0 && !resp.error.isEmpty()) return "Error: " + resp.error;
    if (resp.status != 200) {
        return "Error: " + m_provider.name + " returned HTTP " + QString::number(resp.status) + ": "
               + ProcessRunner::truncate(QString::fromUtf8(resp.body), 300);
    }
    const QJsonDocument doc = QJsonDocument::fromJson(resp.body);
    if (!doc.isObject()) return "Error: unexpected response from " + m_provider.name;
    const QJsonObject root = doc.object();
    QJsonArray results;
    if (type == "tavily") results = root.value("results").toArray();
    else if (root.value("web").isObject()) results = root.value("web").toObject().value("results").toArray();
    QString sb;
    for (const QJsonValue &el : results) {
        if (!el.isObject()) continue;
        const QJsonObject r = el.toObject();
        const QString snippet = type == "tavily" ? jsonStr(r, "content") : jsonStr(r, "description");
        sb += stripTags(jsonStr(r, "title")) + '\n' + jsonStr(r, "url") + '\n' + stripTags(snippet) + "\n\n";
    }
    return sb.isEmpty() ? QStringLiteral("No results.") : javaTrim(sb);
}

QString AgentTools::webFetch(const QString &url, CancelToken cancel) {
    const QString u = javaTrim(url);
    const QUrl uri(u, QUrl::StrictMode);
    if (!uri.isValid()) return "Error: Illegal character in URL: " + u;
    const QString scheme = uri.scheme().toLower();
    if (scheme != "http" && scheme != "https") return "Error: only http and https URLs can be fetched";
    if (!m_http) return "Error: no HTTP client available";
    HttpRequest req;
    req.url = uri;
    req.timeoutMs = 30000;
    req.followRedirects = true;
    req.maxBodyBytes = kMaxFetchBytes;
    req.headers = {{"User-Agent", "Mozilla/5.0 (GlowingCat AI Chat)"},
                   {"Accept", "text/html,text/plain,application/json;q=0.9,*/*;q=0.5"}};
    const HttpResponse resp = m_http->send(req, cancel);
    if (resp.cancelled) return "Error: cancelled";
    if (resp.status == 0) return "Error: " + (resp.error.isEmpty() ? QStringLiteral("no response") : resp.error);
    const QByteArray data = resp.body.left(kMaxFetchBytes);
    const QString contentType = headerValue(resp, "Content-Type").toLower();
    if (resp.status >= 400) return "Error: HTTP " + QString::number(resp.status) + " fetching " + url;
    if (!contentType.isEmpty() && !contentType.startsWith("text/") && !contentType.contains("json")
        && !contentType.contains("xml") && !contentType.contains("javascript")) {
        return "Error: " + url + " is not a text page (" + contentType + ")";
    }
    QString text = QString::fromUtf8(data);
    if (contentType.contains("html") || text.startsWith("<!doctype html", Qt::CaseInsensitive))
        text = htmlToText(text);
    return ProcessRunner::truncate(text, kMaxFetchChars);
}

QString AgentTools::htmlToText(const QString &html) {
    using RE = QRegularExpression;
    const auto ci = RE::CaseInsensitiveOption;
    const auto dot = RE::DotMatchesEverythingOption;
    static const RE blocks("<(script|style|noscript|svg|head)\\b.*?</\\1>", ci | dot);
    static const RE comments("<!--.*?-->", dot);
    static const RE br("<br\\s*/?>", ci);
    static const RE closeBlock("</(p|div|li|h[1-6]|tr|section|article|header|footer|pre|blockquote)>", ci);
    static const RE li("<li\\b[^>]*>", ci);
    static const RE tags("<[^>]+>");
    static const RE spaces("[ \\t\\x0B\\f\\r]+");
    static const RE aroundNl(" *\\n *");
    static const RE manyNl("\\n{3,}");
    QString s = html;
    s.replace(blocks, " ");
    s.replace(comments, " ");
    s.replace(br, "\n");
    s.replace(closeBlock, "\n");
    s.replace(li, "\n- ");
    s.replace(tags, "");
    s = decodeEntities(s);
    s.replace(spaces, " ");
    s.replace(aroundNl, "\n");
    s.replace(manyNl, "\n\n");
    return javaTrim(s);
}

}  // namespace aichat
