// (c) 2026 Glowing Cat Software
#pragma once
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

namespace aichat {

/**
 * Registry of AI vendor configurations loaded from the embedded ai_vendors.yml
 * (same file as the Java library). Vendors and search providers keep file order.
 * Special vendor names: "Generic" (clientType "generic", YAML-configured) and
 * "Generic OpenAI API" (clientType "openai", user-supplied endpoint).
 */
class VendorRegistry {
public:
    struct VendorInfo {
        QString name;
        QString apiKeyUrl;
        QString baseUrl;
        QString clientType;      ///< "openai", "anthropic" or "generic"
        QString embeddingModel;  ///< null/empty when the vendor has no embeddings

        bool supportsEmbeddings() const { return !embeddingModel.isEmpty(); }
    };

    struct SearchProviderInfo {
        QString name;
        QString type;       ///< "brave" or "tavily"
        QString endpoint;
        QString apiKeyUrl;
    };

    static constexpr const char* kGeneric = "Generic";
    static constexpr const char* kGenericOpenAI = "Generic OpenAI API";

    /** All vendors in file order. */
    static const QList<VendorInfo>& vendors();
    /** Vendor by name, or nullopt if not found. */
    static std::optional<VendorInfo> vendor(const QString& name);
    /** All vendor names in order. */
    static QStringList vendorNames();

    /** Web search providers in file order. */
    static const QList<SearchProviderInfo>& searchProviders();
    /** Search provider by name, or nullopt if not configured. */
    static std::optional<SearchProviderInfo> searchProvider(const QString& name);

    /** Parses registry YAML (exposed for tests). Returns false on a parse error. */
    static bool parse(const QByteArray& yaml, QList<VendorInfo>& vendors, QList<SearchProviderInfo>& providers);
};

} // namespace aichat
