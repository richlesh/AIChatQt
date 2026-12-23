// (c) 2026 Glowing Cat Software
#include "aichat/EmbeddingIndex.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>

using namespace aichat;

namespace {
template <class F> bool throwsRuntime(F f) {
    try { f(); } catch (const std::runtime_error &) { return true; }
    return false;
}
}  // namespace

namespace {
QList<DocumentChunk> mk(int n) {
    QList<DocumentChunk> c;
    for (int i = 0; i < n; i++) c.append({"s" + QString::number(i), "t" + QString::number(i)});
    return c;
}
QStringList sources(const QList<DocumentChunk> &c) {
    QStringList s;
    for (const auto &x : c) s << x.source;
    return s;
}
}  // namespace

class EmbeddingIndexTest : public QObject {
    Q_OBJECT
private slots:
    void cosine() {
        QCOMPARE(EmbeddingIndex::cosineSimilarity({1, 0}, {1, 0}), 1.0);
        QCOMPARE(EmbeddingIndex::cosineSimilarity({1, 0}, {0, 1}), 0.0);
        QCOMPARE(EmbeddingIndex::cosineSimilarity({1, 0}, {-1, 0}), -1.0);
        QCOMPARE(EmbeddingIndex::cosineSimilarity({1, 2, 3}, {1, 2}), 0.0);  // length mismatch
        QCOMPARE(EmbeddingIndex::cosineSimilarity({0, 0}, {1, 1}), 0.0);     // zero norm
        QVERIFY(qAbs(EmbeddingIndex::cosineSimilarity({1, 1}, {1, 0}) - std::sqrt(0.5)) < 1e-12);
        // float products like Java: 0.1f*0.1f is rounded to float before widening
        const float a = 0.1f;
        const double dot = static_cast<double>(a * a);
        QCOMPARE(EmbeddingIndex::cosineSimilarity({a}, {a}), dot / (std::sqrt(dot) * std::sqrt(dot)));
    }

    void rankingTiesAndTopK() {
        EmbeddingIndex ix(mk(5), {{1, 0}, {0, 1}, {1, 1}, {1, 1}, {-1, 0}});
        QCOMPARE(sources(ix.retrieve({1, 0}, 5)), (QStringList{"s0", "s2", "s3", "s1", "s4"}));
        QCOMPARE(sources(ix.retrieve({0, 1}, 2)), (QStringList{"s1", "s2"}));  // tie s2/s3 keeps order
        QVERIFY(ix.retrieve({1, 0}, 0).isEmpty());
    }

    void shortEmbeddingListScoresZero() {
        EmbeddingIndex ix(mk(3), {{1, 0}});
        QCOMPARE(sources(ix.retrieve({1, 0}, 3)), (QStringList{"s0", "s1", "s2"}));
    }

    void missingEmbeddingThrows() {
        EmbeddingIndex ix(mk(2), {{1, 0}, {}});
        QVERIFY(throwsRuntime([&] { ix.retrieve({1, 0}, 2); }));
    }

    void saveLoad() {
        QTemporaryDir dir;
        const QString path = dir.filePath("e/x.qcache");
        EmbeddingIndex ix(mk(3), {{1.5f, -2.25f}, {0.1f, 0.2f}, {3, 4}});
        EmbeddingIndex::CacheKey key{"fp", "http://h/v1", "m1", "m2"};
        QVERIFY(ix.save(path, key));

        EmbeddingIndex::CacheKey probe{"fp", "http://h/v1", "m1", {}};
        EmbeddingIndex loaded;
        QVERIFY(EmbeddingIndex::load(path, probe, loaded));
        QCOMPARE(probe.usedModel, QString("m2"));
        QCOMPARE(loaded.embeddings(), ix.embeddings());
        QCOMPARE(loaded.chunks(), ix.chunks());

        EmbeddingIndex::CacheKey k1{"other", "http://h/v1", "m1", {}};
        EmbeddingIndex::CacheKey k2{"fp", "http://x", "m1", {}};
        EmbeddingIndex::CacheKey k3{"fp", "http://h/v1", "zzz", {}};
        QVERIFY(!EmbeddingIndex::load(path, k1, loaded));
        QVERIFY(!EmbeddingIndex::load(path, k2, loaded));
        QVERIFY(!EmbeddingIndex::load(path, k3, loaded));

        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadWrite));
        f.resize(f.size() / 2);  // truncated
        f.close();
        QVERIFY(!EmbeddingIndex::load(path, probe, loaded));
        QVERIFY(!EmbeddingIndex::load(dir.filePath("nope"), probe, loaded));
    }
};

QTEST_APPLESS_MAIN(EmbeddingIndexTest)
#include "test_embeddingindex.moc"
