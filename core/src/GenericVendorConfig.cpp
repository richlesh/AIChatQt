// (c) 2026 Glowing Cat Software
// STUB: replaced by the Stage 2 implementation. Behaves as "no Generic vendor configured".
#include "aichat/GenericVendorConfig.h"
#include "aichat/LLMClient.h"

#include <QUuid>

namespace aichat {

struct GenericVendorConfig::Impl {
    QString guid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    std::shared_ptr<HttpClient> http;
};

GenericVendorConfig::GenericVendorConfig(std::shared_ptr<HttpClient> http) : d(std::make_shared<Impl>()) {
    d->http = std::move(http);
    load();
}

QString GenericVendorConfig::defaultYaml() { return {}; }
QString GenericVendorConfig::loadYamlString() { return defaultYaml(); }
bool GenericVendorConfig::saveYamlString(const QString &) { return false; }
GenericVendorConfig::TrustStoreSettings GenericVendorConfig::trustStoreSettings() { return {}; }
bool GenericVendorConfig::applyTrustStore() { return false; }

void GenericVendorConfig::load() {}
bool GenericVendorConfig::isValid() const { return false; }
bool GenericVendorConfig::hasEmbeddingConfig() const { return false; }
QString GenericVendorConfig::embeddingUri() const { return {}; }
QString GenericVendorConfig::embeddingModel() const { return {}; }
QString GenericVendorConfig::conversationMode() const { return QStringLiteral("multi-turn"); }
void GenericVendorConfig::resetGuid() { d->guid = QUuid::createUuid().toString(QUuid::WithoutBraces); }
QString GenericVendorConfig::guid() const { return d->guid; }

QString GenericVendorConfig::callPrompt(const QString &, const QString &, const QString &,
                                        const QList<ChatMessage> &, const QString &, CancelToken) {
    throw LLMError("Generic vendor not configured. Use Configure... in Preferences.");
}
QStringList GenericVendorConfig::fetchModels(const QString &) { return {}; }

}  // namespace aichat
