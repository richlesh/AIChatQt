// (c) 2026 Glowing Cat Software
#include "aichat/KeywordIndex.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace aichat;

namespace {
QJsonObject golden() {
    QFile f(QFileInfo(QStringLiteral(__FILE__)).absolutePath() + "/data/rag/golden.json");
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}
QList<DocumentChunk> mk(const QStringList &texts) {
    QList<DocumentChunk> c;
    for (int i = 0; i < texts.size(); i++) c.append({"s" + QString::number(i), texts[i]});
    return c;
}
QStringList sources(const QList<DocumentChunk> &c) {
    QStringList s;
    for (const auto &x : c) s << x.source;
    return s;
}
}  // namespace

class KeywordIndexTest : public QObject {
    Q_OBJECT
private slots:
    void tokenizeBasics() {
        QCOMPARE(KeywordIndex::tokenize("Hello, World! foo_bar #include <x.h> 3.14"),
                 (QStringList{"hello", "world", "foo_bar", "#include", "x", "h", "3", "14"}));
        QVERIFY(KeywordIndex::tokenize("").isEmpty());
        QVERIFY(KeywordIndex::tokenize("--- !!").isEmpty());
    }

    void tokenizeMatchesJava() {
        for (const QJsonValue &v : golden()["tokenize"].toArray()) {
            const QJsonObject o = v.toObject();
            QStringList want;
            for (const QJsonValue &t : o["out"].toArray()) want << t.toString();
            QCOMPARE(KeywordIndex::tokenize(o["in"].toString()), want);
        }
    }

    void bm25ShorterDocWins() {
        // Same tf, shorter chunk gets the higher length-normalised score.
        KeywordIndex ix(mk({"apple banana banana banana", "apple"}));
        QCOMPARE(sources(ix.retrieve("apple", 5)), (QStringList{"s1", "s0"}));
    }

    void bm25RareTermBeatsCommon() {
        KeywordIndex ix(mk({"common common", "common rare", "common", "other"}));
        QCOMPARE(sources(ix.retrieve("rare common", 5)), (QStringList{"s1", "s0", "s2"}));
    }

    void bm25HandComputedScoreOrder() {
        // chunks: "apple" (len 1) and "apple banana" (len 2), avg 1.5, n=2.
        // "banana": only s1 (idf=ln2). "apple": df=2, idf=ln(0.5/2.5+1)=ln1.2; s0: tfNorm=2.5/(1+1.5*(.25+.75*(1/1.5)))=2.5/2.125=1.1765
        // s1: 2.5/(1+1.5*(.25+.75*(2/1.5)))=2.5/2.875=.8696.
        // query "apple banana": s0=ln1.2*1.1765=.2145 ; s1=ln1.2*.8696+ln2*.8696=.1585+.6027=.7612
        KeywordIndex ix(mk({"apple", "apple banana"}));
        QCOMPARE(sources(ix.retrieve("apple banana", 5)), (QStringList{"s1", "s0"}));
        QCOMPARE(sources(ix.retrieve("apple", 5)), (QStringList{"s0", "s1"}));
        QCOMPARE(sources(ix.retrieve("banana", 5)), (QStringList{"s1"}));
    }

    void tiesKeepChunkOrderAndTopK() {
        KeywordIndex ix(mk({"x y", "x y", "x y", "x y"}));
        QCOMPARE(sources(ix.retrieve("x", 3)), (QStringList{"s0", "s1", "s2"}));
        QVERIFY(ix.retrieve("x", 0).isEmpty());
    }

    void noMatchAndEmpty() {
        KeywordIndex ix(mk({"alpha", "beta"}));
        QVERIFY(ix.retrieve("gamma", 5).isEmpty());
        QVERIFY(ix.retrieve("", 5).isEmpty());
        KeywordIndex empty;
        QVERIFY(empty.retrieve("alpha", 5).isEmpty());
    }

    void syntheticMatchesJava() {
        const QJsonObject syn = golden()["synthetic"].toObject();
        QStringList texts;
        for (const QJsonValue &t : syn["texts"].toArray()) texts << t.toString();
        KeywordIndex ix(mk(texts));
        for (const QJsonValue &v : syn["queries"].toArray()) {
            const QJsonObject o = v.toObject();
            QStringList want;
            for (const QJsonValue &h : o["hits"].toArray()) want << "s" + QString::number(h.toInt());
            QCOMPARE(sources(ix.retrieve(o["q"].toString(), o["topK"].toInt())), want);
        }
    }

    void saveLoadRoundTrip() {
        QTemporaryDir dir;
        const QString path = dir.filePath("sub/k.qcache");
        KeywordIndex ix(mk({"apple", "apple banana", "cherry"}));
        QVERIFY(ix.save(path, "fp1"));
        KeywordIndex loaded;
        QVERIFY(KeywordIndex::load(path, "fp1", loaded));
        QCOMPARE(loaded.chunks().size(), 3);
        QCOMPARE(sources(loaded.retrieve("apple banana", 5)), sources(ix.retrieve("apple banana", 5)));
        QVERIFY(!KeywordIndex::load(path, "other", loaded));
        QVERIFY(!KeywordIndex::load(dir.filePath("missing"), "fp1", loaded));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("garbage");
        f.close();
        QVERIFY(!KeywordIndex::load(path, "fp1", loaded));
    }
};

QTEST_APPLESS_MAIN(KeywordIndexTest)
#include "test_keywordindex.moc"
