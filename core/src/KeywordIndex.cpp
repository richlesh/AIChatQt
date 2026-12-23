// (c) 2026 Glowing Cat Software
#include "aichat/KeywordIndex.h"

#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSaveFile>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace aichat {

namespace {
constexpr double K1 = 1.5;
constexpr double B = 0.75;
constexpr quint32 kMagic = 0x41494B49;  // "AIKI"
constexpr quint32 kFormat = 1;
}  // namespace

QStringList KeywordIndex::tokenize(const QString &text) {
    QStringList terms;
    const QString lower = text.toLower();
    QString word;
    for (const QChar c : lower) {
        // Java Character.isLetterOrDigit: letters (L*) and decimal digits (Nd).
        if (c.isLetter() || c.category() == QChar::Number_DecimalDigit || c == QLatin1Char('_') ||
            c == QLatin1Char('#')) {
            word.append(c);
        } else if (!word.isEmpty()) {
            terms.append(word);
            word.clear();
        }
    }
    if (!word.isEmpty()) terms.append(word);
    return terms;
}

KeywordIndex::KeywordIndex(const QList<DocumentChunk> &chunks) : m_chunks(chunks) {
    m_lengths.assign(static_cast<size_t>(chunks.size()), 0);
    qint64 total = 0;
    for (int i = 0; i < chunks.size(); i++) {
        const QStringList terms = tokenize(chunks[i].text);
        m_lengths[static_cast<size_t>(i)] = static_cast<int>(terms.size());
        total += terms.size();
        QSet<QString> seen;
        for (const QString &t : terms) {
            m_inverted[t].push_back(i);
            if (!seen.contains(t)) {
                seen.insert(t);
                m_docFreq[t] += 1;
            }
        }
    }
    m_avgLength = chunks.isEmpty() ? 1.0 : static_cast<double>(total) / chunks.size();
}

QList<DocumentChunk> KeywordIndex::retrieve(const QString &query, int topK) const {
    const QStringList queryTerms = tokenize(query);
    const int n = static_cast<int>(m_chunks.size());
    std::vector<double> scores(static_cast<size_t>(n), 0.0);

    for (const QString &term : queryTerms) {
        auto dfIt = m_docFreq.constFind(term);
        if (dfIt == m_docFreq.constEnd()) continue;
        const int df = dfIt.value();
        const double idf = std::log((n - df + 0.5) / (df + 0.5) + 1.0);
        auto pIt = m_inverted.constFind(term);
        if (pIt == m_inverted.constEnd()) continue;

        QHash<int, int> tfMap;
        for (int idx : pIt.value()) tfMap[idx] += 1;
        for (auto it = tfMap.constBegin(); it != tfMap.constEnd(); ++it) {
            const int idx = it.key();
            const int tf = it.value();
            const double lengthNorm = m_lengths[static_cast<size_t>(idx)] / m_avgLength;
            const double tfNorm = (tf * (K1 + 1)) / (tf + K1 * (1 - B + B * lengthNorm));
            scores[static_cast<size_t>(idx)] += idf * tfNorm;
        }
    }

    std::vector<int> order;
    for (int i = 0; i < n; i++)
        if (scores[static_cast<size_t>(i)] > 0) order.push_back(i);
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

bool KeywordIndex::save(const QString &path, const QByteArray &fingerprint) const {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    QDataStream ds(&f);
    ds.setVersion(QDataStream::Qt_5_15);
    ds << kMagic << kFormat << fingerprint << static_cast<qint32>(m_chunks.size());
    for (const DocumentChunk &c : m_chunks) ds << c.source << c.text;
    return ds.status() == QDataStream::Ok && f.commit();
}

bool KeywordIndex::load(const QString &path, const QByteArray &fingerprint, KeywordIndex &out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QDataStream ds(&f);
    ds.setVersion(QDataStream::Qt_5_15);
    quint32 magic = 0, format = 0;
    QByteArray fp;
    qint32 count = 0;
    ds >> magic >> format >> fp >> count;
    if (ds.status() != QDataStream::Ok || magic != kMagic || format != kFormat || fp != fingerprint || count < 0)
        return false;
    QList<DocumentChunk> chunks;
    for (qint32 i = 0; i < count; i++) {
        DocumentChunk c;
        ds >> c.source >> c.text;
        if (ds.status() != QDataStream::Ok) return false;
        chunks.append(c);
    }
    out = KeywordIndex(chunks);
    return true;
}

}  // namespace aichat
