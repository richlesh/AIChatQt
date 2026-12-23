// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/DocumentChunk.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <vector>

namespace aichat {

/// Vector index with cosine-similarity search, port of EmbeddingIndex.java.
class EmbeddingIndex {
public:
    EmbeddingIndex() = default;
    EmbeddingIndex(const QList<DocumentChunk> &chunks, std::vector<std::vector<float>> embeddings);

    /// Top-K chunks by cosine similarity (ties keep chunk order). Throws std::runtime_error if an
    /// embedding is missing (empty), which Java surfaces as a NullPointerException.
    QList<DocumentChunk> retrieve(const std::vector<float> &queryEmbedding, int topK) const;
    const QList<DocumentChunk> &chunks() const { return m_chunks; }
    const std::vector<std::vector<float>> &embeddings() const { return m_embeddings; }

    static double cosineSimilarity(const std::vector<float> &a, const std::vector<float> &b);

    /// Cache metadata stored in the header: the key identifies the embedding configuration
    /// (base URL + configured model), `usedModel` is the model that actually produced the vectors.
    struct CacheKey {
        QByteArray fingerprint;  ///< app version + document set
        QString baseUrl;
        QString configuredModel;
        QString usedModel;
    };
    bool save(const QString &path, const CacheKey &key) const;
    /// Returns false if missing, corrupt, or fingerprint/baseUrl/configuredModel differ.
    /// On success `key.usedModel` is filled from the file.
    static bool load(const QString &path, CacheKey &key, EmbeddingIndex &out);

private:
    QList<DocumentChunk> m_chunks;
    std::vector<std::vector<float>> m_embeddings;
};

}  // namespace aichat
