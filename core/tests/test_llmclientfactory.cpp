#include "aichat/GenericClient.h"
#include "aichat/LLMClientFactory.h"
#include "aichat/AnthropicClient.h"
#include "aichat/OpenAIClient.h"
#include <QtTest>

using namespace aichat;

class FactoryTest : public QObject {
    Q_OBJECT
private slots:
    void openAiUsesResponsesApi() {
        Preferences p; p.llmVendor = "OpenAI"; p.llmApiKey = "k";
        auto c = LLMClientFactory::create(p);
        auto *o = dynamic_cast<OpenAIClient *>(c.get());
        QVERIFY(o); QVERIFY(o->usesResponsesApi());
    }
    void otherOpenAiCompatibleDoesNot() {
        Preferences p; p.llmVendor = "Groq";
        auto c = LLMClientFactory::create(p);
        auto *o = dynamic_cast<OpenAIClient *>(c.get());
        QVERIFY(o); QVERIFY(!o->usesResponsesApi());
    }
    void anthropic() {
        Preferences p; p.llmVendor = "Anthropic";
        auto c = LLMClientFactory::create(p);
        QVERIFY(dynamic_cast<AnthropicClient *>(c.get()));
    }
    void genericOpenAiNeedsEndpoint() {
        Preferences p; p.llmVendor = "Generic OpenAI API";
        QVERIFY_THROWS_EXCEPTION(LLMError, LLMClientFactory::create(p));
        p.llmEndpoint = "http://myserver:8000/v1/";
        auto c = LLMClientFactory::create(p);
        QVERIFY(dynamic_cast<OpenAIClient *>(c.get()));
    }
    void genericYamlClient() {
        Preferences p; p.llmVendor = "Generic";
        auto c = LLMClientFactory::create(p);
        QVERIFY(dynamic_cast<GenericClient *>(c.get()));
    }
};

QTEST_APPLESS_MAIN(FactoryTest)
#include "test_llmclientfactory.moc"
