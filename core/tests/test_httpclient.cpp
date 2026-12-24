// (c) 2026 Glowing Cat Software
#include "MockHttpServer.h"
#include "aichat/HttpClient.h"

#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <thread>

using namespace aichat;

class HttpClientTest : public QObject {
    Q_OBJECT
    static HttpRequest req(const MockHttpServer &s, const QString &path, const QString &method = "GET") {
        HttpRequest r;
        r.method = method;
        r.url = QUrl(s.baseUrl() + path);
        return r;
    }
private slots:
    void getReturnsStatusBodyHeaders() {
        MockHttpServer s; QVERIFY(s.isListening());
        s.setHandler([](const MockRequest &) { return MockReply{200, "hello", {{"X-Test", "yes"}}}; });
        auto c = makeDefaultHttpClient();
        HttpResponse r = c->send(req(s, "/a"));
        QVERIFY(r.ok());
        QCOMPARE(r.status, 200);
        QCOMPARE(r.body, QByteArray("hello"));
        bool found = false;
        for (const auto &h : r.headers) if (h.first.toLower() == "x-test" && h.second == "yes") found = true;
        QVERIFY(found);
    }
    void postSendsBodyAndHeaders() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &) { return MockReply{200, "ok", {}}; });
        HttpRequest r = req(s, "/p", "POST");
        r.headers.append(qMakePair(QByteArray("Content-Type"), QByteArray("application/json")));
        r.headers.append(qMakePair(QByteArray("Authorization"), QByteArray("Bearer k")));
        r.body = "{\"a\":1}";
        HttpResponse resp = makeDefaultHttpClient()->send(r);
        QVERIFY(resp.ok());
        QCOMPARE(s.requests().size(), 1);
        const MockRequest &m = s.requests()[0];
        QCOMPARE(m.method, QByteArray("POST"));
        QCOMPARE(m.path, QByteArray("/p"));
        QCOMPARE(m.body, QByteArray("{\"a\":1}"));
        QCOMPARE(m.headers.value("authorization"), QByteArray("Bearer k"));
        QCOMPARE(m.headers.value("content-type"), QByteArray("application/json"));
        QVERIFY(!m.headers.contains("cookie"));
    }
    void httpErrorKeepsStatusAndBody() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &) { return MockReply{401, "{\"error\":\"nope\"}", {}}; });
        HttpResponse r = makeDefaultHttpClient()->send(req(s, "/x"));
        QCOMPARE(r.status, 401);
        QVERIFY(r.error.isEmpty());
        QVERIFY(!r.ok());
        QCOMPARE(r.body, QByteArray("{\"error\":\"nope\"}"));
    }
    void redirectsAreNotFollowed() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &q) {
            if (q.path == "/r") return MockReply{302, "", {{"Location", "/t"}}};
            return MockReply{200, "target", {}};
        });
        HttpResponse r = makeDefaultHttpClient()->send(req(s, "/r"));
        QCOMPARE(r.status, 302);
        QCOMPARE(s.requests().size(), 1);
    }
    void followRedirectsFollowsChainAndStaysOffByDefault() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &q) {
            if (q.path == "/a") return MockReply{301, "", {{"Location", "/b"}}};
            if (q.path == "/b") return MockReply{307, "", {{"Location", "/c"}}};
            return MockReply{200, "final", {}};
        });
        HttpRequest r = req(s, "/a");
        r.followRedirects = true;
        HttpResponse resp = makeDefaultHttpClient()->send(r);
        QCOMPARE(resp.status, 200);
        QCOMPARE(resp.body, QByteArray("final"));
        QCOMPARE(s.requests().size(), 3);
        r.followRedirects = false;
        QCOMPARE(makeDefaultHttpClient()->send(r).status, 301);
    }
    void followRedirectsAllowsFiveHopsAndFailsOnMore() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &q) {
            const int n = q.path.mid(1).toInt();
            if (n < 100) return MockReply{302, "", {{"Location", "/" + QByteArray::number(n + 1)}}};
            return MockReply{200, "end", {}};
        });
        // five redirects (six requests) succeed, like Java's limit of 5
        HttpRequest ok = req(s, "/95");
        ok.followRedirects = true;
        QCOMPARE(makeDefaultHttpClient()->send(ok).status, 200);
        HttpRequest many = req(s, "/0");
        many.followRedirects = true;
        HttpResponse resp = makeDefaultHttpClient()->send(many);
        QCOMPARE(resp.status, 0);
        QVERIFY2(resp.error.contains("Too many redirects"), qPrintable(resp.error));
    }
    void bodyCapKeepsFirstBytesWithoutError() {
        MockHttpServer s;
        const QByteArray big(5 * 1024 * 1024, 'x');
        s.setHandler([&](const MockRequest &) { return MockReply{200, big, {}}; });
        HttpRequest r = req(s, "/big");
        r.maxBodyBytes = 1024 * 1024;
        HttpResponse resp = makeDefaultHttpClient()->send(r);
        QCOMPARE(resp.status, 200);
        QVERIFY2(resp.error.isEmpty(), qPrintable(resp.error));
        QCOMPARE(resp.body.size(), qsizetype(1024 * 1024));
        QVERIFY(resp.body == QByteArray(1024 * 1024, 'x'));
        // a body below the cap is untouched
        r.maxBodyBytes = 10 * 1024 * 1024;
        QCOMPARE(makeDefaultHttpClient()->send(r).body.size(), big.size());
    }
    void connectTimeoutDoesNotLimitWaitingForResponse() {
        // The server accepts and receives the request but never answers: the connect timer must not
        // fire (Java connectTimeout only covers connecting); the total timeout ends the call.
        MockHttpServer s;
        s.setHandler([](const MockRequest &) { MockReply r; r.hang = true; return r; });
        HttpRequest r = req(s, "/slow");
        r.connectTimeoutMs = 200;
        r.timeoutMs = 1200;
        QElapsedTimer t; t.start();
        HttpResponse resp = makeDefaultHttpClient()->send(r);
        QVERIFY2(resp.error == "request timed out", qPrintable(resp.error));
        QVERIFY(t.elapsed() >= 1000);
    }
    void connectTimeoutAbortsUnreachableHost() {
        // 10.255.255.1 is a blackhole on most networks. If the OS answers immediately (no route /
        // refused) a connect timeout cannot be observed here: skip.
        HttpRequest r;
        r.url = QUrl("http://10.255.255.1:81/");
        r.connectTimeoutMs = 400;
        r.timeoutMs = 10000;
        QElapsedTimer t; t.start();
        HttpResponse resp = makeDefaultHttpClient()->send(r);
        QCOMPARE(resp.status, 0);
        if (resp.error != "HTTP connect timed out") QSKIP(qPrintable("blackhole not available here: " + resp.error));
        QVERIFY(t.elapsed() < 5000);
    }
    void truncatedBodyIsTransportError() {
        QTcpServer srv;
        QVERIFY(srv.listen(QHostAddress::LocalHost, 0));
        QObject::connect(&srv, &QTcpServer::newConnection, &srv, [&] {
            QTcpSocket *c = srv.nextPendingConnection();
            QObject::connect(c, &QTcpSocket::readyRead, c, [c] {
                c->readAll();
                c->write("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\nshort");
                c->disconnectFromHost();
            });
        });
        HttpRequest r;
        r.url = QUrl(QString("http://127.0.0.1:%1/").arg(srv.serverPort()));
        r.timeoutMs = 5000;
        HttpResponse resp = makeDefaultHttpClient()->send(r);
        QVERIFY(!resp.error.isEmpty());
    }
    void connectionRefusedIsTransportError() {
        quint16 port;
        { MockHttpServer s; port = s.port(); }
        HttpRequest r; r.url = QUrl(QString("http://127.0.0.1:%1/").arg(port));
        HttpResponse resp = makeDefaultHttpClient()->send(r);
        QCOMPARE(resp.status, 0);
        QVERIFY(!resp.error.isEmpty());
        QVERIFY(!resp.cancelled);
    }
    void timeoutAbortsRequest() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &) { MockReply r; r.hang = true; return r; });
        HttpRequest r = req(s, "/slow");
        r.timeoutMs = 300;
        QElapsedTimer t; t.start();
        HttpResponse resp = makeDefaultHttpClient()->send(r);
        QVERIFY(t.elapsed() < 5000);
        QVERIFY(!resp.error.isEmpty());
        QVERIFY(resp.error.contains("timed out"));
        QVERIFY(!resp.cancelled);
    }
    void cancelAbortsRequest() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &) { MockReply r; r.hang = true; return r; });
        CancelToken tok = makeCancelToken();
        std::thread th([tok] { QThread::msleep(200); tok->store(true); });
        QElapsedTimer t; t.start();
        HttpResponse resp = makeDefaultHttpClient()->send(req(s, "/slow"), tok);
        th.join();
        QVERIFY(resp.cancelled);
        QVERIFY(!resp.error.isEmpty());
        QVERIFY(t.elapsed() < 5000);
    }
    void alreadyCancelledDoesNotSend() {
        MockHttpServer s;
        CancelToken tok = makeCancelToken(); tok->store(true);
        HttpResponse resp = makeDefaultHttpClient()->send(req(s, "/"), tok);
        QVERIFY(resp.cancelled);
        QCOMPARE(s.requests().size(), 0);
    }
};

QTEST_GUILESS_MAIN(HttpClientTest)
#include "test_httpclient.moc"
