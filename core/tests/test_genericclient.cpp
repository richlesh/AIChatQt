// (c) 2026 Glowing Cat Software
#include "MockHttpServer.h"
#include "aichat/ConfigPaths.h"
#include "aichat/GenericClient.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace aichat;

namespace {
QString readData(const QString &name) {
    QFile f(QFINDTESTDATA("data/generic/" + name));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}
}  // namespace

class GenericClientTest : public QObject {
    Q_OBJECT
    QTemporaryDir home;

private slots:
    void init() {
        (void)GenericVendorConfig::defaultYaml();
        ConfigPaths::setHomeOverride(home.path());
        QFile::remove(ConfigPaths::file("generic.yml"));
    }
    void cleanupTestCase() { ConfigPaths::setHomeOverride(QString()); }

    void chatAgainstMockServer() {
        MockHttpServer server;
        QVERIFY(server.isListening());
        server.setHandler([](const MockRequest &) {
            MockReply r;
            r.body = "{\"choices\":[{\"message\":{\"content\":\"Hello \\\"you\\\"\"}}]}";
            return r;
        });
        QVERIFY(GenericVendorConfig::saveYamlString(readData("multi.yml").replace("@BASE@", server.baseUrl())));
        GenericClient c("KEY", "gpt-x");
        QVERIFY(!c.supportsTools());
        QVERIFY(!c.config());
        const QString out = c.chat({{"system", "S"}, {"user", "Hi"}}, QString());
        QCOMPARE(out, QString("Hello \"you\""));
        QCOMPARE(server.requests().size(), 1);
        const MockRequest &req = server.requests()[0];
        QCOMPARE(req.method, QByteArray("POST"));
        QCOMPARE(req.path, QByteArray("/v1/chat/completions"));
        QCOMPARE(req.headers.value("authorization"), QByteArray("Bearer KEY"));
        const QJsonObject body = QJsonDocument::fromJson(req.body).object();
        QCOMPARE(body["model"].toString(), QString("gpt-x"));
        QCOMPARE(body["messages"].toArray().size(), 2);
        QVERIFY(c.config());
    }

    void editsAreReloadedOnEveryChat() {
        MockHttpServer server;
        server.setHandler([](const MockRequest &) { MockReply r; r.body = "{\"r\":\"v\"}"; return r; });
        QVERIFY(GenericVendorConfig::saveYamlString(
            "Prompt:\n  URI: " + server.baseUrl() + "/one\n  Body: '${PROMPT}'\n  Response:\n    ContentPath: r\n"));
        GenericClient c("", "m");
        QCOMPARE(c.chat({{"user", "x"}}, QString()), QString("v"));
        QVERIFY(GenericVendorConfig::saveYamlString(
            "Prompt:\n  URI: " + server.baseUrl() + "/two\n  Body: '${PROMPT}'\n  Response:\n    ContentPath: r\n"));
        QCOMPARE(c.chat({{"user", "x"}, {"assistant", "y"}, {"user", "last one"}}, QString()), QString("v"));
        QCOMPARE(server.requests()[1].path, QByteArray("/two"));
        QCOMPARE(server.requests()[1].body, QByteArray("last one"));  // latest user prompt
    }

    void guidResetViaConfig() {
        GenericClient c("", "m");
        QVERIFY(GenericVendorConfig::saveYamlString("Prompt:\n  URI: http://127.0.0.1:1/x\n"));
        try { c.chat({{"user", "x"}}, QString()); } catch (const LLMError &) {}
        QVERIFY(c.config());
        const QString g = c.config()->guid();
        c.config()->resetGuid();
        QVERIFY(c.config()->guid() != g);
    }

    void emptyAndInvalidResponses() {
        MockHttpServer server;
        QString reply = "{\"r\":\"  \"}";
        server.setHandler([&](const MockRequest &) { MockReply r; r.body = reply.toUtf8(); return r; });
        QVERIFY(GenericVendorConfig::saveYamlString(
            "Prompt:\n  URI: " + server.baseUrl() + "/x\n  Response:\n    ContentPath: r\n"));
        GenericClient c("", "m");
        try { c.chat({{"user", "x"}}, QString()); QFAIL("no throw"); }
        catch (const LLMError &e) { QCOMPARE(e.message(), QString("Empty response from Generic vendor")); }
        reply = "{}";
        try { c.chat({{"user", "x"}}, QString()); QFAIL("no throw"); }
        catch (const LLMError &e) { QCOMPARE(e.message(), QString("Empty response from Generic vendor")); }

        QVERIFY(GenericVendorConfig::saveYamlString("Models: 1\n"));
        try { c.chat({{"user", "x"}}, QString()); QFAIL("no throw"); }
        catch (const LLMError &e) {
            QCOMPARE(e.message(), QString("Generic vendor not configured. Use Configure... in Preferences."));
        }
    }

    void toolsUnsupported() {
        GenericClient c("", "m");
        QVERIFY_THROWS_EXCEPTION(ToolsUnsupportedError, c.chatWithTools("", {}, {}));
    }

    void listModelsViaMockServer() {
        MockHttpServer server;
        server.setHandler([](const MockRequest &) { MockReply r; r.body = "{\"data\":[{\"id\":\"m1\"},{\"id\":\"m2\"}]}"; return r; });
        QVERIFY(GenericVendorConfig::saveYamlString(readData("multi.yml").replace("@BASE@", server.baseUrl())));
        GenericClient c("KEY", "m");
        QCOMPARE(c.listModels(), QStringList({"m1", "m2"}));
        QCOMPARE(server.requests()[0].method, QByteArray("GET"));
        QCOMPARE(server.requests()[0].path, QByteArray("/v1/models"));
    }

    void authExchangeOverRealHttp() {
        MockHttpServer server;
        server.setHandler([](const MockRequest &req) {
            MockReply r;
            if (req.path.startsWith("/identity")) r.body = "{\"access_token\":\"AT\",\"expires_in\":3600}";
            else r.body = "{\"choices\":[{\"message\":{\"content\":\"done\"}}]}";
            return r;
        });
        QVERIFY(GenericVendorConfig::saveYamlString(readData("auth.yml").replace("@BASE@", server.baseUrl())));
        GenericClient c("RAWKEY", "m");
        QCOMPARE(c.chat({{"user", "x"}}, QString()), QString("done"));
        QCOMPARE(c.chat({{"user", "y"}}, QString()), QString("done"));
        QCOMPARE(server.requests().size(), 3);  // token exchange once, cached afterwards
        QCOMPARE(server.requests()[0].body,
                 QByteArray("grant_type=urn:ibm:params:oauth:grant-type:apikey&apikey=RAWKEY"));
        QCOMPARE(server.requests()[1].headers.value("authorization"), QByteArray("Bearer AT"));
    }

    // ---- first-run example copy ----

    void copyExamplesToDesktop() {
        QTemporaryDir h;
        QVERIFY(!copyGenericConfigExamples(h.path()));  // no Desktop
        QVERIFY(QDir(h.path()).mkpath("Desktop"));
        QVERIFY(copyGenericConfigExamples(h.path()));
        const QDir dest(h.path() + "/Desktop/AI Config Examples");
        QVERIFY(dest.exists());
        QCOMPARE(dest.entryList(QDir::Files, QDir::Name),
                 QStringList({"Amazon_Bedrock.yml", "Anthropic_Claude.yml", "IBM_Watsonx.yml", "Microsoft_Azure.yml",
                              "OpenAI.yml"}));
        QFile f(dest.filePath("OpenAI.yml"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().contains("api.openai.com"));
        // second run: folder exists, nothing happens (user edits are kept)
        QVERIFY(f.remove());
        QVERIFY(!copyGenericConfigExamples(h.path()));
        QVERIFY(!QFile::exists(dest.filePath("OpenAI.yml")));
    }
};

QTEST_MAIN(GenericClientTest)
#include "test_genericclient.moc"
