// (c) 2026 Glowing Cat Software
#include "aichat/VendorRegistry.h"

#include <QFile>
#include <yaml-cpp/yaml.h>

static void initVendorResources() { Q_INIT_RESOURCE(vendors); }

namespace aichat {

namespace {

struct Data {
    QList<VendorRegistry::VendorInfo> vendors;
    QList<VendorRegistry::SearchProviderInfo> providers;
};

QString scalar(const YAML::Node& n, const char* key, const QString& def = QString()) {
    const YAML::Node v = n[key];
    if (!v || !v.IsScalar()) return def;
    return QString::fromStdString(v.as<std::string>());
}

const Data& data() {
    static const Data d = [] {
        initVendorResources();
        Data r;
        QFile f(QStringLiteral(":/ai_vendors.yml"));
        if (f.open(QIODevice::ReadOnly)) VendorRegistry::parse(f.readAll(), r.vendors, r.providers);
        return r;
    }();
    return d;
}

} // namespace

bool VendorRegistry::parse(const QByteArray& yaml, QList<VendorInfo>& vendors, QList<SearchProviderInfo>& providers) {
    try {
        const YAML::Node root = YAML::Load(yaml.toStdString());
        if (!root.IsMap()) return false;
        const YAML::Node vl = root["vendors"];
        if (vl && vl.IsSequence()) {
            for (const YAML::Node& e : vl) {
                VendorInfo v;
                v.name = scalar(e, "name", QString(""));
                v.apiKeyUrl = scalar(e, "apiKeyUrl", QString(""));
                v.baseUrl = scalar(e, "baseUrl", QString(""));
                v.clientType = scalar(e, "clientType", QStringLiteral("openai"));
                v.embeddingModel = scalar(e, "embeddingModel");
                vendors.append(v);
            }
        }
        const YAML::Node pl = root["searchProviders"];
        if (pl && pl.IsSequence()) {
            for (const YAML::Node& e : pl) {
                SearchProviderInfo p;
                p.name = scalar(e, "name", QString(""));
                p.type = scalar(e, "type", QString(""));
                p.endpoint = scalar(e, "endpoint", QString(""));
                p.apiKeyUrl = scalar(e, "apiKeyUrl", QString(""));
                if (!p.name.isEmpty() && !p.endpoint.isEmpty()) providers.append(p);
            }
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

const QList<VendorRegistry::VendorInfo>& VendorRegistry::vendors() { return data().vendors; }

std::optional<VendorRegistry::VendorInfo> VendorRegistry::vendor(const QString& name) {
    for (const VendorInfo& v : data().vendors) {
        if (v.name == name) return v;
    }
    return std::nullopt;
}

QStringList VendorRegistry::vendorNames() {
    QStringList l;
    for (const VendorInfo& v : data().vendors) l << v.name;
    return l;
}

const QList<VendorRegistry::SearchProviderInfo>& VendorRegistry::searchProviders() { return data().providers; }

std::optional<VendorRegistry::SearchProviderInfo> VendorRegistry::searchProvider(const QString& name) {
    for (const SearchProviderInfo& p : data().providers) {
        if (p.name == name) return p;
    }
    return std::nullopt;
}

} // namespace aichat
