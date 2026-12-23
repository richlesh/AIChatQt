// (c) 2026 Glowing Cat Software
#include "MockHttpServer.h"
#include "aichat/AnthropicClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>
#include <functional>
#include <thread>

using namespace aichat;

namespace {
struct FakeHttp : HttpClient {
    QList<HttpRequest> seen;
    std::function<HttpResponse(const HttpRequest &)> fn;
    HttpResponse send(const HttpRequest &r, CancelToken) override { seen.append(r); return fn(r); }
};
HttpResponse ok(const QByteArray &body, int status = 200) { HttpResponse r; r.status = status; r.body = body; return r; }
QJsonObject obj(const QByteArray &b) { return QJsonDocument::fromJson(b).object(); }
QByteArray header(const HttpRequest &r, const QByteArray &n) {
    for (const auto &h : r.headers) if (h.first == n) return h.second;
    return {};
}
}  // namespace

class AnthropicClientTest : public QObject {
    Q_OBJECT
    std::shared_ptr<FakeHttp> fake = std::make_shared<FakeHttp>();
    AnthropicClient make() { return AnthropicClient("ak", "claude-x", "http://h/v1", fake); }
private slots:
    void init() { fake = std::make_shared<FakeHttp>(); }

    void plainChat() {
        fake->fn = [](const HttpRequest &) { return ok(R"({"content":[{"type":"text","text":"Hello\nworld"}]})"); };
        auto c = make();
        QString out = c.chat({{"system", "Be nice"}, {"user", "hi"}, {"assistant", "yo"}, {"user", "more"}}, "ignored");
        QCOMPARE(out, QString("Hello\nworld"));
        const HttpRequest &r = fake->seen[0];
        QCOMPARE(r.url.toString(), QString("http://h/v1/messages"));
        QCOMPARE(header(r, "x-api-key"), QByteArray("ak"));
        QCOMPARE(header(r, "anthropic-version"), QByteArray("2023-06-01"));
        QCOMPARE(header(r, "Content-Type"), QByteArray("application/json"));
        QCOMPARE(r.timeoutMs, 1200000);
        QCOMPARE(r.body, QByteArray(R"({"model":"claude-x","max_tokens":128000,"system":[{"type":"text","text":"Be nice",)"
                                    R"("cache_control":{"type":"ephemeral"}}],"messages":[{"role":"user","content":"hi"},)"
                                    R"({"role":"assistant","content":"yo"},{"role":"user","content":"more"}]})"));
    }
    void plainChatWithoutSystemSendsEmptyString() {
        fake->fn = [](const HttpRequest &) { return ok(R"({"content":[{"type":"text","text":"a"}]})"); };
        auto c = make();
        c.chat({{"user", "hi"}}, "");
        QCOMPARE(fake->seen[0].body, QByteArray(R"({"model":"claude-x","max_tokens":128000,"system":"","messages":[{"role":"user","content":"hi"}]})"));
    }
    void toolCallRoundTrip() {
        int n = 0;
        fake->fn = [&n](const HttpRequest &) {
            if (n++ == 0)
                return ok(R"({"content":[{"type":"text","text":"Let me look"},{"type":"tool_use","id":"tu1","name":"read","input":{"path":"a"}},)"
                          R"({"type":"tool_use","id":"tu2","name":"read","input":{"path":"b"}}]})");
            return ok(R"({"content":[{"type":"text","text":"all done"}]})");
        };
        auto c = make();
        QVERIFY(c.supportsTools());
        ToolSpec t{"read", "Read", QJsonObject{{"type", "object"}}, false};
        AgentReply r1 = c.chatWithTools("SYS", {AgentMessage::user("go")}, {t});
        QCOMPARE(r1.text, QString("Let me look"));
        QCOMPARE(r1.toolCalls.size(), 2);
        QCOMPARE(r1.toolCalls[0].id, QString("tu1"));
        QCOMPARE(r1.toolCalls[0].argumentsJson, QString("{\"path\":\"a\"}"));
        QJsonObject b1 = obj(fake->seen[0].body);
        QCOMPARE(b1["max_tokens"].toInt(), 128000);
        QCOMPARE(b1["system"].toArray()[0].toObject()["cache_control"].toObject()["type"].toString(), QString("ephemeral"));
        QCOMPARE(b1["tools"].toArray()[0].toObject()["input_schema"].toObject()["type"].toString(), QString("object"));

        AgentReply r2 = c.chatWithTools("SYS", {AgentMessage::user("go"),
                                                AgentMessage::assistant(r1.text, r1.toolCalls),
                                                AgentMessage::toolResult("tu1", "A"),
                                                AgentMessage::toolResult("tu2", "B"),
                                                AgentMessage::user("thanks")}, {t});
        QCOMPARE(r2.text, QString("all done"));
        QJsonArray m = obj(fake->seen[1].body)["messages"].toArray();
        QCOMPARE(m.size(), 4);   // user, assistant, ONE user with both results, user
        QJsonArray ac = m[1].toObject()["content"].toArray();
        QCOMPARE(ac[0].toObject()["type"].toString(), QString("text"));
        QCOMPARE(ac[1].toObject()["type"].toString(), QString("tool_use"));
        QCOMPARE(ac[1].toObject()["input"].toObject()["path"].toString(), QString("a"));
        QJsonObject res = m[2].toObject();
        QCOMPARE(res["role"].toString(), QString("user"));
        QCOMPARE(res["content"].toArray().size(), 2);
        QCOMPARE(res["content"].toArray()[1].toObject()["tool_use_id"].toString(), QString("tu2"));
        QCOMPARE(m[3].toObject()["content"].toString(), QString("thanks"));
    }
    void badToolArgumentsBecomeEmptyObject() {
        fake->fn = [](const HttpRequest &) { return ok(R"({"content":[]})"); };
        auto c = make();
        c.chatWithTools("", {AgentMessage::assistant("", {{"i", "n", "not json"}}), AgentMessage::toolResult("i", "r")}, {});
        QJsonObject use = obj(fake->seen[0].body)["messages"].toArray()[0].toObject()["content"].toArray()[0].toObject();
        QVERIFY(use["input"].isObject());
        QVERIFY(use["input"].toObject().isEmpty());
    }
    void errorMapping() {
        auto c = make();
        auto expect = [&](int status, const QByteArray &body, const QString &msg) {
            fake->fn = [=](const HttpRequest &) { return ok(body, status); };
            try { c.chatWithTools("", {AgentMessage::user("x")}, {}); QFAIL("no throw"); }
            catch (const LLMError &e) { QCOMPARE(e.message(), msg); }
        };
        expect(429, "{\"type\":\"error\"}", "HTTP 429: {\"type\":\"error\"}");
        expect(200, "{\"x\":1}", "Unexpected response: {\"x\":1}");
        fake->fn = [](const HttpRequest &) { return ok("{\"error\":1}", 400); };
        try { c.chat({{"user", "x"}}, ""); QFAIL("no throw"); }
        catch (const LLMError &e) { QCOMPARE(e.message(), QString("Unexpected response: {\"error\":1}")); }
    }
    void listModels() {
        fake->fn = [](const HttpRequest &) { return ok(R"({"data":[{"id":"a"},{"id":"b"}]})"); };
        auto c = make();
        QCOMPARE(c.listModels(), QStringList({"a", "b"}));
        QCOMPARE(header(fake->seen[0], "x-api-key"), QByteArray("ak"));
        QCOMPARE(fake->seen[0].method, QString("GET"));
        fake->fn = [](const HttpRequest &) { return ok("x", 401); };
        QVERIFY(c.listModels().isEmpty());
    }
    void endToEndAndCancel() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &r) {
            if (r.body.contains("hang")) { MockReply h; h.hang = true; return h; }
            return MockReply{200, R"({"content":[{"type":"text","text":"pong"}]})", {}};
        });
        AnthropicClient c("k", "m", s.baseUrl() + "/v1");
        QCOMPARE(c.chat({{"user", "ping"}}, ""), QString("pong"));
        QCOMPARE(s.requests()[0].headers.value("x-api-key"), QByteArray("k"));
        QCOMPARE(s.requests()[0].path, QByteArray("/v1/messages"));

        CancelToken tok = makeCancelToken();
        c.setCancelToken(tok);
        std::thread th([tok] { QThread::msleep(200); tok->store(true); });
        try { c.chat({{"user", "hang"}}, ""); QFAIL("no throw"); }
        catch (const LLMError &e) { QCOMPARE(e.message(), QString("Request cancelled")); }
        th.join();
    }
};

QTEST_GUILESS_MAIN(AnthropicClientTest)
#include "test_anthropicclient.moc"
