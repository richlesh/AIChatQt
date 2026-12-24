// (c) 2026 Glowing Cat Software
#include "aichat/ConfigPaths.h"
#include "aichat/GenericVendorConfig.h"
#include "aichat/LLMClient.h"

#include <QFile>
#include <QFileInfo>
#include <QSslConfiguration>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

using namespace aichat;

namespace {

struct FakeHttp : HttpClient {
    struct Reply { int status = 200; QByteArray body; };
    QMap<QString, Reply> routes;   // by URL path
    QList<HttpRequest> seen;
    QString failWith;              // transport error
    HttpResponse send(const HttpRequest &r, CancelToken) override {
        seen.append(r);
        HttpResponse out;
        if (!failWith.isEmpty()) { out.error = failWith; return out; }
        const Reply rep = routes.value(r.url.path(), Reply{404, "no route"});
        out.status = rep.status;
        out.body = rep.body;
        return out;
    }
};

QString readData(const QString &name) {
    QFile f(QFINDTESTDATA("data/generic/" + name));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

QJsonObject firstHeaders(const HttpRequest &r) {
    static const QSet<QString> keep{"content-type", "authorization", "accept", "x-api-key"};
    QJsonObject o;
    for (const auto &h : r.headers) {
        const QString k = QString::fromUtf8(h.first).toLower();
        if (keep.contains(k)) o[k] = QString::fromUtf8(h.second);
    }
    return o;
}

}  // namespace

class GenericVendorConfigTest : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    std::shared_ptr<FakeHttp> fake;

    void useYaml(const QString &yaml) { QVERIFY(GenericVendorConfig::saveYamlString(yaml)); }
    QList<ChatMessage> msgs() {
        return {{"system", "Be \"brief\""}, {"user", "hi"}, {"assistant", "yo"}, {"user", "last"}};
    }

private slots:
    void init() {
        (void)GenericVendorConfig::defaultYaml();  // registers the Qt resources
        ConfigPaths::setHomeOverride(home.path());
        QFile::remove(ConfigPaths::file("generic.yml"));
        fake = std::make_shared<FakeHttp>();
    }
    void cleanupTestCase() { ConfigPaths::setHomeOverride(QString()); }

    // ---- defaults, shipped examples, YAML handling ----

    void defaultTemplateParses() {
        QVERIFY(GenericVendorConfig::defaultYaml().startsWith("# Generic LLM Vendor Configuration"));
        QCOMPARE(GenericVendorConfig::loadYamlString(), GenericVendorConfig::defaultYaml());
        GenericVendorConfig c(fake);
        QVERIFY(c.isValid());
        QCOMPARE(c.conversationMode(), QString("single-shot"));
        QVERIFY(c.hasEmbeddingConfig());
        QCOMPARE(c.embeddingUri(), QString("https://api.openai.com/v1/embeddings"));
        QCOMPARE(c.embeddingModel(), QString("text-embedding-3-small"));
        QVERIFY(!GenericVendorConfig::trustStoreSettings().isSet());
    }

    void shippedExamplesParse_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("embedding");
        for (const char *n : {"Amazon_Bedrock", "Anthropic_Claude", "IBM_Watsonx", "Microsoft_Azure", "OpenAI"})
            QTest::newRow(n) << QString(n) << QString("multi-turn") << (QString(n) != "Anthropic_Claude");
    }
    void shippedExamplesParse() {
        QFETCH(QString, name);
        QFETCH(QString, mode);
        QFETCH(bool, embedding);
        QFile f(":/config/" + name + ".yml");
        QVERIFY(f.open(QIODevice::ReadOnly));
        useYaml(QString::fromUtf8(f.readAll()));
        GenericVendorConfig c(fake);
        QVERIFY2(c.isValid(), qPrintable(name));
        QCOMPARE(c.conversationMode(), mode);
        if (name == "Anthropic_Claude") QVERIFY(c.conversationMode() != "");
        QCOMPARE(c.hasEmbeddingConfig(), embedding);
    }

    void invalidYamlIsNotValid() {
        useYaml("Prompt: [unclosed\n  : :");
        GenericVendorConfig c(fake);
        QVERIFY(!c.isValid());
        QVERIFY_THROWS_EXCEPTION(LLMError, c.callPrompt("k", "m", "p", {}, QString()));
        QCOMPARE(c.conversationMode(), QString("single-shot"));
        useYaml("Prompt: just text\n");
        c.load();
        QVERIFY(!c.isValid());
        useYaml("");
        c.load();  // empty document leaves sections untouched (Java behaviour): still invalid
        QVERIFY(!c.isValid());
        QVERIFY(!c.hasEmbeddingConfig());
    }

    void emptyDocumentKeepsPreviousSections() {
        useYaml(readData("path.yml").replace("@PATH@", "a").replace("@BASE@", "http://h"));
        GenericVendorConfig c(fake);
        QVERIFY(c.isValid());
        useYaml("# only a comment\n");
        c.load();
        QVERIFY(c.isValid());
        useYaml("- a\n- b\n");  // not a map: everything reset
        c.load();
        QVERIFY(!c.isValid());
    }

    void embeddingNeedsUriAndModel() {
        useYaml("Prompt:\n  URI: http://x\nEmbedding:\n  URI: http://e\n");
        GenericVendorConfig c(fake);
        QVERIFY(!c.hasEmbeddingConfig());
        QCOMPARE(c.embeddingUri(), QString("http://e"));
        QVERIFY(c.embeddingModel().isEmpty());
        useYaml("Prompt:\n  URI: http://x\nEmbedding:\n  URI: \" http://e \"\n  Model: \"  m \"\n");
        c.load();
        QVERIFY(c.hasEmbeddingConfig());
        QCOMPARE(c.embeddingUri(), QString("http://e"));
        QCOMPARE(c.embeddingModel(), QString("m"));
    }

    void saveIsOwnerOnly() {
        QVERIFY(GenericVendorConfig::saveYamlString("Prompt:\n  URI: http://x\n"));
        const QString path = ConfigPaths::file("generic.yml");
        QCOMPARE(GenericVendorConfig::loadYamlString(), QString("Prompt:\n  URI: http://x\n"));
#ifndef Q_OS_WIN
        QCOMPARE(QFile::permissions(path) & (QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther |
                                             QFileDevice::WriteOther | QFileDevice::ExeOwner),
                 QFileDevice::Permissions());
#endif
    }

    void trustStoreSettingsParsed() {
        useYaml("Prompt:\n  URI: http://x\nTrustStore:\n  Path: ~/ts/store.jks\n  Password: changeit\n");
        auto s = GenericVendorConfig::trustStoreSettings();
        QVERIFY(s.isSet());
        QCOMPARE(s.path, home.path() + "/ts/store.jks");
        QCOMPARE(s.password, QString("changeit"));
        QCOMPARE(s.type, QString("JKS"));
        useYaml("TrustStore:\n  Path: /abs/x.p12\n  Type: PKCS12\n");
        s = GenericVendorConfig::trustStoreSettings();
        QCOMPARE(s.path, QString("/abs/x.p12"));
        QCOMPARE(s.type, QString("PKCS12"));
        QVERIFY(s.password.isEmpty());
        useYaml("TrustStore:\n  Path: \"  \"\n");
        QVERIFY(!GenericVendorConfig::trustStoreSettings().isSet());
        useYaml("TrustStore: nope\n");
        QVERIFY(!GenericVendorConfig::trustStoreSettings().isSet());
        useYaml(": : bad [\n");
        QVERIFY(!GenericVendorConfig::trustStoreSettings().isSet());
    }

    void applyTrustStoreIgnoresMissingAndBadFiles() {
        useYaml("TrustStore:\n  Path: " + home.path() + "/missing.jks\n  Password: x\n");
        QVERIFY(!GenericVendorConfig::applyTrustStore());
        QFile bad(home.path() + "/bad.jks");
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("this is not a keystore");
        bad.close();
        useYaml("TrustStore:\n  Path: " + home.path() + "/bad.jks\n  Password: x\n");
        QVERIFY(!GenericVendorConfig::applyTrustStore());
        useYaml("Prompt:\n  URI: http://x\n");
        QVERIFY(!GenericVendorConfig::applyTrustStore());
    }

    void applyTrustStoreFailsClosedOnBadStore() {
        const QSslConfiguration saved = QSslConfiguration::defaultConfiguration();
        QFile bad(home.path() + "/bad2.jks");
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("this is not a keystore");
        bad.close();
        useYaml("TrustStore:\n  Path: " + home.path() + "/bad2.jks\n  Password: x\n");
        QVERIFY(!GenericVendorConfig::applyTrustStore());
        QVERIFY(!GenericVendorConfig::lastTrustStoreError().isEmpty());
        QVERIFY(QSslConfiguration::defaultConfiguration().caCertificates().isEmpty());
        useYaml("TrustStore:\n  Path: " + home.path() + "/missing.jks\n");
        QVERIFY(!GenericVendorConfig::applyTrustStore());
        QVERIFY(GenericVendorConfig::lastTrustStoreError().isEmpty());
        QSslConfiguration::setDefaultConfiguration(saved);
    }

    void applyTrustStoreInstallsJavaKeystore() {
        // Integration with TrustStore: a real keytool JKS replaces the default CA set.
        const QString jks = QFileInfo(QStringLiteral(__FILE__)).absolutePath() + "/data/truststore/trust.jks";
        QVERIFY(QFile::exists(jks));
        const QSslConfiguration saved = QSslConfiguration::defaultConfiguration();
        useYaml("TrustStore:\n  Path: " + jks + "\n  Password: changeit\n  Type: JKS\n");
        QVERIFY(GenericVendorConfig::applyTrustStore());
        const auto cas = QSslConfiguration::defaultConfiguration().caCertificates();
        QVERIFY(!cas.isEmpty());
        bool hasTestCa = false;
        for (const auto &c : cas)
            hasTestCa = hasTestCa || c.subjectInfo(QSslCertificate::CommonName).contains("AIChat Test CA");
        QVERIFY(hasTestCa);
        QSslConfiguration::setDefaultConfiguration(saved);
    }

    void guidResets() {
        GenericVendorConfig c(fake);
        const QString g = c.guid();
        QVERIFY(!QUuid(g).isNull());
        QVERIFY(!g.contains('{'));
        QCOMPARE(c.guid(), g);
        c.resetGuid();
        QVERIFY(c.guid() != g);
    }

    // ---- request building ----

    void requestBuiltSingleShot() {
        useYaml(readData("single.yml").replace("@BASE@", "http://h:81"));
        fake->routes["/api/conversation"] = {200, "{\"choices\":[{\"message\":{\"content\":\"ok\"}}]}"};
        GenericVendorConfig c(fake);
        QCOMPARE(c.callPrompt("T", "M", "say \"x\"\n", msgs(), QString()), QString("ok"));
        QCOMPARE(fake->seen.size(), 1);
        const HttpRequest &r = fake->seen[0];
        QCOMPARE(r.method, QString("POST"));
        QCOMPARE(r.url.toString(), QString("http://h:81/api/conversation"));
        QCOMPARE(r.timeoutMs, 1200 * 1000);
        QCOMPARE(r.headers.size(), 2);
        QCOMPARE(r.headers[0].first, QByteArray("Content-Type"));  // file order preserved
        QCOMPARE(r.headers[1], qMakePair(QByteArray("Authorization"), QByteArray("Basic T")));
        const QString body = QString::fromUtf8(r.body);
        QVERIFY(body.contains("\"model\": \"M\""));
        QVERIFY(body.contains("{\"role\": \"system\", \"content\": \"Be \\\"brief\\\"\"}"));
        QVERIFY(body.contains("{\"role\": \"user\", \"content\": \"say \\\"x\\\"\\n\"}"));
        QVERIFY(body.contains("\"conversation_guid\": \"" + c.guid() + "\""));
        c.resetGuid();
        (void)c.callPrompt("T", "M", "p", msgs(), QString());
        QVERIFY(QString::fromUtf8(fake->seen[1].body).contains(c.guid()));
    }

    void requestBuiltMultiTurn() {
        useYaml(readData("multi.yml").replace("@BASE@", "http://h:81"));
        fake->routes["/v1/chat/completions"] = {200, "{\"choices\":[{\"message\":{\"content\":\"yes\"}}]}"};
        GenericVendorConfig c(fake);
        QCOMPARE(c.conversationMode(), QString("multi-turn"));
        QCOMPARE(c.callPrompt("K", "gpt", "last", msgs(), QString()), QString("yes"));
        const QString body = QString::fromUtf8(fake->seen[0].body);
        QVERIFY(body.contains("\"messages\": [{\"role\":\"system\",\"content\":\"Be \\\"brief\\\"\"},"
                              "{\"role\":\"user\",\"content\":\"hi\"},{\"role\":\"assistant\",\"content\":\"yo\"},"
                              "{\"role\":\"user\",\"content\":\"last\"}],"));
    }

    void controlCharsAndUnicodeEscaped() {
        useYaml("Prompt:\n  URI: http://h/x\n  Body: '${PROMPT}|${SYSTEM_PROMPT}'\n  Response:\n    ContentPath: r\n");
        fake->routes["/x"] = {200, "{\"r\":1}"};
        GenericVendorConfig c(fake);
        c.callPrompt("", "", QString::fromUtf8("a\x01\b\f\r\t\\\"\xC3\xA9"), {{"system", "S\n"}}, QString());
        QCOMPARE(QString::fromUtf8(fake->seen[0].body),
                 QString::fromUtf8("a\\u0001\\b\\f\\r\\t\\\\\\\"\xC3\xA9|S\\n"));
    }

    void promptValueIsNotRescannedForLaterVariables() {
        // Java replaces ${PROMPT} before ${GUID}, but ${MESSAGES} last, so message text is never rescanned.
        useYaml("Prompt:\n  URI: http://h/x\n  Body: '${MESSAGES}'\n  Response:\n    ContentPath: r\n");
        fake->routes["/x"] = {200, "{\"r\":1}"};
        GenericVendorConfig c(fake);
        c.callPrompt("", "", "", {{"user", "${GUID} ${MODEL}"}}, QString());
        QCOMPARE(QString::fromUtf8(fake->seen[0].body), QString("[{\"role\":\"user\",\"content\":\"${GUID} ${MODEL}\"}]"));
    }

    void getMethodSendsNoBody() {
        useYaml("Prompt:\n  URI: http://h/x\n  Method: put\n  Body: abc\n  Response:\n    Other: 1\n");
        fake->routes["/x"] = {200, "raw"};
        GenericVendorConfig c(fake);
        QCOMPARE(c.callPrompt("", "", "", {}, QString()), QString("raw"));  // no ContentPath: whole body
        QCOMPARE(fake->seen[0].method, QString("GET"));
        QVERIFY(fake->seen[0].body.isEmpty());
    }

    void errors() {
        useYaml(readData("multi.yml").replace("@BASE@", "http://h"));
        GenericVendorConfig c(fake);
        fake->routes["/v1/chat/completions"] = {500, QByteArray(400, 'x')};
        try {
            c.callPrompt("", "", "", {}, QString());
            QFAIL("no throw");
        } catch (const LLMError &e) {
            QCOMPARE(e.message(), "HTTP 500: " + QString(300, 'x'));
        }
        fake->failWith = "Connection refused";
        try {
            c.callPrompt("", "", "", {}, QString());
            QFAIL("no throw");
        } catch (const LLMError &e) {
            QCOMPARE(e.message(), QString("Connection refused"));
        }
        useYaml("Prompt:\n  URI: http://h/x\n");
        c.load();
        fake->failWith.clear();
        fake->routes["/x"] = {200, "x"};
        try {
            c.callPrompt("", "", "", {}, QString());
            QFAIL("no throw");
        } catch (const LLMError &e) {
            QCOMPARE(e.message(), QString("No Response section in Generic vendor config"));
        }
    }

    void systemPromptFallbackWhenNoSystemMessage() {
        useYaml("Prompt:\n  URI: http://h/x\n  Body: '${SYSTEM_PROMPT}'\n  Response:\n    ContentPath: r\n");
        fake->routes["/x"] = {200, "{\"r\":1}"};
        GenericVendorConfig c(fake);
        c.callPrompt("", "", "", {{"user", "u"}}, "Sys \"p\"");
        QCOMPARE(QString::fromUtf8(fake->seen[0].body), QString("Sys \\\"p\\\""));
    }

    // ---- auth exchange ----

    void authExchangeAndCache() {
        useYaml(readData("auth.yml").replace("@BASE@", "http://h"));
        fake->routes["/identity/token"] = {200, "{\"access_token\":\"AT-1\",\"expires_in\":3600}"};
        fake->routes["/ml/v1/text/chat"] = {200, "{\"choices\":[{\"message\":{\"content\":\"ok\"}}]}"};
        GenericVendorConfig c(fake);
        QCOMPARE(c.callPrompt("RAW", "m", "p", msgs(), QString()), QString("ok"));
        QCOMPARE(fake->seen.size(), 2);
        QCOMPARE(fake->seen[0].url.path(), QString("/identity/token"));
        QCOMPARE(fake->seen[0].method, QString("POST"));
        QCOMPARE(fake->seen[0].timeoutMs, 15000);
        QCOMPARE(QString::fromUtf8(fake->seen[0].body), QString("grant_type=urn:ibm:params:oauth:grant-type:apikey&apikey=RAW"));
        QCOMPARE(fake->seen[1].headers.last(), qMakePair(QByteArray("Authorization"), QByteArray("Bearer AT-1")));
        // second call uses the cached token
        c.callPrompt("RAW", "m", "p", msgs(), QString());
        QCOMPARE(fake->seen.size(), 3);
        QCOMPARE(fake->seen[2].url.path(), QString("/ml/v1/text/chat"));
    }

    void authExchangeRepeatsWhenExpiring() {
        useYaml(readData("auth.yml").replace("@BASE@", "http://h"));
        fake->routes["/identity/token"] = {200, "{\"access_token\":\"AT-2\",\"expires_in\":30}"};  // inside the 60 s buffer
        fake->routes["/ml/v1/text/chat"] = {200, "{\"choices\":[{\"message\":{\"content\":\"ok\"}}]}"};
        GenericVendorConfig c(fake);
        c.callPrompt("RAW", "m", "p", msgs(), QString());
        c.callPrompt("RAW", "m", "p", msgs(), QString());
        QCOMPARE(fake->seen.size(), 4);
    }

    void authErrors() {
        useYaml(readData("auth.yml").replace("@BASE@", "http://h"));
        GenericVendorConfig c(fake);
        fake->routes["/identity/token"] = {401, QByteArray(300, 'e')};
        try {
            c.callPrompt("RAW", "m", "p", {}, QString());
            QFAIL("no throw");
        } catch (const LLMError &e) {
            QCOMPARE(e.message(), "Auth token exchange failed (HTTP 401): " + QString(200, 'e'));
        }
        fake->routes["/identity/token"] = {200, "{}"};
        try {
            c.callPrompt("RAW", "m", "p", {}, QString());
            QFAIL("no throw");
        } catch (const LLMError &e) {
            QCOMPARE(e.message(), QString("Failed to extract token from auth response"));
        }
        useYaml(readData("auth_noresp.yml").replace("@BASE@", "http://h"));
        c.load();
        try {
            c.callPrompt("RAW", "m", "p", {}, QString());
            QFAIL("no throw");
        } catch (const LLMError &e) {
            QCOMPARE(e.message(), QString("Auth section missing Response configuration"));
        }
        useYaml("Auth:\n  TokenURI: http://h/identity/token\n  Response:\n    Other: 1\nPrompt:\n  URI: http://h/x\n");
        c.load();
        try {
            c.callPrompt("RAW", "m", "p", {}, QString());
            QFAIL("no throw");
        } catch (const LLMError &e) {
            QCOMPARE(e.message(), QString("Auth section missing Response.TokenPath"));
        }
    }

    void authWithoutTokenUriUsesRawToken() {
        useYaml("Auth:\n  Method: POST\nPrompt:\n  URI: http://h/x\n  Headers:\n    Authorization: \"${AUTH_TOKEN}\"\n"
                "  Response:\n    ContentPath: r\n");
        fake->routes["/x"] = {200, "{\"r\":\"k\"}"};
        GenericVendorConfig c(fake);
        QCOMPARE(c.callPrompt("RAW", "", "", {}, QString()), QString("k"));
        QCOMPARE(fake->seen.size(), 1);
        QCOMPARE(fake->seen[0].headers[0].second, QByteArray("RAW"));
    }

    // ---- models ----

    void modelsListed() {
        useYaml(readData("multi.yml").replace("@BASE@", "http://h"));
        fake->routes["/v1/models"] = {200, "{\"data\":[{\"id\":\"a\"},{\"id\" : \"b\"},{\"x\":\"c\"}]}"};
        GenericVendorConfig c(fake);
        QCOMPARE(c.fetchModels("K"), QStringList({"a", "b"}));
        QCOMPARE(fake->seen[0].method, QString("GET"));
        QCOMPARE(fake->seen[0].timeoutMs, 15000);
        QCOMPARE(fake->seen[0].headers[0].second, QByteArray("Bearer K"));
        fake->routes["/v1/models"] = {500, "x"};
        QVERIFY(c.fetchModels("K").isEmpty());
        fake->failWith = "down";
        QVERIFY(c.fetchModels("K").isEmpty());
    }

    void modelsEmptyWithoutSection() {
        useYaml(readData("nosys.yml").replace("@BASE@", "http://h"));
        GenericVendorConfig c(fake);
        QVERIFY(c.fetchModels("K").isEmpty());
        QVERIFY(fake->seen.isEmpty());
    }

    // ---- golden comparison with the Java implementation ----

    void javaGolden_data() {
        QTest::addColumn<QJsonObject>("c");
        QFile f(QFINDTESTDATA("data/generic/golden.json"));
        QVERIFY2(f.open(QIODevice::ReadOnly), "golden.json missing");
        const QJsonArray arr = QJsonDocument::fromJson(f.readAll()).array();
        QVERIFY(arr.size() > 40);
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            QTest::newRow(qPrintable(o["name"].toString())) << o;
        }
    }
    void javaGolden() {
        QFETCH(QJsonObject, c);
        const QString goldenGuid = c["guid"].toString();
        useYaml(c["yaml"].toString().replace("@BASE@", "http://127.0.0.1:9"));
        const QJsonObject responses = c["responses"].toObject();
        for (auto it = responses.begin(); it != responses.end(); ++it) {
            const QJsonObject r = it.value().toObject();
            fake->routes[it.key()] = {r["status"].toInt(), r["body"].toString().toUtf8()};
        }
        QList<ChatMessage> messages;
        QString prompt;
        for (const QJsonValue &m : c["messages"].toArray()) {
            messages.append({m.toArray()[0].toString(), m.toArray()[1].toString()});
            if (messages.last().role == "user") prompt = messages.last().content;
        }
        GenericVendorConfig cfg(fake);
        const QString guid = cfg.guid();

        const QJsonArray expectedResults = c["results"].toArray();
        QCOMPARE(c["repeat"].toInt(), expectedResults.size());
        for (int i = 0; i < expectedResults.size(); i++) {
            const QJsonObject exp = expectedResults[i].toObject();
            QJsonObject got;
            try {
                if (c["op"].toString() == "models") {
                    QJsonArray a;
                    for (const QString &m : cfg.fetchModels(c["token"].toString())) a.append(m);
                    got["models"] = a;
                } else if (!cfg.isValid()) {
                    got["error"] = QString("Generic vendor not configured. Use Configure... in Preferences.");
                } else {
                    const QString r = cfg.callPrompt(c["token"].toString(), c["model"].toString(), prompt, messages, QString());
                    if (r.isNull()) got["null"] = true;
                    else got["result"] = r;
                }
            } catch (const LLMError &e) {
                got["error"] = e.message();
            }
            QCOMPARE(got, exp);
        }

        const QJsonArray expReqs = c["requests"].toArray();
        QCOMPARE(fake->seen.size(), expReqs.size());
        for (int i = 0; i < expReqs.size(); i++) {
            const QJsonObject e = expReqs[i].toObject();
            const HttpRequest &r = fake->seen[i];
            QCOMPARE(r.method, e["method"].toString());
            QString target = r.url.path(QUrl::FullyEncoded);
            if (r.url.hasQuery()) target += "?" + r.url.query(QUrl::FullyEncoded);
            QCOMPARE(target.replace(guid, "<G>"), QString(e["target"].toString()).replace(goldenGuid, "<G>"));
            QCOMPARE(firstHeaders(r), e["headers"].toObject());
            QCOMPARE(QString::fromUtf8(r.body).replace(guid, "<G>"),
                     QString(e["body"].toString()).replace(goldenGuid, "<G>"));
        }
    }
};

QTEST_APPLESS_MAIN(GenericVendorConfigTest)
#include "test_genericvendorconfig.moc"
