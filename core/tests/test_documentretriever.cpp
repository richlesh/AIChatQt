// (c) 2026 Glowing Cat Software
#include "MockHttpServer.h"
#include "aichat/ConfigPaths.h"
#include "aichat/DocumentRetriever.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace aichat;

namespace {

QString testDir() { return QFileInfo(QStringLiteral(__FILE__)).absolutePath(); }
QString ragData() { return testDir() + "/data/rag"; }

QJsonObject golden() {
    QFile f(ragData() + "/golden.json");
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

/// Must match gen() in golden/rag/java/.../RagGolden.java.
QString gen(int lines, int paraEvery) {
    QString s;
    for (int i = 0; i < lines; i++) {
        s += "Line " + QString::number(i) + " " + QString(i % 37 + 10, 'x') + "\n";
        if (paraEvery > 0 && i % paraEvery == paraEvery - 1) s += "\n";
    }
    return s;
}

void writeFile(const QString &path, const QString &content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(content.toUtf8());
}

QString readFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QStringList asList(const QJsonArray &a) {
    QStringList l;
    for (const QJsonValue &v : a) l << v.toString();
    return l;
}

/// Deterministic fake embedding: keyword-presence features.
QByteArray vectorFor(const QString &t) {
    const QString l = t.toLower();
    auto f = [&](const char *k) { return l.contains(k) ? "1.0" : "0.01"; };
    return QByteArray("[") + f("zebra") + "," + f("quokka") + "," + f("frob") + "," + f("sqrt") + "]";
}

struct FakeEmbeddingServer {
    MockHttpServer srv;
    QStringList missingModels;             // model names answered with 404 "not found"
    QStringList modelList{"llama3", "nomic-embed-text:latest"};
    bool failEmbeddings = false;           // answer every /embeddings with 500
    int embeddingRequests = 0;
    QList<int> batchSizes;
    QStringList modelsUsed;

    FakeEmbeddingServer() {
        srv.setHandler([this](const MockRequest &r) {
            MockReply m;
            if (r.path.endsWith("/models")) {
                QByteArray b = "{\"data\":[";
                for (int i = 0; i < modelList.size(); i++) b += (i ? "," : "") + QByteArray("{\"id\":\"") + modelList[i].toUtf8() + "\"}";
                m.body = b + "]}";
                return m;
            }
            if (!r.path.endsWith("/embeddings")) { m.status = 404; m.body = "nope"; return m; }
            embeddingRequests++;
            const QJsonObject o = QJsonDocument::fromJson(r.body).object();
            const QString model = o["model"].toString();
            modelsUsed << model;
            if (failEmbeddings) { m.status = 500; m.body = "server exploded"; return m; }
            if (missingModels.contains(model)) {
                m.status = 404;
                m.body = "{\"error\":\"model '" + model.toUtf8() + "' not found\"}";
                return m;
            }
            const QJsonArray in = o["input"].toArray();
            batchSizes << in.size();
            QByteArray b = "{\"data\":[";
            for (int i = 0; i < in.size(); i++) b += (i ? "," : "") + QByteArray("{\"embedding\":") + vectorFor(in[i].toString()) + "}";
            m.body = b + "]}";
            return m;
        });
    }
    QString endpoint() const { return srv.baseUrl() + "/v1"; }
};

Preferences embPrefs(const QString &endpoint) {
    Preferences p;
    p.llmVendor = "Generic OpenAI API";
    p.llmEndpoint = endpoint;
    p.llmApiKey = "k";
    return p;
}

Preferences keywordPrefs() {
    Preferences p;
    p.llmVendor = "Anthropic";
    return p;
}

}  // namespace

class DocumentRetrieverTest : public QObject {
    Q_OBJECT
    QTemporaryDir home;
    QTemporaryDir work;
    int counter = 0;

    QString freshCacheDir() { return work.filePath("cache" + QString::number(counter++)); }

    /// Writes n small text docs into a fresh directory and returns a retriever factory input.
    QString makeCorpus(int n, const QString &marker = QString()) {
        const QString root = work.filePath("corpus" + QString::number(counter++));
        QString index;
        for (int i = 0; i < n; i++) {
            const QString name = "d" + QString::number(i) + ".txt";
            index += name + "\n";
            QString text = "document number " + QString::number(i) + " " + marker;
            if (i == 3) text += " zebra";
            if (i == 7) text += " quokka";
            writeFile(root + "/docs/" + name, text);
        }
        writeFile(root + "/docs/index.txt", index);
        return root;
    }

private slots:
    void initTestCase() {
        ConfigPaths::setHomeOverride(home.path());
        // A generic.yml without an Embedding section (the built-in template has one).
        QVERIFY(ConfigPaths::writeString(ConfigPaths::file("generic.yml"),
                                         "Prompt:\n  URI: http://127.0.0.1:9/chat\n  Method: POST\n"));
    }

    void keywordRetrievalMatchesJava() {
        DocumentRetriever r(freshCacheDir(), {"/docs/doc-index.txt"}, 4, DocumentRetriever::directoryLoader(ragData()));
        QVERIFY(!r.isInitialized());
        QVERIFY(r.retrieve("zebra").isEmpty());
        r.initialize(keywordPrefs());
        QVERIFY(r.isInitialized());
        QVERIFY(!r.didEmbeddingFail());
        QVERIFY(!r.usesEmbeddings());

        const QJsonObject g = golden();
        const QJsonArray chunks = g["chunks"].toArray();
        QVERIFY(chunks.size() > 5);
        for (const QJsonValue &v : g["queries"].toArray()) {
            const QJsonObject q = v.toObject();
            QStringList want;
            for (const QJsonValue &h : q["hits"].toArray()) {
                const QJsonObject c = chunks[h.toInt()].toObject();
                want << c["source"].toString() + ":\n" + c["text"].toString();
            }
            QCOMPARE(r.retrieve(q["q"].toString()), want);
        }
    }

    void markdownAndHtmlChunksMatchJava() {
        const QJsonArray chunks = golden()["chunks"].toArray();
        auto expected = [&](const QString &prefix) {
            QList<DocumentChunk> out;
            for (const QJsonValue &v : chunks) {
                const QJsonObject c = v.toObject();
                if (c["source"].toString().startsWith(prefix)) out.append({c["source"].toString(), c["text"].toString()});
            }
            return out;
        };
        const QString md = readFile(ragData() + "/docs/intro.md");
        const QString html = readFile(ragData() + "/docs/lib.html");
        QVERIFY(!md.isEmpty() && !html.isEmpty());
        QCOMPARE(DocumentRetriever::chunkMarkdownBySections("intro.md", md), expected("intro.md"));
        QCOMPARE(DocumentRetriever::chunkHtmlBySections("lib.html", html), expected("lib.html"));
    }

    void markdownEdgeCases() {
        // Preamble, ToC, heading-only sections and fenced headings are handled as in Java.
        const auto c = DocumentRetriever::chunkMarkdownBySections(
            "x.md", "pre\n## A\nbody a\n### B\nbody b\n## Table of contents\nskip\n## Only\n## C\r\nbody c\n");
        QCOMPARE(c.size(), 3);
        QCOMPARE(c[0].source, QString::fromUtf8("x.md \xE2\x80\x94 A"));
        QCOMPARE(c[1].source, QString::fromUtf8("x.md \xE2\x80\x94 A \xE2\x80\xBA B"));
        QCOMPARE(c[2].source, QString::fromUtf8("x.md \xE2\x80\x94 C"));
        QCOMPARE(c[2].text, QString("## C\nbody c"));
        QVERIFY(DocumentRetriever::chunkMarkdownBySections("x.md", "no headings at all").isEmpty());
        QVERIFY(DocumentRetriever::chunkMarkdownBySections("x.md", "").isEmpty());
        // level-3 heading before any level-2: no parent in the label
        const auto d = DocumentRetriever::chunkMarkdownBySections("x.md", "### Solo\ntext\n");
        QCOMPARE(d.value(0).source, QString::fromUtf8("x.md \xE2\x80\x94 Solo"));
    }

    void loadAndStripMatchesJava() {
        const QString got = DocumentRetriever::loadAndStripDocuments({"/docs/doc-index.txt"},
                                                                     DocumentRetriever::directoryLoader(ragData()));
        QCOMPARE(got, golden()["strip"].toString());
        QCOMPARE(DocumentRetriever::loadAndStripDocuments({"/nope/index.txt"}, DocumentRetriever::directoryLoader(ragData())), QString());
    }

    void chunkTextMatchesJava() {
        const QJsonArray cases = golden()["chunkText"].toArray();
        QVERIFY(cases.size() == 4);
        for (const QJsonValue &cv : cases) {
            const QJsonObject c = cv.toObject();
            const bool flat = c.contains("flat");
            const QString text = flat ? QString(c["flat"].toInt(), 'a') : gen(c["lines"].toInt(), c["para"].toInt());
            const auto got = DocumentRetriever::chunkText(flat ? "flat.txt" : "big.txt", text);
            const QJsonArray want = c["chunks"].toArray();
            QCOMPARE(got.size(), want.size());
            QVERIFY(got.size() >= 2);
            for (int i = 0; i < got.size(); i++) {
                const QJsonObject w = want[i].toObject();
                QCOMPARE(got[i].source, w["source"].toString());
                QCOMPARE(got[i].text.size(), w["len"].toInt());
                QCOMPARE(got[i].text.left(20), w["head"].toString());
                QCOMPARE(got[i].text.right(20), w["tail"].toString());
            }
        }
        // small text stays whole
        QCOMPARE(DocumentRetriever::chunkText("a", "short").size(), 1);
    }

    void stripHtmlBasics() {
        QCOMPARE(DocumentRetriever::stripHtml("<html><body><p>A &amp; B</p><script>x</script><p>C</p></body></html>tail"),
                 QString("A & B\n\nC"));
        QCOMPARE(DocumentRetriever::stripHtml("plain <b>text</b>"), QString("plain text"));
    }

    void loadersAndIndexParsing() {
        // "#" comments, blank lines, surrounding spaces and missing files are handled; Qt-resource-style paths work.
        const QString s = DocumentRetriever::loadAndStripDocuments({"/docs/doc-index.txt"},
                                                                   DocumentRetriever::directoryLoader(ragData() + "/"));
        QVERIFY(s.contains("\n\n## prog.asm\n\n; example program"));
        QVERIFY(!s.contains("missing.txt"));
    }

    void keywordCacheReuseAndInvalidation() {
        const QString root = makeCorpus(5);
        const QString cache = freshCacheDir();
        const auto loader = DocumentRetriever::directoryLoader(root);
        {
            DocumentRetriever r(cache, {"/docs/index.txt"}, 3, loader);
            QVERIFY(r.needsInitialization(keywordPrefs()));
            r.initialize(keywordPrefs());
            QVERIFY(!r.needsInitialization(keywordPrefs()));
            QVERIFY(QFileInfo::exists(cache + "/keywords/Anthropic.qcache"));
            QVERIFY(!r.retrieve("document").isEmpty());
        }
        {
            // A new instance sees the valid cache on disk.
            DocumentRetriever r2(cache, {"/docs/index.txt"}, 3, loader);
            QVERIFY(!r2.needsInitialization(keywordPrefs()));
        }
        // Changing a document invalidates the cache.
        writeFile(root + "/docs/d0.txt", "completely different content");
        DocumentRetriever r3(cache, {"/docs/index.txt"}, 3, loader);
        QVERIFY(r3.needsInitialization(keywordPrefs()));
        r3.initialize(keywordPrefs());
        QVERIFY(!r3.retrieve("different").isEmpty());
        // Different vendor name uses its own file; unrelated chars are replaced.
        Preferences odd = keywordPrefs();
        odd.llmVendor = "Perplexity";
        r3.initialize(odd);
        QVERIFY(QFileInfo::exists(cache + "/keywords/Perplexity.qcache"));
    }

    void corruptCacheRebuilds() {
        const QString root = makeCorpus(3);
        const QString cache = freshCacheDir();
        writeFile(cache + "/keywords/Anthropic.qcache", "not a cache");
        DocumentRetriever r(cache, {"/docs/index.txt"}, 3, DocumentRetriever::directoryLoader(root));
        QVERIFY(r.needsInitialization(keywordPrefs()));
        r.initialize(keywordPrefs());
        QVERIFY(!r.retrieve("document").isEmpty());
        QVERIFY(!r.needsInitialization(keywordPrefs()));
    }

    void emptyCorpusInitializes() {
        DocumentRetriever r(freshCacheDir(), {"/nothing/index.txt"}, 3, DocumentRetriever::directoryLoader(work.path()));
        r.initialize(keywordPrefs());
        QVERIFY(r.isInitialized());
        QVERIFY(r.retrieve("anything").isEmpty());
    }

    void embeddingsBatchesCacheAndRanking() {
        FakeEmbeddingServer fake;
        QVERIFY(fake.srv.isListening());
        const QString root = makeCorpus(250);
        const QString cache = freshCacheDir();
        const auto loader = DocumentRetriever::directoryLoader(root);
        const Preferences prefs = embPrefs(fake.endpoint());
        {
            DocumentRetriever r(cache, {"/docs/index.txt"}, 2, loader);
            QVERIFY(r.needsInitialization(prefs));
            r.initialize(prefs);
            QVERIFY(r.usesEmbeddings());
            QVERIFY(!r.didEmbeddingFail());
            QCOMPARE(fake.batchSizes, (QList<int>{100, 100, 50}));
            QVERIFY(QFileInfo::exists(cache + "/embeddings/Generic_OpenAI_API.qcache"));
            QVERIFY(!r.needsInitialization(prefs));

            const QStringList hits = r.retrieve("tell me about the zebra");
            QCOMPARE(hits.size(), 2);
            QVERIFY2(hits[0].startsWith("d3.txt:\n"), qPrintable(hits[0]));
            const QStringList q2 = r.retrieve("quokka");
            QVERIFY(q2[0].startsWith("d7.txt:\n"));
        }
        // Reuse: a new instance loads the cache without re-embedding the corpus.
        fake.batchSizes.clear();
        const int before = fake.embeddingRequests;
        {
            DocumentRetriever r(cache, {"/docs/index.txt"}, 2, loader);
            QVERIFY(!r.needsInitialization(prefs));  // valid cache on disk
            r.initialize(prefs);
            QCOMPARE(fake.embeddingRequests, before);
            QVERIFY(r.usesEmbeddings());
            QVERIFY(r.retrieve("zebra")[0].startsWith("d3.txt:\n"));  // only the query is embedded
            QCOMPARE(fake.embeddingRequests, before + 1);
        }
        // Document change invalidates.
        writeFile(root + "/docs/d1.txt", "changed text with frob");
        {
            DocumentRetriever r(cache, {"/docs/index.txt"}, 2, loader);
            QVERIFY(r.needsInitialization(prefs));
            fake.batchSizes.clear();
            r.initialize(prefs);
            QCOMPARE(fake.batchSizes, (QList<int>{100, 100, 50}));
        }
        // Different embedding endpoint (configuration) invalidates.
        FakeEmbeddingServer other;
        const Preferences prefs2 = embPrefs(other.endpoint());
        {
            DocumentRetriever r(cache, {"/docs/index.txt"}, 2, loader);
            QVERIFY(r.needsInitialization(prefs2));
        }
    }

    void embeddingFailureFallsBackToKeywords() {
        FakeEmbeddingServer fake;
        fake.failEmbeddings = true;
        const QString root = makeCorpus(10);
        const QString cache = freshCacheDir();
        DocumentRetriever r(cache, {"/docs/index.txt"}, 3, DocumentRetriever::directoryLoader(root));
        r.initialize(embPrefs(fake.endpoint()));
        QVERIFY(r.isInitialized());
        QVERIFY(r.didEmbeddingFail());
        QVERIFY(!r.usesEmbeddings());
        QVERIFY2(r.embeddingError().startsWith("Embedding API error 500: server exploded"), qPrintable(r.embeddingError()));
        const QStringList hits = r.retrieve("zebra");
        QVERIFY(!hits.isEmpty());
        QVERIFY(hits[0].startsWith("d3.txt:\n"));
        QVERIFY(!QFileInfo::exists(cache + "/embeddings/Generic_OpenAI_API.qcache"));
        // a later initialize() resets the flag when embeddings work again
        fake.failEmbeddings = false;
        r.initialize(embPrefs(fake.endpoint()));
        QVERIFY(!r.didEmbeddingFail());
        QVERIFY(r.embeddingError().isNull());
        QVERIFY(r.usesEmbeddings());
    }

    void queryTimeFailureFallsBackSilently() {
        FakeEmbeddingServer fake;
        const QString root = makeCorpus(10);
        DocumentRetriever r(freshCacheDir(), {"/docs/index.txt"}, 3, DocumentRetriever::directoryLoader(root));
        r.initialize(embPrefs(fake.endpoint()));
        QVERIFY(r.usesEmbeddings());
        fake.failEmbeddings = true;
        const QStringList hits = r.retrieve("zebra");
        QVERIFY(!hits.isEmpty());
        QVERIFY(hits[0].startsWith("d3.txt:\n"));
        QVERIFY(!r.didEmbeddingFail());
    }

    void autoPicksOtherEmbeddingModel() {
        FakeEmbeddingServer fake;
        fake.missingModels << "text-embedding-3-small";
        const QString root = makeCorpus(10);
        const QString cache = freshCacheDir();
        const auto loader = DocumentRetriever::directoryLoader(root);
        const Preferences prefs = embPrefs(fake.endpoint());
        {
            DocumentRetriever r(cache, {"/docs/index.txt"}, 3, loader);
            r.initialize(prefs);
            QVERIFY(!r.didEmbeddingFail());
            QVERIFY(r.usesEmbeddings());
            QVERIFY(r.retrieve("zebra")[0].startsWith("d3.txt:\n"));
            QCOMPARE(fake.modelsUsed.last(), QString("nomic-embed-text:latest"));
        }
        // From cache, queries use the model that built the vectors without probing the missing one again.
        fake.modelsUsed.clear();
        {
            DocumentRetriever r(cache, {"/docs/index.txt"}, 3, loader);
            QVERIFY(!r.needsInitialization(prefs));
            r.initialize(prefs);
            QVERIFY(r.retrieve("quokka")[0].startsWith("d7.txt:\n"));
            QCOMPARE(fake.modelsUsed, (QStringList{"nomic-embed-text:latest"}));
        }
    }

    void noReplacementModelFailsWithMessage() {
        FakeEmbeddingServer fake;
        fake.missingModels << "text-embedding-3-small";
        fake.modelList = {"llama3"};
        DocumentRetriever r(freshCacheDir(), {"/docs/index.txt"}, 3, DocumentRetriever::directoryLoader(makeCorpus(4)));
        r.initialize(embPrefs(fake.endpoint()));
        QVERIFY(r.didEmbeddingFail());
        QVERIFY2(r.embeddingError().contains("and the server lists no other embedding model"), qPrintable(r.embeddingError()));
        QVERIFY(!r.retrieve("document").isEmpty());
    }

    void genericVendorWithoutConfigUsesKeywords() {
        Preferences p;
        p.llmVendor = "Generic";
        DocumentRetriever r(freshCacheDir(), {"/docs/index.txt"}, 3, DocumentRetriever::directoryLoader(makeCorpus(4)));
        r.initialize(p);
        QVERIFY(!r.usesEmbeddings());
        QVERIFY(!r.didEmbeddingFail());
        QVERIFY(!r.retrieve("document").isEmpty());
    }

    void genericOpenAIWithoutEndpointFallsBackWithoutError() {
        Preferences p;
        p.llmVendor = "Generic OpenAI API";
        DocumentRetriever r(freshCacheDir(), {"/docs/index.txt"}, 3, DocumentRetriever::directoryLoader(makeCorpus(4)));
        r.initialize(p);
        QVERIFY(!r.usesEmbeddings());
        QVERIFY(!r.didEmbeddingFail());
        QVERIFY(!r.retrieve("document").isEmpty());
    }

    void embeddingHints() {
        const auto o = DocumentRetriever::embeddingHint("Ollama", "boom");
        QVERIFY(o.informational);
        QCOMPARE(o.title, QString("Ollama Embedding Model Not Available"));
        QCOMPARE(o.message,
                 QString("The embedding model could not be reached. For better AI context retrieval,\n"
                         "pull the embedding model by running:\n\n    ollama pull nomic-embed-text\n\n"
                         "Falling back to keyword-based retrieval.\n\nboom"));
        const auto g = DocumentRetriever::embeddingHint("OpenAI", QString());
        QVERIFY(!g.informational);
        QCOMPARE(g.title, QString("Embedding Indexing Failed"));
        QCOMPARE(g.message,
                 QString("Embedding-based indexing failed for OpenAI. Falling back to keyword-based\n"
                         "retrieval, which may provide less accurate context to the AI.\n\n"
                         "Please check your API key and network connection."));
        QCOMPARE(DocumentRetriever::embeddingHint("OpenAI", "  ").message, g.message);
    }
};

QTEST_MAIN(DocumentRetrieverTest)
#include "test_documentretriever.moc"
