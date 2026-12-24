// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/AgentMessage.h"
#include "aichat/HttpClient.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <memory>

namespace aichat {

/// YAML-configured vendor ("Generic"). Port of GenericVendorConfig.java. The YAML lives in
/// <config dir>/generic.yml (shared with the Java apps). Fixed interface: Stage 2 fills in the
/// implementation in GenericVendorConfig.cpp.
class GenericVendorConfig {
public:
    /// TrustStore section (Path with ~ expanded, Password, Type default "JKS").
    struct TrustStoreSettings {
        QString path;
        QString password;
        QString type = QStringLiteral("JKS");
        bool isSet() const { return !path.trimmed().isEmpty(); }
    };

    explicit GenericVendorConfig(std::shared_ptr<HttpClient> http = nullptr);  // calls load()

    /// Built-in template (Java DEFAULT_YAML, from generic_vendor.yml).
    static QString defaultYaml();
    /// generic.yml content, or defaultYaml() if missing/unreadable.
    static QString loadYamlString();
    /// Write generic.yml owner-only.
    static bool saveYamlString(const QString &yaml);
    /// TrustStore section of the saved YAML (empty settings if none or invalid YAML).
    static TrustStoreSettings trustStoreSettings();
    /// Java applyTrustStore(): if a TrustStore is configured and the file exists, replace the
    /// default CA set of QSslConfiguration::defaultConfiguration() with the store's certificates.
    /// Errors are ignored (returns false). Call early at startup.
    ///
    /// A configured store that exists but cannot be loaded (wrong password, corrupt, unsupported type)
    /// or holds no certificates fails closed like Java: an empty CA set is installed so HTTPS requests
    /// fail, and lastTrustStoreError() holds the reason. A missing file is ignored.
    static bool applyTrustStore();
    /// Reason of the last failed applyTrustStore() (empty after a success or a missing/unset store).
    static QString lastTrustStoreError();

    void load();
    bool isValid() const;
    bool hasEmbeddingConfig() const;
    QString embeddingUri() const;
    QString embeddingModel() const;
    QString conversationMode() const;  ///< "single-shot" or "multi-turn"

    void resetGuid();
    QString guid() const;

    /// Send one prompt as configured; returns the extracted content. Throws LLMError.
    QString callPrompt(const QString &authToken, const QString &model, const QString &prompt,
                       const QList<ChatMessage> &messages, const QString &systemPrompt,
                       CancelToken cancel = nullptr);
    /// Model list per the Models section; empty on failure or if not configured.
    QStringList fetchModels(const QString &authToken);

    struct Impl;

private:
    std::shared_ptr<Impl> d;
};

}  // namespace aichat
