#pragma once
// (c) 2026 Glowing Cat Software
#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>
#include <atomic>
#include <memory>

namespace aichat {

/// Shared cancel flag. Set to true from any thread to abort an in-flight request.
using CancelToken = std::shared_ptr<std::atomic_bool>;
inline CancelToken makeCancelToken() { return std::make_shared<std::atomic_bool>(false); }

struct HttpRequest {
    QString method = "GET";
    QUrl url;
    QList<QPair<QByteArray, QByteArray>> headers;
    QByteArray body;
    int timeoutMs = 120000;
    /// Java HttpClient.connectTimeout: abort when the connection (TCP + TLS) and the request upload
    /// have not completed within this time. 0 disables. Chat clients and Generic prompt calls use
    /// 30 s (the default); Generic models and token exchange set 10 s.
    int connectTimeoutMs = 30000;
    /// Java Redirect.NORMAL: follow 301/302/303/307/308, never https -> http, at most 5 hops.
    /// Off by default (LLM clients must see a redirect as a response).
    bool followRedirects = false;
    /// When > 0 the reply is aborted once more than this many body bytes arrived and the first
    /// maxBodyBytes bytes are returned as a normal (non-error) response. 0 = unlimited.
    qint64 maxBodyBytes = 0;
};

struct HttpResponse {
    int status = 0;                       // 0 when no HTTP response was received
    QByteArray body;
    QList<QPair<QByteArray, QByteArray>> headers;
    QString error;                        // transport error text; empty if a response arrived
    bool cancelled = false;
    bool ok() const { return error.isEmpty() && status >= 200 && status < 300; }
};

/// Blocking HTTP interface. Implementations must be callable from any thread (each call may
/// create its own QNetworkAccessManager and event loop). Tests supply fakes.
class HttpClient {
public:
    virtual ~HttpClient() = default;
    virtual HttpResponse send(const HttpRequest &request, CancelToken cancel = nullptr) = 0;
};

/// Default implementation over QNetworkAccessManager (defined in HttpClientQt.cpp).
std::shared_ptr<HttpClient> makeDefaultHttpClient();

}  // namespace aichat
