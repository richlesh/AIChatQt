// (c) 2026 Glowing Cat Software
#include "aichat/EmbeddingIndex.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace aichat {

namespace {
constexpr quint32 kMagic = 0x41494549;  // "AIEI"
constexpr quint32 kFormat = 1;
}  // namespace

EmbeddingIndex::EmbeddingIndex(const QList<DocumentChunk> &chunks, std::vector<std::vector<float>> embeddings)
    : m_chunks(chunks), m_embeddings(std::move(embeddings)) {}

double EmbeddingIndex::cosineSimilarity(const std::vector<float> &a, const std::vector<float> &b) {
    if (a.size() != b.size()) return 0;
    double dot = 0, normA = 0, normB = 0;
    for (size_t i = 0; i < a.size(); i++) {
        const float ab = a[i] * b[i];  // float products, as in Java
        const float aa = a[i] * a[i];
        const float bb = b[i] * b[i];
        dot += ab;
        normA += aa;
        normB += bb;
    }
    const double denom = std::sqrt(normA) * std::sqrt(normB);
    return denom == 0 ? 0 : dot / denom;
}

QList<DocumentChunk> EmbeddingIndex::retrieve(const std::vector<float> &q, int topK) const {
    const size_t n = static_cast<size_t>(m_chunks.size());
    std::vector<double> scores(n, 0.0);
    for (size_t i = 0; i < m_embeddings.size() && i < n; i++) {
        if (m_embeddings[i].empty()) throw std::runtime_error("missing embedding for chunk");
        scores[i] = cosineSimilarity(q, m_embeddings[i]);
    }
    std::vector<int> order(n);
    for (size_t i = 0; i < n; i++) order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return scores[static_cast<size_t>(a)] > scores[static_cast<size_t>(b)];
    });
    QList<DocumentChunk> out;
    for (int i : order) {
        if (out.size() >= topK) break;
        out.append(m_chunks[i]);
    }
    return out;
}

bool EmbeddingIndex::save(const QString &path, const CacheKey &key) const {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    QDataStream ds(&f);
    ds.setVersion(QDataStream::Qt_5_15);
    ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
    ds << kMagic << kFormat << key.fingerprint << key.baseUrl << key.configuredModel << key.usedModel;
    ds << static_cast<qint32>(m_chunks.size());
    for (int i = 0; i < m_chunks.size(); i++) {
        ds << m_chunks[i].source << m_chunks[i].text;
        const std::vector<float> empty;
        const std::vector<float> &v = static_cast<size_t>(i) < m_embeddings.size() ? m_embeddings[static_cast<size_t>(i)] : empty;
        ds << static_cast<qint32>(v.size());
        for (float x : v) ds << x;
    }
    return ds.status() == QDataStream::Ok && f.commit();
}

bool EmbeddingIndex::load(const QString &path, CacheKey &key, EmbeddingIndex &out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QDataStream ds(&f);
    ds.setVersion(QDataStream::Qt_5_15);
    ds.setFloatingPointPrecision(QDataStream::SinglePrecision);
    quint32 magic = 0, format = 0;
    QByteArray fp;
    QString baseUrl, configured, used;
    qint32 count = 0;
    ds >> magic >> format >> fp >> baseUrl >> configured >> used >> count;
    if (ds.status() != QDataStream::Ok || magic != kMagic || format != kFormat || count < 0) return false;
    if (fp != key.fingerprint || baseUrl != key.baseUrl || configured != key.configuredModel) return false;
    QList<DocumentChunk> chunks;
    std::vector<std::vector<float>> emb;
    for (qint32 i = 0; i < count; i++) {
        DocumentChunk c;
        qint32 len = 0;
        ds >> c.source >> c.text >> len;
        if (ds.status() != QDataStream::Ok || len < 0 || len > (1 << 24)) return false;
        std::vector<float> v(static_cast<size_t>(len));
        for (qint32 j = 0; j < len; j++) ds >> v[static_cast<size_t>(j)];
        if (ds.status() != QDataStream::Ok) return false;
        chunks.append(c);
        emb.push_back(std::move(v));
    }
    key.usedModel = used;
    out = EmbeddingIndex(chunks, std::move(emb));
    return true;
}

}  // namespace aichat
