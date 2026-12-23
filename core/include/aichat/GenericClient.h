// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/GenericVendorConfig.h"
#include "aichat/LLMClient.h"

#include <memory>

namespace aichat {

/// LLMClient for the Generic (YAML-configured) vendor. Port of GenericClient.java.
class GenericClient : public LLMClient {
public:
    GenericClient(QString apiKey, QString model, std::shared_ptr<HttpClient> http = nullptr);

    /// Reloads generic.yml on every call (so edits apply), sends the latest user prompt and the
    /// full history as the configured template needs. Throws LLMError.
    QString chat(const QList<ChatMessage> &messages, const QString &systemPrompt) override;
    bool supportsTools() const override { return false; }
    QStringList listModels() override;

    /// The underlying config (for resetGuid on Clear). Null until the first chat()/listModels().
    std::shared_ptr<GenericVendorConfig> config() const { return m_config; }

private:
    QString m_apiKey;
    QString m_model;
    std::shared_ptr<HttpClient> m_http;
    std::shared_ptr<GenericVendorConfig> m_config;
};

/// Java installConfigToDesktop(): copies the bundled example configs (config-index.txt) to
/// <homeDir>/Desktop/AI Config Examples. Does nothing if <homeDir>/Desktop does not exist or the
/// destination folder already exists. Best effort; returns true only if files were copied.
/// Java calls it once when the chat panel is created.
bool copyGenericConfigExamples(const QString &homeDir);

}  // namespace aichat
