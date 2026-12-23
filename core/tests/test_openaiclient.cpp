// (c) 2026 Glowing Cat Software
#include "MockHttpServer.h"
#include "aichat/OpenAIClient.h"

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
QByteArray firstToolCallReply() {
    return QByteArray("{\"choices\":[{\"message\":{\"content\":null,\"tool_calls\":[{\"id\":\"c1\",\"type\":\"function\","
                      "\"function\":{\"name\":\"read\",\"arguments\":\"{\\\"path\\\":\\\"a\\\"}\"}},"
                      "{\"type\":\"function\",\"function\":{\"name\":\"obj\",\"arguments\":{\"k\":1}}}]}}]}");
}
QByteArray expectedPlainBody() {
    return QByteArray("{\"model\":\"gpt-x\",\"max_completion_tokens\":128000,\"messages\":["
                      "{\"role\":\"system\",\"content\":\"S\"},{\"role\":\"user\",\"content\":\"Hello \\\"x\\\"\\n\"}]}");
}
}  // namespace

class OpenAIClientTest : public QObject {
    Q_OBJECT
    std::shared_ptr<FakeHttp> fake = std::make_shared<FakeHttp>();
    OpenAIClient make(bool key = true) { return OpenAIClient("http://h/v1", QString(key ? "sk-1" : ""), "gpt-x", 1000, fake); }
private slots:
    void init() { fake = std::make_shared<FakeHttp>(); }

    void plainChat() {
        fake->fn = [](const HttpRequest &) {
            return ok("{\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":\"Hi \\\"there\\\"\\nline2 \\u00e9\"}}]}");
        };
        auto c = make();
        QString out = c.chat({{"system", "S"}, {"user", "Hello \"x\"\n"}}, "ignored");
        QCOMPARE(out, QString("Hi \"there\"\nline2 ") + QChar(0xe9));
        const HttpRequest &r = fake->seen[0];
        QCOMPARE(r.url.toString(), QString("http://h/v1/chat/completions"));
        QCOMPARE(r.method, QString("POST"));
        QCOMPARE(header(r, "Authorization"), QByteArray("Bearer sk-1"));
        QCOMPARE(header(r, "Content-Type"), QByteArray("application/json"));
        QCOMPARE(r.timeoutMs, 1000);
        QCOMPARE(r.body, expectedPlainBody());
    }
    void noApiKeyNoAuthHeader() {
        fake->fn = [](const HttpRequest &) { return ok(R"({"content":"x"})"); };
        auto c = make(false);
        c.chat({{"user", "a"}}, "");
        QCOMPARE(header(fake->seen[0], "Authorization"), QByteArray());
    }
    void chatUnexpectedResponse() {
        fake->fn = [](const HttpRequest &) { return ok("{\"oops\":1}", 500); };
        auto c = make();
        try { c.chat({{"user", "a"}}, ""); QFAIL("no throw"); }
        catch (const LLMError &e) { QCOMPARE(e.message(), QString("Unexpected response: {\"oops\":1}")); }
    }
    void transportErrorBecomesLLMError() {
        fake->fn = [](const HttpRequest &) { HttpResponse r; r.error = "Connection refused"; return r; };
        auto c = make();
        try { c.chat({{"user", "a"}}, ""); QFAIL("no throw"); }
        catch (const LLMError &e) { QCOMPARE(e.message(), QString("Connection refused")); }
    }
    void toolCallRoundTrip() {
        int n = 0;
        fake->fn = [&n](const HttpRequest &) {
            if (n++ == 0)
                return ok(firstToolCallReply());
            return ok(R"({"choices":[{"message":{"content":"done"}}]})");
        };
        auto c = make();
        QVERIFY(c.supportsTools());
        ToolSpec t{"read", "Read a file", QJsonObject{{"type", "object"}}, false};
        AgentReply r1 = c.chatWithTools("SYS", {AgentMessage::user("go")}, {t});
        QVERIFY(r1.hasToolCalls());
        QCOMPARE(r1.text, QString());
        QCOMPARE(r1.toolCalls.size(), 2);
        QCOMPARE(r1.toolCalls[0].id, QString("c1"));
        QCOMPARE(r1.toolCalls[0].argumentsJson, QString("{\"path\":\"a\"}"));
        QVERIFY(r1.toolCalls[1].id.startsWith("call_"));
        QCOMPARE(r1.toolCalls[1].argumentsJson, QString("{\"k\":1}"));

        QJsonObject b1 = obj(fake->seen[0].body);
        QCOMPARE(b1["max_completion_tokens"].toInt(), 128000);
        QCOMPARE(b1["messages"].toArray()[0].toObject()["role"].toString(), QString("system"));
        QJsonObject tool = b1["tools"].toArray()[0].toObject();
        QCOMPARE(tool["type"].toString(), QString("function"));
        QCOMPARE(tool["function"].toObject()["name"].toString(), QString("read"));

        AgentReply r2 = c.chatWithTools("SYS", {AgentMessage::user("go"),
                                                AgentMessage::assistant("", {r1.toolCalls[0]}),
                                                AgentMessage::toolResult("c1", "file text")}, {t});
        QCOMPARE(r2.text, QString("done"));
        QVERIFY(!r2.hasToolCalls());
        QJsonArray m = obj(fake->seen[1].body)["messages"].toArray();
        QCOMPARE(m.size(), 4);
        QJsonObject a = m[2].toObject();
        QVERIFY(a["content"].isNull());
        QCOMPARE(a["tool_calls"].toArray()[0].toObject()["function"].toObject()["arguments"].toString(),
                 QString("{\"path\":\"a\"}"));
        QJsonObject tr = m[3].toObject();
        QCOMPARE(tr["role"].toString(), QString("tool"));
        QCOMPARE(tr["tool_call_id"].toString(), QString("c1"));
        QCOMPARE(tr["content"].toString(), QString("file text"));
    }
    void errorMapping() {
        auto c = make();
        auto expect = [&](int status, const QByteArray &body, const QString &msg, bool toolsUnsupported) {
            fake->fn = [=](const HttpRequest &) { return ok(body, status); };
            try { c.chatWithTools("", {AgentMessage::user("x")}, {}); QFAIL("no throw"); }
            catch (const ToolsUnsupportedError &e) { QVERIFY(toolsUnsupported); QCOMPARE(e.message(), msg); }
            catch (const LLMError &e) { QVERIFY(!toolsUnsupported); QCOMPARE(e.message(), msg); }
        };
        expect(401, "{\"error\":\"bad key\"}", "HTTP 401: {\"error\":\"bad key\"}", false);
        expect(400, "model foo Does Not Support Tools", "model foo Does Not Support Tools", true);
        expect(400, "tool use is not supported here", "tool use is not supported here", true);
        expect(200, "{\"error\":{\"message\":\"boom\"}}", "Error: {\"message\":\"boom\"}", false);
        expect(200, "{\"choices\":[]}", "Unexpected response: {\"choices\":[]}", false);
        expect(500, QByteArray(400, 'z'), "HTTP 500: " + QString(300, 'z'), false);
    }
    void switchesToResponsesApi() {
        fake->fn = [](const HttpRequest &r) {
            if (r.url.path().endsWith("/chat/completions"))
                return ok(R"({"error":{"message":"Use /v1/responses for this model"}})", 404);
            return ok(R"({"output":[{"type":"reasoning"},{"type":"message","content":[{"type":"output_text","text":"A"},)"
                      R"({"type":"output_text","text":"B"}]},{"type":"function_call","call_id":"f1","name":"t","arguments":"{}"}]})");
        };
        auto c = make();
        AgentReply r = c.chatWithTools("SYS", {AgentMessage::user("u"),
                                               AgentMessage::assistant("hm", {{"f0", "t", "{\"a\":1}"}}),
                                               AgentMessage::toolResult("f0", "res")}, {});
        QCOMPARE(r.text, QString("A\nB"));
        QCOMPARE(r.toolCalls.size(), 1);
        QCOMPARE(r.toolCalls[0].id, QString("f1"));
        QVERIFY(c.usesResponsesApi());
        QCOMPARE(fake->seen.size(), 2);
        QJsonObject b = obj(fake->seen[1].body);
        QCOMPARE(fake->seen[1].url.toString(), QString("http://h/v1/responses"));
        QCOMPARE(b["instructions"].toString(), QString("SYS"));
        QCOMPARE(b["store"].toBool(true), false);
        QJsonArray in = b["input"].toArray();
        QCOMPARE(in.size(), 4);
        QCOMPARE(in[2].toObject()["type"].toString(), QString("function_call"));
        QCOMPARE(in[3].toObject()["type"].toString(), QString("function_call_output"));
        // next call goes straight to /responses
        c.chatWithTools("", {AgentMessage::user("u")}, {});
        QCOMPARE(fake->seen.size(), 3);
    }
    void listModels() {
        fake->fn = [](const HttpRequest &) { return ok(R"({"data":[{"id":"m1"},{"id":"m2"}]})"); };
        auto c = make();
        QCOMPARE(c.listModels(), QStringList({"m1", "m2"}));
        QCOMPARE(fake->seen[0].url.toString(), QString("http://h/v1/models"));
        QCOMPARE(fake->seen[0].method, QString("GET"));
        fake->fn = [](const HttpRequest &) { return ok("nope", 500); };
        QVERIFY(c.listModels().isEmpty());
        fake->fn = [](const HttpRequest &) { return ok("not json"); };
        QVERIFY(c.listModels().isEmpty());
    }
    void endToEndWithMockServer() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &r) {
            if (r.path == "/v1/models") return MockReply{200, R"({"data":[{"id":"zz"}]})", {}};
            return MockReply{200, R"({"choices":[{"message":{"content":"pong"}}]})", {}};
        });
        OpenAIClient c(s.baseUrl() + "/v1", "k", "m");
        QCOMPARE(c.chat({{"user", "ping"}}, ""), QString("pong"));
        QCOMPARE(c.listModels(), QStringList({"zz"}));
        QCOMPARE(s.requests()[0].headers.value("authorization"), QByteArray("Bearer k"));
    }
    void cancelThroughClient() {
        MockHttpServer s;
        s.setHandler([](const MockRequest &) { MockReply r; r.hang = true; return r; });
        OpenAIClient c(s.baseUrl(), "k", "m");
        CancelToken tok = makeCancelToken();
        c.setCancelToken(tok);
        std::thread th([tok] { QThread::msleep(200); tok->store(true); });
        try { c.chat({{"user", "x"}}, ""); QFAIL("no throw"); }
        catch (const LLMError &e) { QCOMPARE(e.message(), QString("Request cancelled")); }
        th.join();
    }
};

QTEST_GUILESS_MAIN(OpenAIClientTest)
#include "test_openaiclient.moc"
