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
        // Java's HttpClient does not follow redirects by default; neither do we.
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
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

        if (!reply->isFinished()) loop.exec();
        poll.stop();
        timeout.stop();

        const QVariant st = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        out.status = st.isValid() ? st.toInt() : 0;
        out.body = reply->readAll();
        for (const auto &h : reply->rawHeaderPairs()) out.headers.append({h.first, h.second});

        if (out.cancelled) {
            out.error = "Request cancelled";
        } else if (timedOut) {
            out.error = "request timed out";
        } else if (out.status == 0 && reply->error() != QNetworkReply::NoError) {
            out.error = reply->errorString();
        }
        reply->deleteLater();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return out;
    }
};

}  // namespace

std::shared_ptr<HttpClient> makeDefaultHttpClient() { return std::make_shared<QtHttpClient>(); }

}  // namespace aichat
