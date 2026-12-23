// (c) 2026 Glowing Cat Software
#include "MockHttpServer.h"
#include "aichat/ConfigPaths.h"
#include "aichat/EmbeddingClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>
#include <functional>

using namespace aichat;

namespace {
template <class F> bool throwsRuntime(F f) {
    try { f(); } catch (const std::runtime_error &) { return true; }
    return false;
}
}  // namespace

namespace {
struct FakeHttp : HttpClient {
    QList<HttpRequest> seen;
    std::function<HttpResponse(const HttpRequest &)> fn;
    HttpResponse send(const HttpRequest &r, CancelToken) override { seen.append(r); return fn(r); }
};
HttpResponse reply(int status, const QByteArray &body) { HttpResponse r; r.status = status; r.body = body; return r; }
QByteArray header(const HttpRequest &r, const QByteArray &n) {
    for (const auto &h : r.headers) if (h.first == n) return h.second;
    return {};
}
QByteArray embResponse(int n, int dim = 2) {
    QByteArray b = "{\"object\":\"list\",\"data\":[";
    for (int i = 0; i < n; i++) {
        if (i) b += ",";
        b += "{\"object\":\"embedding\",\"index\":" + QByteArray::number(i) + ",\"embedding\":[";
        for (int d = 0; d < dim; d++) b += (d ? "," : "") + QByteArray::number(i + d * 0.5);
        b += "]}";
    }
    return b + "]}";
}
QJsonObject bodyOf(const HttpRequest &r) { return QJsonDocument::fromJson(r.body).object(); }
}  // namespace

class EmbeddingClientTest : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    std::shared_ptr<FakeHttp> fake;
private slots:
    void initTestCase() {
        ConfigPaths::setHomeOverride(home.path());
        // A generic.yml without an Embedding section (the built-in template has one).
        QVERIFY(ConfigPaths::writeString(ConfigPaths::file("generic.yml"),
                                         "Prompt:\n  URI: http://127.0.0.1:9/chat\n  Method: POST\n"));
    }

    void genericDefaultTemplateHasEmbeddings() {
        // Java: with no generic.yml the built-in template applies, and it has an Embedding section.
        const QString path = ConfigPaths::file("generic.yml");
        QFile::rename(path, path + ".bak");
        QVERIFY(EmbeddingClient::supportsEmbeddings("Generic"));
        Preferences p;
        p.llmVendor = "Generic";
        auto c = EmbeddingClient::fromPreferences(p, fake);
        QVERIFY(c);
        QCOMPARE(c->baseUrl(), QString("https://api.openai.com/v1"));
        QCOMPARE(c->model(), QString("text-embedding-3-small"));
        QFile::rename(path + ".bak", path);
    }
    void init() { fake = std::make_shared<FakeHttp>(); }

    void defaultModelsAndSupport() {
        QCOMPARE(EmbeddingClient::defaultModel("OpenAI"), QString("text-embedding-3-small"));
        QCOMPARE(EmbeddingClient::defaultModel("Ollama"), QString("nomic-embed-text"));
        QCOMPARE(EmbeddingClient::defaultModel("Google"), QString("text-embedding-004"));
        QCOMPARE(EmbeddingClient::defaultModel("Mistral"), QString("mistral-embed"));
        QCOMPARE(EmbeddingClient::defaultModel("Anthropic"), QString("text-embedding-3-small"));
        QCOMPARE(EmbeddingClient::defaultModel("NoSuchVendor"), QString("text-embedding-3-small"));
        QVERIFY(EmbeddingClient::supportsEmbeddings("OpenAI"));
        QVERIFY(EmbeddingClient::supportsEmbeddings("Ollama"));
        QVERIFY(!EmbeddingClient::supportsEmbeddings("Anthropic"));
        QVERIFY(!EmbeddingClient::supportsEmbeddings("Perplexity"));
        QVERIFY(!EmbeddingClient::supportsEmbeddings("NoSuchVendor"));
        QVERIFY(!EmbeddingClient::supportsEmbeddings("Generic"));  // GenericVendorConfig: no embedding section
    }

    void fromPreferences() {
        Preferences p;
        p.llmVendor = "Anthropic";
        QVERIFY(!EmbeddingClient::fromPreferences(p, fake));
        p.llmVendor = "Generic";
        QVERIFY(!EmbeddingClient::fromPreferences(p, fake));

        p.llmVendor = "OpenAI";
        p.llmApiKey = "k";
        auto c = EmbeddingClient::fromPreferences(p, fake);
        QVERIFY(c);
        QCOMPARE(c->baseUrl(), QString("https://api.openai.com/v1"));
        QCOMPARE(c->model(), QString("text-embedding-3-small"));

        p.llmVendor = "Ollama";
        c = EmbeddingClient::fromPreferences(p, fake);
        QVERIFY(c);
        QCOMPARE(c->model(), QString("nomic-embed-text"));
        QVERIFY(c->baseUrl().startsWith("http://"));

        p.llmVendor = "Generic OpenAI API";
        p.llmEndpoint = "  ";
        QVERIFY(!EmbeddingClient::fromPreferences(p, fake));
        p.llmEndpoint = "http://example.test/v1/";
        c = EmbeddingClient::fromPreferences(p, fake);
        QVERIFY(c);
        QCOMPARE(c->baseUrl(), QString("http://example.test/v1"));
    }

    void requestShapeAndParsing() {
        fake->fn = [](const HttpRequest &) { return reply(200, embResponse(2, 3)); };
        EmbeddingClient c("http://h/v1", "sk-1", "m", fake);
        const auto vecs = c.embedBatch({"a \"q\"\n", "b"});
        QCOMPARE(vecs.size(), size_t(2));
        QCOMPARE(vecs[0], (std::vector<float>{0.0f, 0.5f, 1.0f}));
        QCOMPARE(vecs[1], (std::vector<float>{1.0f, 1.5f, 2.0f}));
        QCOMPARE(fake->seen.size(), 1);
        const HttpRequest &r = fake->seen[0];
        QCOMPARE(r.method, QString("POST"));
        QCOMPARE(r.url.toString(), QString("http://h/v1/embeddings"));
        QCOMPARE(header(r, "Authorization"), QByteArray("Bearer sk-1"));
        QCOMPARE(header(r, "Content-Type"), QByteArray("application/json"));
        QCOMPARE(r.body, QByteArray("{\"model\":\"m\",\"input\":[\"a \\\"q\\\"\\n\",\"b\"]}"));
    }

    void noAuthHeaderWithoutKey() {
        fake->fn = [](const HttpRequest &) { return reply(200, embResponse(1)); };
        EmbeddingClient c("http://h/v1", "", "m", fake);
        QCOMPARE(c.embed("x"), (std::vector<float>{0.0f, 0.5f}));
        QVERIFY(header(fake->seen[0], "Authorization").isEmpty());
    }

    void emptyResultAndBadNumber() {
        fake->fn = [](const HttpRequest &) { return reply(200, "{\"data\":[]}"); };
        EmbeddingClient c("http://h/v1", "", "m", fake);
        QVERIFY(c.embed("x").empty());
        fake->fn = [](const HttpRequest &) { return reply(200, "{\"data\":[{\"embedding\":[1,abc]}]}"); };
        QVERIFY(throwsRuntime([&] { c.embed("x"); }));
        fake->fn = [](const HttpRequest &) { return reply(200, "{\"data\":[{\"embedding\": [ 1e-3 , -2.5 ,]}]}"); };
        QCOMPARE(c.embed("x"), (std::vector<float>{0.001f, -2.5f}));  // trailing empty dropped like Java split
    }

    void errorMessageHasSnippet() {
        const QByteArray big = "oops " + QByteArray(500, 'z');
        fake->fn = [&](const HttpRequest &) { return reply(500, big); };
        EmbeddingClient c("http://h/v1", "", "m", fake);
        try {
            c.embed("x");
            QFAIL("expected throw");
        } catch (const std::runtime_error &e) {
            QCOMPARE(QString(e.what()), "Embedding API error 500: " + QString::fromUtf8(big.left(200)));
        }
        QCOMPARE(fake->seen.size(), 1);  // plain errors do not trigger model lookup
    }

    void transportErrorThrows() {
        fake->fn = [](const HttpRequest &) { HttpResponse r; r.error = "Connection refused"; return r; };
        EmbeddingClient c("http://h/v1", "", "m", fake);
        try {
            c.embed("x");
            QFAIL("expected throw");
        } catch (const std::runtime_error &e) {
            QCOMPARE(QString(e.what()), QString("Connection refused"));
        }
    }

    void missingModelPicksKnownByPriority() {
        fake->fn = [](const HttpRequest &r) {
            if (r.url.path().endsWith("/models"))
                return reply(200, "{\"data\":[{\"id\":\"llama3\"},{\"id\":\"all-minilm:latest\"},{\"id\":\"nomic-embed-text:latest\"},{\"id\":\"zzz-embed\"}]}");
            if (bodyOf(r)["model"].toString() == "wanted")
                return reply(404, "{\"error\":\"model 'wanted' not found, try pulling it first\"}");
            return reply(200, embResponse(1));
        };
        EmbeddingClient c("http://h/v1", "k", "wanted", fake);
        QCOMPARE(c.embed("x"), (std::vector<float>{0.0f, 0.5f}));
        QCOMPARE(c.model(), QString("nomic-embed-text:latest"));
        QCOMPARE(fake->seen.size(), 3);  // embeddings, models, embeddings
        QCOMPARE(fake->seen[1].method, QString("GET"));
        QCOMPARE(header(fake->seen[1], "Authorization"), QByteArray("Bearer k"));
        c.embed("y");
        QCOMPARE(fake->seen.size(), 4);
        QCOMPARE(bodyOf(fake->seen[3])["model"].toString(), QString("nomic-embed-text:latest"));
    }

    void missingModelFallsBackToAnyEmbedAndStatus400() {
        fake->fn = [](const HttpRequest &r) {
            if (r.url.path().endsWith("/models")) return reply(200, "{\"data\":[{\"id\":\"chat\"},{\"id\":\"My-Embed-X\"}]}");
            if (bodyOf(r)["model"].toString() == "wanted") return reply(400, "{\"error\":{\"code\":\"model_not_found\"}}");
            return reply(200, embResponse(1));
        };
        EmbeddingClient c("http://h/v1", "", "wanted", fake);
        c.embed("x");
        QCOMPARE(c.model(), QString("My-Embed-X"));
    }

    void missingModelNoReplacement() {
        fake->fn = [](const HttpRequest &r) {
            if (r.url.path().endsWith("/models")) return reply(200, "{\"data\":[{\"id\":\"llama3\"},{\"id\":\"wanted\"}]}");
            return reply(404, "model \"wanted\" does not exist");
        };
        EmbeddingClient c("http://h/v1", "", "wanted", fake);
        try {
            c.embed("x");
            QFAIL("expected throw");
        } catch (const std::runtime_error &e) {
            const QString m = e.what();
            QVERIFY2(m.startsWith("Embedding model 'wanted' not found at http://h/v1 and the server lists no other embedding model: Embedding API error 404"), qPrintable(m));
        }
        const int n = fake->seen.size();
        QVERIFY(throwsRuntime([&] { c.embed("x"); }));
        QCOMPARE(fake->seen.size(), n + 1);  // model list is fetched at most once
    }

    void notFoundNeedsModelMention() {
        fake->fn = [](const HttpRequest &) { return reply(404, "page not found"); };
        EmbeddingClient c("http://h/v1", "", "m", fake);
        try {
            c.embed("x");
            QFAIL("expected throw");
        } catch (const std::runtime_error &e) {
            QCOMPARE(QString(e.what()), QString("Embedding API error 404: page not found"));
        }
        QCOMPARE(fake->seen.size(), 1);
    }

    void realHttpAgainstMockServer() {
        MockHttpServer srv;
        QVERIFY(srv.isListening());
        srv.setHandler([](const MockRequest &r) {
            MockReply m;
            m.body = r.path == "/v1/embeddings" ? embResponse(2) : QByteArray("nope");
            return m;
        });
        EmbeddingClient c(srv.baseUrl() + "/v1", "k", "m");
        const auto v = c.embedBatch({"a", "b"});
        QCOMPARE(v.size(), size_t(2));
        QCOMPARE(srv.requests().size(), 1);
        QCOMPARE(srv.requests()[0].headers.value("authorization"), QByteArray("Bearer k"));
    }
};

QTEST_MAIN(EmbeddingClientTest)
#include "test_embeddingclient.moc"
