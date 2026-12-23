// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/HttpClient.h"
#include "aichat/Preferences.h"

#include <QString>
#include <QStringList>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace aichat {

/// OpenAI-compatible embeddings client (POST <baseUrl>/embeddings), port of EmbeddingClient.java.
/// Blocking; errors are thrown as std::runtime_error. If the server says the model does not exist,
/// the client lists <baseUrl>/models once and switches to a known embedding model it has.
class EmbeddingClient {
public:
    EmbeddingClient(const QString &baseUrl, const QString &apiKey, const QString &model,
                    std::shared_ptr<HttpClient> http = nullptr);

    static QString defaultModel(const QString &vendor);
    static bool supportsEmbeddings(const QString &vendor, std::shared_ptr<HttpClient> http = nullptr);
    /// Null if the vendor does not support embeddings or has no usable endpoint.
    static std::shared_ptr<EmbeddingClient> fromPreferences(const Preferences &prefs,
                                                            std::shared_ptr<HttpClient> http = nullptr);

    std::vector<float> embed(const QString &text);
    std::vector<std::vector<float>> embedBatch(const QStringList &texts);

    QString model() const;
    void setModel(const QString &model);  ///< used when a cache recorded a replacement model
    QString baseUrl() const { return m_baseUrl; }

    /// Known embedding model ids, best retrieval quality first.
    static const QStringList &knownEmbeddingModels();

private:
    struct ModelNotFound : std::runtime_error {
        QString model;
        ModelNotFound(const QString &m, const std::string &msg) : std::runtime_error(msg), model(m) {}
    };
    std::vector<std::vector<float>> requestEmbeddings(const QStringList &texts, const QString &model);
    static bool isModelNotFound(int status, const QString &body);
    QString findFallbackModel(const QString &missing);
    QStringList listModelIds();
    static std::vector<std::vector<float>> parseEmbeddingResponse(const QString &json);

    QString m_baseUrl, m_apiKey;
    QString m_model;
    bool m_fallbackTried = false;
    mutable std::mutex m_mutex;
    std::shared_ptr<HttpClient> m_http;
};

}  // namespace aichat
