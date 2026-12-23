// (c) 2026 Glowing Cat Software
#include "aichat/LLMClientFactory.h"

#include "aichat/AnthropicClient.h"
#include "aichat/GenericClient.h"
#include "aichat/OpenAIClient.h"
#include "aichat/VendorRegistry.h"

namespace aichat {

std::shared_ptr<LLMClient> LLMClientFactory::create(const Preferences &prefs,
                                                    std::shared_ptr<HttpClient> http) {
    const QString vendor = prefs.llmVendor;
    const auto info = VendorRegistry::vendor(vendor);

    if (info && info->clientType == "generic")
        return std::make_shared<GenericClient>(prefs.llmApiKey, prefs.llmModel, http);

    if (info && info->clientType == "anthropic")
        return std::make_shared<AnthropicClient>(prefs.llmApiKey, prefs.llmModel,
                                                 QStringLiteral("https://api.anthropic.com/v1"), http);

    QString baseUrl;
    if (vendor == VendorRegistry::kGenericOpenAI) {
        QString ep = prefs.llmEndpoint;
        if (ep.trimmed().isEmpty()) throw LLMError("No endpoint configured for Generic OpenAI API");
        if (ep.endsWith('/')) ep.chop(1);
        baseUrl = ep;
    } else if (info && !info->baseUrl.isEmpty()) {
        baseUrl = info->baseUrl;
    } else {
        baseUrl = "https://api.openai.com/v1";
    }

    // Java uses a 1200 s timeout for every OpenAI-compatible vendor (local models load slowly).
    auto client = std::make_shared<OpenAIClient>(baseUrl, prefs.llmApiKey, prefs.llmModel, 1200 * 1000, http);
    client->withResponsesApi(vendor == "OpenAI");
    return client;
}

}  // namespace aichat
