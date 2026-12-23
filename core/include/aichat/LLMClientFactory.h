// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/LLMClient.h"
#include "aichat/Preferences.h"

#include <memory>

namespace aichat {

/// Creates the LLMClient for the vendor in the preferences. Port of LLMClientFactory.java.
/// Throws LLMError when the configuration is unusable (for example no endpoint for
/// "Generic OpenAI API"). The "Generic" (YAML) vendor arrives in Stage 2 and throws for now.
class LLMClientFactory {
public:
    static std::shared_ptr<LLMClient> create(const Preferences &prefs,
                                             std::shared_ptr<HttpClient> http = nullptr);
};

}  // namespace aichat
