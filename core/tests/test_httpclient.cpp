// (c) 2026 Glowing Cat Software
#include "MockHttpServer.h"
#include "aichat/HttpClient.h"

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
