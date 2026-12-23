// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/DocumentChunk.h"
#include "aichat/EmbeddingClient.h"
#include "aichat/EmbeddingIndex.h"
#include "aichat/HttpClient.h"
#include "aichat/KeywordIndex.h"
#include "aichat/Preferences.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>
#include <optional>

namespace aichat {

/// RAG document retriever, port of DocumentRetriever.java. Loads documents listed in index files,
/// chunks them and retrieves relevant chunks by embeddings (when the vendor supports them) or BM25.
///
/// Documents come from a ResourceLoader so a host can serve them from Qt resources or a directory.
/// The default loader reads Qt resources (":" + path), the equivalent of Java classpath resources.
class DocumentRetriever {
public:
    /// Returns the bytes for a resource path such as "/documentation/doc-index.txt", or nullopt.
    using ResourceLoader = std::function<std::optional<QByteArray>(const QString &path)>;

    static ResourceLoader qrcLoader();                           ///< ":" + path
    static ResourceLoader directoryLoader(const QString &root);  ///< root + path

    static constexpr int kChunkSize = 64 * 1024;
    static constexpr int kChunkOverlap = 1024;
    static constexpr int kBatchSize = 100;

    /// Cache files go to <cacheBaseDir>/embeddings/<vendor>.qcache or <cacheBaseDir>/keywords/<vendor>.qcache.
    DocumentRetriever(const QString &cacheBaseDir, const QStringList &indexPaths, int topK,
                      ResourceLoader loader = nullptr, std::shared_ptr<HttpClient> http = nullptr);

    /// True if the index is not built for this vendor, or its cache is missing/out of date
    /// (app version, document set or embedding configuration changed).
    bool needsInitialization(const Preferences &prefs) const;
    void initialize(const Preferences &prefs);
    /// Each result is "source:\ntext". Empty before initialize().
    QStringList retrieve(const QString &query);

    bool isInitialized() const { return m_initialized; }
    bool didEmbeddingFail() const { return m_embeddingFailed; }
    /// Error of the last failed embedding indexing; null QString if none.
    QString embeddingError() const { return m_embeddingError; }
    /// True when retrieve() currently uses embeddings.
    bool usesEmbeddings() const { return m_useEmbeddings; }

    /// User-facing notice for a failed embedding index (AIChatPanel text, English).
    struct EmbeddingHint {
        QString title;
        QString message;      ///< hint, plus "\n\n" + error when the error is not blank
        bool informational;   ///< true for the Ollama pull hint, false for the generic warning
    };
    static EmbeddingHint embeddingHint(const QString &vendor, const QString &error);

    /// HTML documents listed in the index files, stripped and concatenated ("\n\n## file\n\n" + text).
    static QString loadAndStripDocuments(const QStringList &indexPaths, ResourceLoader loader = nullptr);

    /// Chunking, exposed for tests.
    static QList<DocumentChunk> chunkText(const QString &source, const QString &text);
    static QList<DocumentChunk> chunkMarkdownBySections(const QString &filename, const QString &md);
    static QList<DocumentChunk> chunkHtmlBySections(const QString &filename, const QString &html);
    static QString stripHtml(const QString &html);

private:
    /// Loads and chunks all documents; `fingerprint` (optional) receives app version + document set hash.
    QList<DocumentChunk> loadAndChunkDocuments(QByteArray *fingerprint = nullptr) const;
    QString cachePath(const QString &type, const QString &vendor) const;
    void initEmbeddingIndex(const QList<DocumentChunk> &chunks, const QString &safeVendor, const QByteArray &fp);
    void initKeywordIndex(const QList<DocumentChunk> &chunks, const QString &safeVendor, const QByteArray &fp);

    QString m_cacheBaseDir;
    QStringList m_indexPaths;
    int m_topK;
    ResourceLoader m_loader;
    std::shared_ptr<HttpClient> m_http;

    std::optional<EmbeddingIndex> m_embeddingIndex;
    std::optional<KeywordIndex> m_keywordIndex;
    std::shared_ptr<EmbeddingClient> m_embeddingClient;
    bool m_useEmbeddings = false;
    bool m_initialized = false;
    QString m_initializedVendor;
    bool m_embeddingFailed = false;
    QString m_embeddingError;
};

}  // namespace aichat
