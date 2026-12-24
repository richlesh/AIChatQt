// (c) 2026 Glowing Cat Software
#include "aichat/HttpClient.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <mutex>

namespace aichat {
namespace {

/// QEventLoop and QNetworkAccessManager need a QCoreApplication. Create one lazily for headless users
/// (CLI, tests that did not make one). Hosts that already own an application are untouched.
void ensureCoreApplication() {
    static std::once_flag once;
    std::call_once(once, [] {
        if (QCoreApplication::instance()) return;
        static int argc = 1;
        static char arg0[] = "aichat";
        static char *argv[] = {arg0, nullptr};
        static QCoreApplication *app = new QCoreApplication(argc, argv);
        Q_UNUSED(app);
    });
}

class QtHttpClient : public HttpClient {
public:
    HttpResponse send(const HttpRequest &request, CancelToken cancel) override {
        HttpResponse out;
        if (cancel && cancel->load()) {
            out.cancelled = true;
            out.error = "Request cancelled";
            return out;
        }
        ensureCoreApplication();

        QNetworkAccessManager nam;      // no cookie jar is installed: cookies are never stored
        nam.setCookieJar(nullptr);

        QNetworkRequest req(request.url);
        // Java's HttpClient does not follow redirects by default; neither do we, unless asked
        // (Redirect.NORMAL: never https -> http, max 5 hops).
        if (request.followRedirects) {
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
            req.setMaximumRedirectsAllowed(5);
        } else {
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        }
        for (const auto &h : request.headers) req.setRawHeader(h.first, h.second);

        const QByteArray method = request.method.toUtf8().toUpper();
        QNetworkReply *reply = nullptr;
        if (method == "GET") reply = nam.get(req);
        else if (method == "POST") reply = nam.post(req, request.body);
        else if (method == "PUT") reply = nam.put(req, request.body);
        else if (method == "HEAD") reply = nam.head(req);
        else if (method == "DELETE" && request.body.isEmpty()) reply = nam.deleteResource(req);
        else reply = nam.sendCustomRequest(req, method, request.body);

        QEventLoop loop;
        bool timedOut = false;
        bool connectTimedOut = false;
        bool capped = false;
        bool connected = false;
        QByteArray body;
        QObject::connect(reply, &QNetworkReply::requestSent, &loop, [&] { connected = true; });
        QObject::connect(reply, &QNetworkReply::metaDataChanged, &loop, [&] { connected = true; });
        QObject::connect(reply, &QNetworkReply::readyRead, &loop, [&] {
            connected = true;
            body += reply->readAll();
            if (request.maxBodyBytes > 0 && body.size() > request.maxBodyBytes && !capped) {
                capped = true;
                reply->abort();     // emits finished; the first maxBodyBytes bytes are kept
            }
        });
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);

        QTimer poll;
        poll.setInterval(50);
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
            if (cancel && cancel->load()) {
                out.cancelled = true;
                reply->abort();     // emits finished
            }
        });
        poll.start();

        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &loop, [&] {
            timedOut = true;
            reply->abort();
        });
        if (request.timeoutMs > 0) timeout.start(request.timeoutMs);

        QTimer connectTimer;
        connectTimer.setSingleShot(true);
        QObject::connect(&connectTimer, &QTimer::timeout, &loop, [&] {
            if (connected || reply->isFinished()) return;
            connectTimedOut = true;
            reply->abort();
        });
        if (request.connectTimeoutMs > 0) connectTimer.start(request.connectTimeoutMs);

        if (!reply->isFinished()) loop.exec();
        poll.stop();
        timeout.stop();
        connectTimer.stop();

        const QVariant st = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        out.status = st.isValid() ? st.toInt() : 0;
        body += reply->readAll();
        if (request.maxBodyBytes > 0 && body.size() > request.maxBodyBytes) {
            capped = true;
            body.truncate(request.maxBodyBytes);
        }
        out.body = body;
        for (const auto &h : reply->rawHeaderPairs()) out.headers.append({h.first, h.second});

        if (out.cancelled) {
            out.error = "Request cancelled";
        } else if (timedOut) {
            out.error = "request timed out";
        } else if (connectTimedOut) {
            out.status = 0;
            out.error = "HTTP connect timed out";
        } else if (capped) {
            // body cap reached: not an error
        } else if (reply->error() == QNetworkReply::TooManyRedirectsError) {
            out.status = 0;     // Java throws IOException("Too many redirects")
            out.body.clear();
            out.error = "Too many redirects";
        } else if (out.status == 0 && reply->error() != QNetworkReply::NoError) {
            out.error = reply->errorString();
        } else if (out.status != 0 && reply->error() == QNetworkReply::RemoteHostClosedError) {
            out.error = reply->errorString();   // connection dropped mid-body (Java: IOException)
        }
        reply->deleteLater();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return out;
    }
};

}  // namespace

std::shared_ptr<HttpClient> makeDefaultHttpClient() { return std::make_shared<QtHttpClient>(); }

}  // namespace aichat
