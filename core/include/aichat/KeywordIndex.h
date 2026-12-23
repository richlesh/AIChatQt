// (c) 2026 Glowing Cat Software
#pragma once
#include "aichat/DocumentChunk.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <vector>

namespace aichat {

/// BM25 keyword index (k1 = 1.5, b = 0.75), port of KeywordIndex.java. Ties keep chunk order.
class KeywordIndex {
public:
    explicit KeywordIndex(const QList<DocumentChunk> &chunks = {});

    /// Top-K chunks by BM25 score (only chunks with score > 0).
    QList<DocumentChunk> retrieve(const QString &query, int topK) const;
    const QList<DocumentChunk> &chunks() const { return m_chunks; }

    /// Lower-case terms made of letters, digits, '_' and '#' (Java Character.isLetterOrDigit).
    static QStringList tokenize(const QString &text);

    /// Cache file (chunks only; the index is rebuilt on load, which is deterministic).
    /// `fingerprint` identifies the app version + document set the cache was built from.
    bool save(const QString &path, const QByteArray &fingerprint) const;
    /// Returns false if missing, corrupt or the fingerprint differs.
    static bool load(const QString &path, const QByteArray &fingerprint, KeywordIndex &out);

private:
    QList<DocumentChunk> m_chunks;
    QHash<QString, std::vector<int>> m_inverted;  ///< term -> chunk index per occurrence
    QHash<QString, int> m_docFreq;
    std::vector<int> m_lengths;
    double m_avgLength = 1.0;
};

}  // namespace aichat
