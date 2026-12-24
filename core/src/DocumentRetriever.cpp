// (c) 2026 Glowing Cat Software
#include "aichat/DocumentRetriever.h"

#include "aichat/I18n.h"
#include "aichat/Version.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <exception>

namespace aichat {

namespace {

// Texts of AIChatMessages.properties (translated through aichat::tr; the literals are the lookup keys).
QString ollamaHint() {
    return tr(
        "The embedding model could not be reached. For better AI context retrieval,\n"
        "pull the embedding model by running:\n\n    ollama pull nomic-embed-text\n\n"
        "Falling back to keyword-based retrieval.");
}
QString ollamaHintTitle() { return tr("Ollama Embedding Model Not Available"); }
QString fallbackHint(const QString &vendor) {
    return tr(
        "Embedding-based indexing failed for %1. Falling back to keyword-based\n"
        "retrieval, which may provide less accurate context to the AI.\n\n"
        "Please check your API key and network connection.",
        vendor);
}
QString fallbackHintTitle() { return tr("Embedding Indexing Failed"); }

/// Java String.trim(): removes chars <= U+0020 only.
QString jtrim(const QString &s) {
    int b = 0, e = static_cast<int>(s.size());
    while (b < e && s[b].unicode() <= 0x20) b++;
    while (e > b && s[e - 1].unicode() <= 0x20) e--;
    return s.mid(b, e - b);
}

/// Java Character.isWhitespace for one UTF-16 unit.
bool jIsWhitespace(QChar c) {
    const ushort u = c.unicode();
    if (u == 0xA0 || u == 0x2007 || u == 0x202F) return false;
    if ((u >= 0x09 && u <= 0x0D) || (u >= 0x1C && u <= 0x1F)) return true;
    return c.category() == QChar::Separator_Space || c.category() == QChar::Separator_Line ||
           c.category() == QChar::Separator_Paragraph;
}

bool jIsBlank(const QString &s) {
    for (const QChar c : s)
        if (!jIsWhitespace(c)) return false;
    return true;
}

QString replaceAll(QString s, const QString &pattern, const QString &repl,
                   QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption) {
    return s.replace(QRegularExpression(pattern, opts), repl);
}

QStringList readIndexFile(const DocumentRetriever::ResourceLoader &loader, const QString &resourcePath) {
    QStringList files;
    const auto data = loader(resourcePath);
    if (!data) return files;
    const QString content = QString::fromUtf8(*data);
    for (const QString &raw : content.split('\n')) {
        const QString line = jtrim(raw);
        if (!line.isEmpty() && !line.startsWith('#')) files.append(line);
    }
    return files;
}

QString baseDirOf(const QString &indexPath) { return indexPath.left(indexPath.lastIndexOf('/') + 1); }

QString safeVendorName(const QString &vendor) {
    static const QRegularExpression re("[^a-zA-Z0-9_-]");
    QString v = vendor;
    return v.replace(re, "_");
}

bool endsWithAny(const QString &f, std::initializer_list<const char *> exts) {
    for (const char *e : exts)
        if (f.endsWith(QLatin1String(e))) return true;
    return false;
}

}  // namespace

DocumentRetriever::ResourceLoader DocumentRetriever::qrcLoader() {
    return [](const QString &path) -> std::optional<QByteArray> {
        QFile f(":" + path);
        if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
        return f.readAll();
    };
}

DocumentRetriever::ResourceLoader DocumentRetriever::directoryLoader(const QString &root) {
    return [root](const QString &path) -> std::optional<QByteArray> {
        QString r = root;
        if (r.endsWith('/')) r.chop(1);
        QFile f(r + path);
        if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
        return f.readAll();
    };
}

DocumentRetriever::DocumentRetriever(const QString &cacheBaseDir, const QStringList &indexPaths, int topK,
                                     ResourceLoader loader, std::shared_ptr<HttpClient> http)
    : m_cacheBaseDir(cacheBaseDir), m_indexPaths(indexPaths), m_topK(topK),
      m_loader(loader ? std::move(loader) : qrcLoader()), m_http(std::move(http)) {}

QString DocumentRetriever::cachePath(const QString &type, const QString &vendor) const {
    return QDir(m_cacheBaseDir).filePath(type + "/" + vendor + ".qcache");
}

bool DocumentRetriever::needsInitialization(const Preferences &prefs) const {
    const QString vendor = prefs.llmVendor;
    if (m_initialized && vendor == m_initializedVendor) return false;

    const QString safeVendor = safeVendorName(vendor);
    const bool supportsEmb = EmbeddingClient::supportsEmbeddings(vendor, m_http);
    const QString path = cachePath(supportsEmb ? "embeddings" : "keywords", safeVendor);
    if (!QFileInfo::exists(path)) return true;

    QByteArray fp;
    loadAndChunkDocuments(&fp);
    if (supportsEmb) {
        const auto client = EmbeddingClient::fromPreferences(prefs, m_http);
        if (!client) return true;
        EmbeddingIndex::CacheKey key{fp, client->baseUrl(), client->model(), {}};
        EmbeddingIndex tmp;
        return !EmbeddingIndex::load(path, key, tmp);
    }
    KeywordIndex tmp;
    return !KeywordIndex::load(path, fp, tmp);
}

void DocumentRetriever::initialize(const Preferences &prefs) {
    const QString vendor = prefs.llmVendor;
    m_useEmbeddings = EmbeddingClient::supportsEmbeddings(vendor, m_http);
    m_embeddingFailed = false;
    m_embeddingError = QString();
    m_embeddingIndex.reset();
    m_keywordIndex.reset();
    m_embeddingClient.reset();
    const QString safeVendor = safeVendorName(vendor);

    QByteArray fp;
    const QList<DocumentChunk> chunks = loadAndChunkDocuments(&fp);
    if (chunks.isEmpty()) {
        m_initialized = true;
        m_initializedVendor = vendor;
        return;
    }

    if (m_useEmbeddings) {
        m_embeddingClient = EmbeddingClient::fromPreferences(prefs, m_http);
        if (!m_embeddingClient) {
            m_useEmbeddings = false;  // cannot create the client: keywords
            initKeywordIndex(chunks, safeVendor, fp);
        } else {
            initEmbeddingIndex(chunks, safeVendor, fp);
        }
    } else {
        initKeywordIndex(chunks, safeVendor, fp);
    }
    m_initialized = true;
    m_initializedVendor = vendor;
}

QStringList DocumentRetriever::retrieve(const QString &query) {
    if (!m_initialized) return {};

    QList<DocumentChunk> results;
    if (m_useEmbeddings && m_embeddingIndex && m_embeddingClient) {
        try {
            const std::vector<float> queryVec = m_embeddingClient->embed(query);
            results = m_embeddingIndex->retrieve(queryVec, m_topK);
        } catch (const std::exception &) {
            if (m_keywordIndex) results = m_keywordIndex->retrieve(query, m_topK);
            else return {};
        }
    } else if (m_keywordIndex) {
        results = m_keywordIndex->retrieve(query, m_topK);
    } else {
        return {};
    }
    QStringList out;
    for (const DocumentChunk &c : results) out.append(c.source + ":\n" + c.text);
    return out;
}

DocumentRetriever::EmbeddingHint DocumentRetriever::embeddingHint(const QString &vendor, const QString &error) {
    const bool ollama = vendor == QLatin1String("Ollama");
    QString hint = ollama ? ollamaHint() : fallbackHint(vendor);
    if (!error.isNull() && !jIsBlank(error)) hint += "\n\n" + error;
    return {ollama ? ollamaHintTitle() : fallbackHintTitle(), hint, ollama};
}

// --- Index initialization ---

void DocumentRetriever::initEmbeddingIndex(const QList<DocumentChunk> &chunks, const QString &safeVendor,
                                           const QByteArray &fp) {
    const QString path = cachePath("embeddings", safeVendor);
    EmbeddingIndex::CacheKey key{fp, m_embeddingClient->baseUrl(), m_embeddingClient->model(), {}};

    EmbeddingIndex cached;
    if (QFileInfo::exists(path) && EmbeddingIndex::load(path, key, cached)) {
        m_embeddingIndex = cached;
        if (!key.usedModel.isEmpty()) m_embeddingClient->setModel(key.usedModel);
        m_keywordIndex = KeywordIndex(chunks);
        return;
    }

    try {
        QStringList texts;
        for (const DocumentChunk &c : chunks) texts.append(c.text);
        std::vector<std::vector<float>> all(static_cast<size_t>(texts.size()));
        for (int i = 0; i < texts.size(); i += kBatchSize) {
            const int end = qMin(i + kBatchSize, static_cast<int>(texts.size()));
            const auto batch = m_embeddingClient->embedBatch(texts.mid(i, end - i));
            for (size_t j = 0; j < batch.size() && static_cast<size_t>(i) + j < all.size(); j++)
                all[static_cast<size_t>(i) + j] = batch[j];
        }
        m_embeddingIndex = EmbeddingIndex(chunks, std::move(all));
        key.usedModel = m_embeddingClient->model();
        m_embeddingIndex->save(path, key);  // failure to save is non-fatal
    } catch (const std::exception &e) {
        m_useEmbeddings = false;
        m_embeddingIndex.reset();
        m_embeddingFailed = true;
        const QString msg = QString::fromUtf8(e.what());
        m_embeddingError = msg.isEmpty() ? QStringLiteral("std::exception") : msg;
    }
    m_keywordIndex = KeywordIndex(chunks);
}

void DocumentRetriever::initKeywordIndex(const QList<DocumentChunk> &chunks, const QString &safeVendor,
                                         const QByteArray &fp) {
    const QString path = cachePath("keywords", safeVendor);
    KeywordIndex loaded;
    if (QFileInfo::exists(path) && KeywordIndex::load(path, fp, loaded)) {
        m_keywordIndex = loaded;
        return;
    }
    m_keywordIndex = KeywordIndex(chunks);
    m_keywordIndex->save(path, fp);  // non-fatal
}

// --- Document loading and chunking ---

QList<DocumentChunk> DocumentRetriever::loadAndChunkDocuments(QByteArray *fingerprint) const {
    QList<DocumentChunk> chunks;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArrayView("aichat-rag-1\n"));
    hash.addData(QByteArrayView(coreVersion()));

    for (const QString &indexPath : m_indexPaths) {
        hash.addData(QByteArrayView("\nI:"));
        hash.addData(indexPath.toUtf8());
        const QString baseDir = baseDirOf(indexPath);
        const QStringList files = readIndexFile(m_loader, indexPath);
        for (const QString &filename : files) {
            hash.addData(QByteArrayView("\nF:"));
            hash.addData(filename.toUtf8());
            const auto data = m_loader(baseDir + filename);
            if (!data) continue;
            hash.addData(QByteArrayView("\n"));
            hash.addData(QByteArrayView(*data));
            const QString content = QString::fromUtf8(*data);
            if (content.isEmpty()) continue;

            if (endsWithAny(filename, {".html", ".htm"})) {
                chunks.append(chunkHtmlBySections(filename, content));
                continue;
            }
            if (filename.endsWith(QLatin1String(".md"))) {
                chunks.append(chunkMarkdownBySections(filename, content));
                continue;
            }
            if (filename.endsWith(QLatin1String(".asm")) || content.size() <= kChunkSize * 2) {
                chunks.append({filename, content});
            } else {
                chunks.append(chunkText(filename, content));
            }
        }
    }
    if (fingerprint) *fingerprint = hash.result().toHex();
    return chunks;
}

QList<DocumentChunk> DocumentRetriever::chunkMarkdownBySections(const QString &filename, const QString &md) {
    QList<DocumentChunk> chunks;
    static const QRegularExpression headingPattern(QRegularExpression::anchoredPattern(R"(^(#{2,3})\s+(.+?)\s*$)"));
    static const QRegularExpression lineSplit(R"(\R)");
    QString body;
    QString label = filename;
    QString heading;
    bool haveHeading = false;
    QString h2;
    bool haveH2 = false;
    bool inFence = false;

    auto addSection = [&]() {
        const QString text = jtrim(body);
        if (text.isEmpty() || !haveHeading) return;
        if (heading.compare("Table of Contents", Qt::CaseInsensitive) == 0) return;
        const int nl = static_cast<int>(text.indexOf('\n'));
        const QString rest = jtrim(text.mid(nl < 0 ? text.size() : nl));
        if (rest.isEmpty()) return;
        chunks.append({label, text});
    };

    for (const QString &line : md.split(lineSplit, Qt::KeepEmptyParts)) {
        const QString trimmed = jtrim(line);
        if (trimmed.startsWith("```") || trimmed.startsWith("~~~")) inFence = !inFence;
        QRegularExpressionMatch m;
        if (!inFence) m = headingPattern.match(line);
        if (!inFence && m.hasMatch()) {
            addSection();
            body.clear();
            heading = jtrim(m.captured(2));
            haveHeading = true;
            if (m.captured(1).size() == 2) {
                h2 = heading;
                haveH2 = true;
                label = filename + QString::fromUtf8(" \xE2\x80\x94 ") + heading;
            } else {
                label = filename + QString::fromUtf8(" \xE2\x80\x94 ") +
                        (haveH2 ? h2 + QString::fromUtf8(" \xE2\x80\xBA ") : QString()) + heading;
            }
            body.append(line).append('\n');
        } else if (haveHeading) {
            body.append(line).append('\n');
        }
    }
    addSection();
    return chunks;
}

QList<DocumentChunk> DocumentRetriever::chunkHtmlBySections(const QString &filename, const QString &html) {
    QList<DocumentChunk> chunks;
    static const QRegularExpression splitRe(R"(<h[1-4][^>]*>)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression headingRe(R"(<h[1-4][^>]*>(.*?)</h[1-4]>)",
                                              QRegularExpression::CaseInsensitiveOption |
                                                  QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression tagRe("<[^>]+>");

    // Java Pattern.split with lookahead: split before each heading tag, no leading empty piece.
    QStringList sections;
    int last = 0;
    auto it = splitRe.globalMatch(html);
    while (it.hasNext()) {
        const int pos = static_cast<int>(it.next().capturedStart());
        if (pos > last) {
            sections.append(html.mid(last, pos - last));
            last = pos;
        }
    }
    sections.append(html.mid(last));
    while (!sections.isEmpty() && sections.last().isEmpty()) sections.removeLast();

    for (const QString &section : sections) {
        const QString text = jtrim(stripHtml(section));
        if (text.isEmpty()) continue;
        QString label = filename;
        const QRegularExpressionMatch hm = headingRe.match(section);
        if (hm.hasMatch()) {
            QString h = hm.captured(1);
            const QString heading = jtrim(h.remove(tagRe));
            if (!heading.isEmpty()) label = filename + QString::fromUtf8(" \xE2\x80\x94 ") + heading;
        }
        chunks.append({label, text});
    }
    return chunks;
}

QList<DocumentChunk> DocumentRetriever::chunkText(const QString &source, const QString &text) {
    QList<DocumentChunk> chunks;
    if (text.size() <= kChunkSize) {
        chunks.append({source, text});
        return chunks;
    }
    int pos = 0;
    int chunkNum = 1;
    const int len = static_cast<int>(text.size());
    while (pos < len) {
        int end = qMin(pos + kChunkSize, len);
        if (end < len) {
            const int paraBreak = static_cast<int>(text.lastIndexOf(QLatin1String("\n\n"), end));
            if (paraBreak > pos) {
                end = paraBreak + 2;
            } else {
                const int lineBreak = static_cast<int>(text.lastIndexOf(QLatin1Char('\n'), end));
                if (lineBreak > pos) end = lineBreak + 1;
            }
        }
        const QString chunk = jtrim(text.mid(pos, end - pos));
        if (!chunk.isEmpty()) {
            const QString label = chunks.isEmpty() ? source : source + " (part " + QString::number(chunkNum) + ")";
            chunks.append({label, chunk});
            chunkNum++;
        }
        int nextPos = end - kChunkOverlap;
        if (nextPos <= pos) nextPos = end;
        pos = nextPos;
    }
    return chunks;
}

QString DocumentRetriever::loadAndStripDocuments(const QStringList &indexPaths, ResourceLoader loader) {
    if (!loader) loader = qrcLoader();
    QString sb;
    for (const QString &indexPath : indexPaths) {
        const QString baseDir = baseDirOf(indexPath);
        for (const QString &filename : readIndexFile(loader, indexPath)) {
            const auto data = loader(baseDir + filename);
            if (!data) continue;
            const QString content = QString::fromUtf8(*data);
            if (content.isEmpty()) continue;
            const QString text = endsWithAny(filename, {".html", ".htm"}) ? stripHtml(content) : content;
            if (!jIsBlank(text)) {
                sb += "\n\n## " + filename + "\n\n";
                sb += jtrim(text);
            }
        }
    }
    return sb;
}

QString DocumentRetriever::stripHtml(const QString &htmlIn) {
    using O = QRegularExpression;
    QString html = htmlIn;
    const int bodyStart = static_cast<int>(html.toLower().indexOf("<body"));
    if (bodyStart >= 0) {
        const int bodyTagEnd = static_cast<int>(html.indexOf('>', bodyStart));
        if (bodyTagEnd >= 0) html = html.mid(bodyTagEnd + 1);
    }
    const int bodyEnd = static_cast<int>(html.toLower().indexOf("</body>"));
    if (bodyEnd >= 0) html = html.left(bodyEnd);

    const auto dotAll = O::CaseInsensitiveOption | O::DotMatchesEverythingOption;
    html = replaceAll(html, "<script[^>]*>.*?</script>", "", dotAll);
    html = replaceAll(html, "<style[^>]*>.*?</style>", "", dotAll);
    html = replaceAll(html, "<nav[^>]*>.*?</nav>", "", dotAll);
    html = replaceAll(html, "<footer[^>]*>.*?</footer>", "", dotAll);

    html = replaceAll(html, "<br[^>]*>", "\n", O::CaseInsensitiveOption);
    html = replaceAll(html, "</(p|div|h[1-6]|li|tr|dt|dd|blockquote|pre|section|article)>", "\n", O::CaseInsensitiveOption);
    html = replaceAll(html, "<(p|div|h[1-6]|li|tr|dt|dd|blockquote|section|article)[^>]*>", "\n", O::CaseInsensitiveOption);

    html = replaceAll(html, "<[^>]+>", " ");

    html.replace("&amp;", "&");
    html.replace("&lt;", "<");
    html.replace("&gt;", ">");
    html.replace("&quot;", "\"");
    html.replace("&apos;", "'");
    html.replace("&nbsp;", " ");
    html = replaceAll(html, R"(&#(\d+);)", "");
    html = replaceAll(html, R"(&\w+;)", "");

    html = replaceAll(html, "[ \\t]+", " ");
    html = replaceAll(html, " *\\n *", "\n");
    html = replaceAll(html, "\\n{3,}", "\n\n");
    return jtrim(html);
}

}  // namespace aichat
