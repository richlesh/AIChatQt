// (c) 2026 Glowing Cat Software
#include "aichat/EmbeddingClient.h"

#include "aichat/GenericVendorConfig.h"
#include "aichat/JsonUtil.h"
#include "aichat/VendorRegistry.h"

#include <QRegularExpression>

namespace aichat {

const QStringList &EmbeddingClient::knownEmbeddingModels() {
    static const QStringList kModels = {
        "qwen3-embedding",         // Qwen3-Embedding 0.6B-8B, top open model on MTEB
        "text-embedding-3-large",  // OpenAI
        "text-embedding-004",      // Google Gemini
        "embeddinggemma",          // Google, strongest under 1B parameters
        "mxbai-embed-large",       // mixedbread.ai
        "bge-m3",                  // BAAI, multilingual
        "nomic-embed-text",        // Nomic
        "text-embedding-3-small",  // OpenAI
        "snowflake-arctic-embed",  // Snowflake
        "all-minilm"};             // MiniLM-L6, smallest and weakest
    return kModels;
}

QString EmbeddingClient::defaultModel(const QString &vendor) {
    const auto info = VendorRegistry::vendor(vendor);
    if (info && !info->embeddingModel.isEmpty()) return info->embeddingModel;
    return QStringLiteral("text-embedding-3-small");
}

bool EmbeddingClient::supportsEmbeddings(const QString &vendor, std::shared_ptr<HttpClient> http) {
    if (vendor == QLatin1String("Generic")) {
        GenericVendorConfig config(std::move(http));
        config.load();
        return config.hasEmbeddingConfig();
    }
    const auto info = VendorRegistry::vendor(vendor);
    return info && info->supportsEmbeddings();
}

EmbeddingClient::EmbeddingClient(const QString &baseUrl, const QString &apiKey, const QString &model,
                                 std::shared_ptr<HttpClient> http)
    : m_baseUrl(baseUrl), m_apiKey(apiKey), m_model(model), m_http(std::move(http)) {
    if (!m_http) m_http = makeDefaultHttpClient();
}

std::shared_ptr<EmbeddingClient> EmbeddingClient::fromPreferences(const Preferences &prefs,
                                                                  std::shared_ptr<HttpClient> http) {
    const QString vendor = prefs.llmVendor;
    if (!supportsEmbeddings(vendor, http)) return nullptr;

    if (vendor == QLatin1String("Generic")) {
        GenericVendorConfig config(http);
        config.load();
        if (!config.hasEmbeddingConfig()) return nullptr;
        const QString uri = config.embeddingUri();
        const QString suffix = QStringLiteral("/embeddings");
        const QString baseUrl = uri.endsWith(suffix) ? uri.left(uri.size() - suffix.size()) : uri;
        return std::make_shared<EmbeddingClient>(baseUrl, prefs.llmApiKey, config.embeddingModel(), http);
    }

    const auto info = VendorRegistry::vendor(vendor);
    QString baseUrl;
    if (vendor == QLatin1String("Generic OpenAI API")) {
        QString ep = prefs.llmEndpoint;
        if (ep.trimmed().isEmpty()) return nullptr;
        if (ep.endsWith(QLatin1Char('/'))) ep.chop(1);
        baseUrl = ep;
    } else if (info && !info->baseUrl.isEmpty()) {
        baseUrl = info->baseUrl;
    } else {
        baseUrl = QStringLiteral("https://api.openai.com/v1");
    }
    return std::make_shared<EmbeddingClient>(baseUrl, prefs.llmApiKey, defaultModel(vendor), http);
}

QString EmbeddingClient::model() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_model;
}

void EmbeddingClient::setModel(const QString &model) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_model = model;
}

std::vector<float> EmbeddingClient::embed(const QString &text) {
    auto results = embedBatch(QStringList{text});
    return results.empty() ? std::vector<float>() : results.front();
}

std::vector<std::vector<float>> EmbeddingClient::embedBatch(const QStringList &texts) {
    try {
        return requestEmbeddings(texts, model());
    } catch (const ModelNotFound &e) {
        const QString replacement = findFallbackModel(e.model);
        if (replacement.isNull()) {
            throw std::runtime_error(("Embedding model '" + e.model + "' not found at " + m_baseUrl +
                                      " and the server lists no other embedding model: " +
                                      QString::fromUtf8(e.what()))
                                         .toStdString());
        }
        setModel(replacement);
        return requestEmbeddings(texts, replacement);
    }
}

std::vector<std::vector<float>> EmbeddingClient::requestEmbeddings(const QStringList &texts, const QString &model) {
    QString body = "{\"model\":\"" + model + "\",\"input\":[";
    for (int i = 0; i < texts.size(); i++) {
        if (i > 0) body += ",";
        body += JsonUtil::jsonString(texts[i]);
    }
    body += "]}";

    HttpRequest req;
    req.method = "POST";
    req.url = QUrl(m_baseUrl + "/embeddings");
    req.headers.append(qMakePair(QByteArray("Content-Type"), QByteArray("application/json")));
    if (!m_apiKey.isEmpty()) req.headers.append(qMakePair(QByteArray("Authorization"), ("Bearer " + m_apiKey).toUtf8()));
    req.body = body.toUtf8();
    req.timeoutMs = 60000;

    const HttpResponse resp = m_http->send(req);
    if (resp.status == 0) {
        throw std::runtime_error((resp.error.isEmpty() ? QStringLiteral("no response") : resp.error).toStdString());
    }
    const QString respBody = QString::fromUtf8(resp.body);
    if (resp.status != 200) {
        const QString snippet = respBody.left(200);
        const std::string msg = ("Embedding API error " + QString::number(resp.status) + ": " + snippet).toStdString();
        if (isModelNotFound(resp.status, respBody)) throw ModelNotFound(model, msg);
        throw std::runtime_error(msg);
    }
    return parseEmbeddingResponse(respBody);
}

bool EmbeddingClient::isModelNotFound(int status, const QString &body) {
    const QString b = body.toLower();
    if (b.contains("model_not_found")) return true;
    const bool mentionsModel = b.contains("model");
    const bool notFound = b.contains("not found") || b.contains("does not exist") || b.contains("unknown model");
    return (status == 404 || status == 400) && mentionsModel && notFound;
}

QString EmbeddingClient::findFallbackModel(const QString &missing) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_fallbackTried) return missing == m_model ? QString() : m_model;
    m_fallbackTried = true;
    QStringList ids;
    try {
        // listModelIds does not touch the mutex-guarded state.
        ids = listModelIds();
    } catch (const std::exception &) {
        return QString();
    }
    for (const QString &known : knownEmbeddingModels()) {
        for (const QString &id : ids) {
            if (id != missing && (id == known || id.startsWith(known + ":"))) return id;
        }
    }
    for (const QString &id : ids) {
        if (id != missing && id.toLower().contains("embed")) return id;
    }
    return QString();
}

QStringList EmbeddingClient::listModelIds() {
    HttpRequest req;
    req.method = "GET";
    req.url = QUrl(m_baseUrl + "/models");
    if (!m_apiKey.isEmpty()) req.headers.append(qMakePair(QByteArray("Authorization"), ("Bearer " + m_apiKey).toUtf8()));
    req.timeoutMs = 30000;
    const HttpResponse resp = m_http->send(req);
    if (resp.status == 0) throw std::runtime_error(resp.error.toStdString());
    if (resp.status != 200) return {};
    QStringList ids;
    static const QRegularExpression re(R"re("id"\s*:\s*"((?:[^"\\]|\\.)*)")re");
    auto it = re.globalMatch(QString::fromUtf8(resp.body));
    while (it.hasNext()) ids.append(it.next().captured(1));
    return ids;
}

std::vector<std::vector<float>> EmbeddingClient::parseEmbeddingResponse(const QString &json) {
    std::vector<std::vector<float>> results;
    static const QRegularExpression re(R"("embedding"\s*:\s*\[([^\]]+)\])");
    auto it = re.globalMatch(json);
    while (it.hasNext()) {
        QStringList nums = it.next().captured(1).split(',', Qt::KeepEmptyParts);
        while (!nums.isEmpty() && nums.last().isEmpty()) nums.removeLast();  // Java split drops trailing empties
        std::vector<float> vec;
        vec.reserve(static_cast<size_t>(nums.size()));
        for (const QString &n : nums) {
            bool ok = false;
            const float f = n.trimmed().toFloat(&ok);
            if (!ok) throw std::runtime_error(("For input string: \"" + n.trimmed() + "\"").toStdString());
            vec.push_back(f);
        }
        results.push_back(std::move(vec));
    }
    return results;
}

}  // namespace aichat
