#include "aichat/VendorRegistry.h"
#include <QtTest>

using aichat::VendorRegistry;

class VendorRegistryTest : public QObject {
    Q_OBJECT
private slots:
    void listsAllVendorsInFileOrder() {
        const QStringList expected = {
            "Alibaba", "Amazon Bedrock", "Anthropic", "Cerebras", "DeepSeek", "Generic", "Generic OpenAI API",
            "Google", "Groq", "IBM watsonx", "Meta", "Microsoft Azure", "Mistral", "Moonshot AI", "Ollama",
            "OpenAI", "Perplexity", "xAI"};
        QCOMPARE(expected.size(), 18);
        QCOMPARE(VendorRegistry::vendorNames(), expected);
        QCOMPARE(VendorRegistry::vendors().size(), 18);
    }
    void clientTypes() {
        QCOMPARE(VendorRegistry::vendor("Anthropic")->clientType, QString("anthropic"));
        QCOMPARE(VendorRegistry::vendor(VendorRegistry::kGeneric)->clientType, QString("generic"));
        QCOMPARE(VendorRegistry::vendor(VendorRegistry::kGenericOpenAI)->clientType, QString("openai"));
        int openai = 0;
        for (const auto& v : VendorRegistry::vendors()) openai += v.clientType == "openai";
        QCOMPARE(openai, 16);
    }
    void fields() {
        const auto o = VendorRegistry::vendor("OpenAI");
        QVERIFY(o);
        QCOMPARE(o->baseUrl, QString("https://api.openai.com/v1"));
        QCOMPARE(o->apiKeyUrl, QString("https://platform.openai.com/api-keys"));
        QCOMPARE(o->embeddingModel, QString("text-embedding-3-small"));
        QVERIFY(o->supportsEmbeddings());
        const auto a = VendorRegistry::vendor("Anthropic");
        QVERIFY(!a->supportsEmbeddings());
        QVERIFY(a->embeddingModel.isNull());
        QCOMPARE(VendorRegistry::vendor("Bedrock-nope").has_value(), false);
        QCOMPARE(VendorRegistry::vendor("Microsoft Azure")->apiKeyUrl,
                 QString("https://portal.azure.com/#view/Microsoft_Azure_ProjectOxford/CognitiveServicesHub/~/OpenAI"));
        QCOMPARE(VendorRegistry::vendor("Generic")->baseUrl, QString(""));
    }
    void searchProviders() {
        const auto& p = VendorRegistry::searchProviders();
        QCOMPARE(p.size(), 2);
        QCOMPARE(p[0].name, QString("Brave Search"));
        QCOMPARE(p[0].type, QString("brave"));
        QCOMPARE(VendorRegistry::searchProvider("Tavily")->endpoint, QString("https://api.tavily.com/search"));
        QVERIFY(!VendorRegistry::searchProvider("nope"));
    }
    void parseDefaultsAndFilters() {
        QList<VendorRegistry::VendorInfo> v;
        QList<VendorRegistry::SearchProviderInfo> p;
        QVERIFY(VendorRegistry::parse("vendors:\n  - name: X\nsearchProviders:\n  - name: A\n    endpoint: ''\n", v, p));
        QCOMPARE(v.size(), 1);
        QCOMPARE(v[0].clientType, QString("openai"));
        QVERIFY(p.isEmpty()); // missing endpoint dropped
        QVERIFY(!VendorRegistry::parse("[: bad", v, p));
    }
};

QTEST_APPLESS_MAIN(VendorRegistryTest)
#include "test_vendorregistry.moc"
