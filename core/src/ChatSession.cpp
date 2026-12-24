// (c) 2026 Glowing Cat Software
// Headless chat controller. Port of the non-drawing parts of AIChatPanel.java.
#include "aichat/ChatSession.h"

#include "ResponseProcessor.h"
#include "aichat/AgentRunner.h"
#include "aichat/AgentTools.h"
#include "aichat/ConfigPaths.h"
#include "aichat/DiffApplier.h"
#include "aichat/DocumentRetriever.h"
#include "aichat/GenericClient.h"
#include "aichat/I18n.h"
#include "aichat/LLMClientFactory.h"
#include "aichat/VendorRegistry.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QSet>
#include <QTimeZone>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace aichat {

using detail::trimJava;

namespace {

// ---- User-visible text (AIChatMessages.properties), translated through aichat::tr ----
namespace Msg {
QString errorEntry(const QString &type, const QString &message) {
    return tr("Error (%1): %2", type, message);
}
QString diffErrorRetry(const QString &message) {
    return tr("Failed to apply diff: %1. Try asking the AI to regenerate the changes.", message);
}
QString updatedSource() { return tr("Updated the source code."); }
QString folder(const QString &dir) { return tr("Folder: %1", dir); }
QString folderNone() { return tr("Folder: none (save the document or click Set Directory)"); }
QString statusDoc(const QString &n) { return tr("Document: %1 bytes", n); }
QString statusDocTruncated(const QString &n) {
    return tr("Document: %1 bytes (truncated to 20,000 for LLM)", n);
}
QString statusSystem(const QString &sp, const QString &rag, const QString &doc) {
    return tr("System: %1 bytes    RAG: %2 bytes    %3", sp, rag, doc);
}
QString languageName() { return I18n::languageName(); }
const char *const kDefaultSystemPrompt = "You are an AI writing assistant.";
}  // namespace Msg

QString groupDigits(qint64 n) {  // Java "%,d"
    QString s = QString::number(qAbs(n));
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(i, QLatin1Char(','));
    return n < 0 ? QLatin1Char('-') + s : s;
}

int utf8Bytes(const QString &s) { return int(s.toUtf8().size()); }

/// Java DateTimeFormatter "yyyy-MM-dd'T'HH:mm:ssZZZZZ (zzzz)".
QString nowString() {
    const QDateTime now = QDateTime::currentDateTime();
    const int off = now.offsetFromUtc();
    QString offs;
    if (off == 0) {
        offs = QStringLiteral("Z");
    } else {
        const int a = qAbs(off);
        offs = QStringLiteral("%1%2:%3")
                   .arg(off < 0 ? QLatin1Char('-') : QLatin1Char('+'))
                   .arg(a / 3600, 2, 10, QLatin1Char('0'))
                   .arg((a % 3600) / 60, 2, 10, QLatin1Char('0'));
        if (a % 60 != 0) offs += QStringLiteral(":%1").arg(a % 60, 2, 10, QLatin1Char('0'));
    }
    QString zone = now.timeZone().displayName(now, QTimeZone::LongName);
    if (zone.isEmpty()) zone = now.timeZoneAbbreviation();
    return now.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss")) + offs + QStringLiteral(" (") + zone + QLatin1Char(')');
}

void writeDevFile(const QString &filename, const QString &content) {
    const QString path = ConfigPaths::file(filename, QStringLiteral(".") + filename);
    ConfigPaths::writeString(path, content);  // best effort, owner-only
}

/// Java exception class simple names. C++ has no class names: LLMError (Java: RuntimeException
/// from the clients) -> "RuntimeException", ToolsUnsupportedError -> "ToolsUnsupportedException",
/// any other exception -> "Exception".
QString errorTypeName(const std::exception *e) {
    if (dynamic_cast<const ToolsUnsupportedError *>(e)) return QStringLiteral("ToolsUnsupportedException");
    if (dynamic_cast<const LLMError *>(e)) return QStringLiteral("RuntimeException");
    return QStringLiteral("Exception");
}

QString errorMessage(const std::exception *e) {
    if (auto *l = dynamic_cast<const LLMError *>(e)) return l->message();
    return e ? QString::fromUtf8(e->what()) : QString();
}

}  // namespace

// ---------------------------------------------------------------------------------------

namespace {
/// One tool card waiting for (or having received) the user's decision.
struct PendingApproval {
    std::mutex m;
    std::condition_variable cv;
    bool decided = false;
    ToolDecision decision = ToolDecision::Deny;
    int index = -1;  // entry index, set on the GUI thread before the worker can observe it matter

    void decide(ToolDecision d) {
        {
            std::lock_guard<std::mutex> lk(m);
            if (decided) return;
            decided = true;
            decision = d;
        }
        cv.notify_all();
    }
    ToolDecision wait(const CancelToken &cancel) {
        std::unique_lock<std::mutex> lk(m);
        while (!decided) {
            if (cancel && cancel->load()) return ToolDecision::Deny;
            cv.wait_for(lk, std::chrono::milliseconds(100));
        }
        return decision;
    }
};

/// One submitted prompt: its cancel state, threads and approvals.
struct Request {
    std::atomic_bool stale{false};  ///< cancelled or superseded: results are dropped
    CancelToken token = makeCancelToken();
    DocumentEditor *scope = nullptr;
    std::atomic<int> active{0};  ///< running threads
    std::vector<std::thread> threads;
    std::mutex mu;
    std::vector<std::shared_ptr<PendingApproval>> approvals;
};

struct Extra {
    DocumentEditor *scope = nullptr;  ///< approval entries: the document the change applies to (null: config.editor)
    std::shared_ptr<PendingApproval> approval;
};
}  // namespace

struct ChatSession::Impl {
    ChatSession *q = nullptr;
    Config config;
    std::shared_ptr<Preferences> prefs;
    std::shared_ptr<LLMClient> client;
    QList<ChatEntry> entries;
    QList<Extra> extras;
    QList<ChatMessage> history;
    QString systemPrompt;
    QString workDirOverride;
    int promptCount = 0;
    bool busy = false;
    bool thinking = false;
    bool indexing = false;
    std::atomic<int> ragBytes{0};
    std::atomic_bool toolsUnsupported{false};
    std::mutex alwaysMu;
    QSet<QString> always;
    std::shared_ptr<Request> current;
    std::vector<std::shared_ptr<Request>> requests;

    // ---- helpers ----
    int addEntry(const ChatEntry &e, Extra x = {}) {
        entries.append(e);
        extras.append(x);
        return int(entries.size()) - 1;
    }
    void addAssistant(const QString &text) {
        ChatEntry e;
        e.role = QStringLiteral("assistant");
        e.markdown = text;
        addEntry(e);
    }
    bool thinkingNow() const {
        if (!busy) return false;
        for (const ChatEntry &e : entries)
            if (e.isTool() && e.toolState == ToolState::Pending) return false;  // Java: pulsing = !ask
        return true;
    }
    void updateThinking() {
        const bool t = thinkingNow();
        if (t == thinking) return;
        thinking = t;
        emit q->thinkingChanged(t);
    }
    void setBusy(bool b) {
        if (busy == b) return;
        busy = b;
        emit q->busyChanged(b);
        updateThinking();
    }
    void post(std::function<void()> fn) {
        QMetaObject::invokeMethod(q, std::move(fn), Qt::QueuedConnection);
    }
    /// Runs `body` on a new thread tracked by the request.
    void spawn(const std::shared_ptr<Request> &req, std::function<void()> body) {
        req->active.fetch_add(1);
        std::lock_guard<std::mutex> lk(req->mu);
        req->threads.emplace_back([req, body = std::move(body)] {
            body();
            req->active.fetch_sub(1);
        });
    }
    static void joinAll(const std::shared_ptr<Request> &req) {
        std::vector<std::thread> ts;
        {
            std::lock_guard<std::mutex> lk(req->mu);
            ts.swap(req->threads);
        }
        for (auto &t : ts)
            if (t.joinable()) t.join();
    }
    void stop(const std::shared_ptr<Request> &req) {
        req->stale = true;
        if (req->token) req->token->store(true);
        std::vector<std::shared_ptr<PendingApproval>> as;
        {
            std::lock_guard<std::mutex> lk(req->mu);
            as = req->approvals;
        }
        for (auto &a : as) a->decide(ToolDecision::Deny);
    }
    /// Joins finished requests; joins (briefly blocking) cancelled ones.
    void reap() {
        for (auto it = requests.begin(); it != requests.end();) {
            if ((*it)->active.load() == 0 || (*it)->stale.load()) {
                joinAll(*it);
                it = requests.erase(it);
            } else {
                ++it;
            }
        }
    }

    QString buildSystemPrompt() const;
    QString contextHeader(DocumentEditor *scope) const;
    void ensureRetriever(const std::shared_ptr<Request> &req, const QString &text, const QString &context,
                         const QString &sample);
    void startRequest(const std::shared_ptr<Request> &req, const QString &text, const QString &context,
                      const QString &sample);
    void processResponse(const QString &response, DocumentEditor *doc);
    QString workingDirImpl() const;
};

// ---------------------------------------------------------------------------------------

QString ChatSession::Impl::buildSystemPrompt() const {
    QString base;
    if (!trimJava(config.systemPrompt).isEmpty()) {
        base = trimJava(config.systemPrompt);
    } else {
        QFile f(QStringLiteral(":/system_prompt.md"));
        if (f.open(QIODevice::ReadOnly)) base = trimJava(QString::fromUtf8(f.readAll()));
        else base = QString::fromLatin1(Msg::kDefaultSystemPrompt);
    }
    QString sb = base;
    if (!config.systemPromptDocs.isEmpty()) {
        const QString docs = DocumentRetriever::loadAndStripDocuments(config.systemPromptDocs);
        if (!trimJava(docs).isEmpty()) {
            sb += QStringLiteral("\n\n# Reference Documentation\n");
            sb += docs;
        }
    }
    sb += QStringLiteral("\nResponses should be in ") + Msg::languageName() + QLatin1Char('.');
    return sb;
}

QString ChatSession::Impl::workingDirImpl() const {
    if (!workDirOverride.isEmpty() && QFileInfo(workDirOverride).isDir()) return workDirOverride;
    if (!config.editor) return {};
    const QString fp = config.editor->filePath();
    if (trimJava(fp).isEmpty()) return {};
    const QString parent = QFileInfo(fp).absoluteDir().absolutePath();
    return QFileInfo(parent).isDir() ? parent : QString();
}

QString ChatSession::Impl::contextHeader(DocumentEditor *scope) const {
    const QString path = scope->filePath().isNull() ? QStringLiteral("null") : scope->filePath();
    QString context = QStringLiteral("Current date/time: ") + nowString() + QStringLiteral("\n\nCurrent document: ")
                      + path + QStringLiteral("\n```") + config.contentType + QLatin1Char('\n') + scope->contextText()
                      + QStringLiteral("\n```");
    for (const auto &cp : config.contextProviders) {
        const QString extra = cp.second ? cp.second() : QString();
        if (!extra.isEmpty()) context += QStringLiteral("\n\n") + cp.first + QStringLiteral(":\n```\n") + extra + QStringLiteral("\n```");
    }
    return context;
}

// ---------------------------------------------------------------------------------------

ChatSession::ChatSession(Config config, std::shared_ptr<Preferences> prefs, QObject *parent)
    : QObject(parent), d(std::make_unique<Impl>()) {
    d->q = this;
    d->config = std::move(config);
    d->prefs = prefs ? std::move(prefs) : std::make_shared<Preferences>();
    d->systemPrompt = d->buildSystemPrompt();
}

ChatSession::~ChatSession() {
    for (auto &r : d->requests) d->stop(r);
    for (auto &r : d->requests) Impl::joinAll(r);
}

const QList<ChatEntry> &ChatSession::entries() const { return d->entries; }
bool ChatSession::isBusy() const { return d->busy; }
bool ChatSession::isThinking() const { return d->thinkingNow(); }
bool ChatSession::isIndexing() const { return d->indexing; }
std::shared_ptr<Preferences> ChatSession::preferences() const { return d->prefs; }

// ---- sending ----------------------------------------------------------------------------

bool ChatSession::submit(const QString &prompt, DocumentEditor *scopeArg) {
    DocumentEditor *scope = scopeArg ? scopeArg : d->config.editor;
    if (!scope) return false;
    if (d->indexing || d->busy) return false;
    const QString text = trimJava(prompt);
    if (text.isEmpty()) return false;
    d->reap();

    d->ragBytes = 0;
    emit statusChanged();

    ChatEntry user;
    user.role = QStringLiteral("user");
    user.markdown = text;
    d->addEntry(user);
    emit entriesChanged(true);

    d->promptCount++;
    if (d->promptCount % 10 == 0 && d->config.onPromptNag) d->config.onPromptNag();

    const QString context = d->contextHeader(scope);
    const QString docText = scope->text();
    const QString sample = docText.size() > 500 ? docText.left(500) : docText;

    auto req = std::make_shared<Request>();
    req->scope = scope;
    d->current = req;
    d->requests.push_back(req);
    d->ensureRetriever(req, text, context, sample);
    return true;
}

void ChatSession::Impl::ensureRetriever(const std::shared_ptr<Request> &req, const QString &text,
                                        const QString &context, const QString &sample) {
    const auto retriever = config.retriever;
    if (!retriever || !retriever->needsInitialization(*prefs)) {
        startRequest(req, text, context, sample);
        return;
    }
    indexing = true;
    emit q->indexingChanged(true);
    const Preferences prefsCopy = *prefs;
    spawn(req, [this, req, retriever, prefsCopy, text, context, sample] {
        try {
            retriever->initialize(prefsCopy);
        } catch (...) {
            // Non-fatal
        }
        post([this, req, retriever, prefsCopy, text, context, sample] {
            indexing = false;
            emit q->indexingChanged(false);
            if (!req->stale.load()) startRequest(req, text, context, sample);
            if (retriever->didEmbeddingFail()) {
                const auto hint = DocumentRetriever::embeddingHint(prefsCopy.llmVendor, retriever->embeddingError());
                emit q->notice(hint.title, hint.message);
            }
        });
    });
}

void ChatSession::Impl::startRequest(const std::shared_ptr<Request> &req, const QString &text,
                                     const QString &context, const QString &sample) {
    // Ensure we have an LLM client
    if (!client) {
        try {
            client = LLMClientFactory::create(*prefs);
        } catch (const std::exception &e) {
            addAssistant(Msg::errorEntry(errorTypeName(&e), errorMessage(&e)));
            current.reset();
            emit q->entriesChanged(false);
            return;
        }
    }
    const std::shared_ptr<LLMClient> cl = client;
    const bool useTools = cl->supportsTools() && !toolsUnsupported.load();
    const QString workDir = workingDirImpl();

    if (history.isEmpty()) history.append({QStringLiteral("system"), systemPrompt});
    writeDevFile(QStringLiteral("glowingcat-ai-system-prompt.md"), systemPrompt);
    // History keeps only the bare user text; the per-turn context goes into a transient copy.
    history.append({QStringLiteral("user"), text});
    QList<ChatMessage> outbound = history;

    setBusy(true);
    emit q->entriesChanged(false);

    const Preferences prefsCopy = *prefs;
    const auto retriever = config.retriever;
    const QString sysPrompt = systemPrompt;
    DocumentEditor *scope = req->scope;
    const QString contentType = config.contentType;

    spawn(req, [this, req, cl, useTools, workDir, outbound, prefsCopy, retriever, sysPrompt, scope, contentType,
                text, context, sample]() mutable {
        // Observer: marshals agent events to the GUI thread and blocks for approvals.
        struct Obs : AgentObserver {
            Impl *d;
            std::shared_ptr<Request> req;
            std::shared_ptr<PendingApproval> last;
            ToolDecision onToolRequested(const ToolRequest &r) override {
                bool ask = r.awaitingApproval;
                if (ask) {
                    std::lock_guard<std::mutex> lk(d->alwaysMu);
                    if (d->always.contains(r.call.name)) ask = false;
                }
                auto pa = std::make_shared<PendingApproval>();
                last = pa;
                {
                    std::lock_guard<std::mutex> lk(req->mu);
                    req->approvals.push_back(pa);
                }
                const QString name = r.call.name;
                const QString desc = r.description;
                auto rq = req;
                Impl *dd = d;
                d->post([dd, rq, pa, name, desc, ask] {
                    if (rq->stale.load()) return;
                    ChatEntry card;
                    card.role = QStringLiteral("tool");
                    card.toolName = name;
                    card.argsDisplay = desc;
                    card.toolState = ask ? ToolState::Pending : ToolState::Running;
                    Extra x;
                    x.approval = pa;
                    pa->index = dd->addEntry(card, x);
                    dd->updateThinking();
                    emit dd->q->entriesChanged(false);
                    if (ask) emit dd->q->toolApprovalNeeded(pa->index);
                });
                if (!ask) return ToolDecision::Allow;
                const ToolDecision dec = pa->wait(req->token);
                if (dec == ToolDecision::Always) {
                    std::lock_guard<std::mutex> lk(d->alwaysMu);
                    d->always.insert(name);
                }
                return dec;
            }
            void onAssistantText(const QString &t) override { addText(t); }
            void onNotice(const QString &t) override { addText(t); }
            void addText(const QString &t) {
                Impl *dd = d;
                auto rq = req;
                d->post([dd, rq, t] {
                    if (rq->stale.load()) return;
                    dd->addAssistant(t);
                    emit dd->q->entriesChanged(false);
                });
            }
            void onToolResult(const ToolCall &, const QString &result, bool denied) override {
                Impl *dd = d;
                auto rq = req;
                auto pa = last;
                d->post([dd, rq, pa, result, denied] {
                    if (rq->stale.load() || !pa) return;
                    const int i = pa->index;
                    if (i < 0 || i >= dd->entries.size()) return;
                    ChatEntry &e = dd->entries[i];
                    if (denied) {
                        e.toolState = ToolState::Denied;
                    } else {
                        e.toolResult = result;
                        e.toolState = ToolState::Done;
                    }
                    emit dd->q->entriesChanged(false);
                });
            }
        };

        try {
            QString ctx = context;
            if (retriever && retriever->isInitialized()) {
                QString query = text;
                if (!sample.isEmpty()) query = text + QStringLiteral("\n\n") + sample;
                const QStringList docs = retriever->retrieve(query);
                if (!docs.isEmpty()) {
                    ctx += QStringLiteral("\n\nRelevant documentation:\n");
                    int bytes = 0;
                    for (const QString &doc : docs) {
                        ctx += QStringLiteral("\n---\n") + doc;
                        bytes += utf8Bytes(doc);
                    }
                    ragBytes = bytes;
                    post([this, req] {
                        if (!req->stale.load()) emit q->statusChanged();
                    });
                }
            }
            if (useTools) ctx += QStringLiteral("\n\n") + AgentRunner::agentNote(QDir::toNativeSeparators(workDir));
            const QString full = ctx + QStringLiteral("\n\nUser request: ") + text;
            outbound.last().content = full;
            writeDevFile(QStringLiteral("glowingcat-ai-prompt.md"), full);

            cl->setCancelToken(req->token);
            QString response;
            if (useTools) {
                SearchProvider sp;
                QString key;
                if (const auto info = VendorRegistry::searchProvider(prefsCopy.webSearchProvider)) {
                    sp.name = info->name;
                    sp.type = info->type;
                    sp.endpoint = info->endpoint;
                    key = prefsCopy.webSearchApiKey(info->name);
                }
                auto tools = std::make_shared<AgentTools>(workDir, sp, key, makeDefaultHttpClient());
                AgentRunner runner(cl, tools, sysPrompt);
                Obs obs;
                obs.d = this;
                obs.req = req;
                AgentRunResult res;
                try {
                    res = runner.run(outbound, obs, req->token);
                } catch (...) {
                    if (runner.toolsUnsupported()) toolsUnsupported = true;
                    throw;
                }
                if (runner.toolsUnsupported()) toolsUnsupported = true;
                if (res.cancelled) return;
                response = res.text;
            } else {
                response = cl->chat(outbound, sysPrompt);
            }
            if (req->stale.load()) return;
            // Keep the history clean too, so the model doesn't copy a doubled fence later
            const QString historyText =
                (contentType != QLatin1String("text") && contentType != QLatin1String("markdown"))
                    ? detail::unwrapNestedCodeFences(detail::normalizeNewlines(response))
                    : response;
            writeDevFile(QStringLiteral("glowingcat-ai-response.md"), response);
            post([this, req, response, historyText, scope] {
                if (req->stale.load()) return;
                current.reset();
                history.append({QStringLiteral("assistant"), historyText});
                setBusy(false);
                processResponse(response, scope);
            });
        } catch (const std::exception &e) {
            const QString type = errorTypeName(&e), msg = errorMessage(&e);
            post([this, req, type, msg] {
                if (req->stale.load()) return;
                current.reset();
                setBusy(false);
                addAssistant(Msg::errorEntry(type, msg));
                emit q->entriesChanged(false);
            });
        } catch (...) {
            post([this, req] {
                if (req->stale.load()) return;
                current.reset();
                setBusy(false);
                addAssistant(Msg::errorEntry(QStringLiteral("Exception"), QStringLiteral("null")));
                emit q->entriesChanged(false);
            });
        }
    });
}

void ChatSession::Impl::processResponse(const QString &response, DocumentEditor *doc) {
    const auto p = detail::parseResponse(response, config.contentType);
    switch (p.kind) {
    case detail::ParsedResponse::Kind::FullReplacement: {
        doc->setText(p.newSource);
        ChatEntry e;
        e.role = QStringLiteral("assistant");
        e.markdown = p.explanation.isEmpty() ? Msg::updatedSource() : p.explanation;
        e.copyContent = p.newSource;
        addEntry(e);
        break;
    }
    case detail::ParsedResponse::Kind::Diff: {
        ChatEntry e;
        e.role = QStringLiteral("assistant");
        e.markdown = p.explanation;  // empty: the renderers pick their default text
        e.isApproval = true;
        e.diff = p.diff;
        Extra x;
        if (doc != config.editor) x.scope = doc;
        addEntry(e, x);
        break;
    }
    case detail::ParsedResponse::Kind::Plain: {
        ChatEntry e;
        e.role = QStringLiteral("assistant");
        e.markdown = p.response;
        addEntry(e);
        break;
    }
    }
    emit q->entriesChanged(false);
}

// ---- cancel / clear ---------------------------------------------------------------------

void ChatSession::cancel() {
    if (d->current) {
        d->stop(d->current);
        d->current.reset();
    }
    for (int i = 0; i < d->entries.size(); ++i) {
        ChatEntry &e = d->entries[i];
        if (e.isTool() && e.toolState == ToolState::Pending) {
            e.toolState = ToolState::Denied;
            if (d->extras[i].approval) d->extras[i].approval->decide(ToolDecision::Deny);
        }
    }
    // Remove the last user message from history since we never got a response
    if (!d->history.isEmpty() && d->history.last().role == QLatin1String("user")) d->history.removeLast();
    if (!d->entries.isEmpty() && d->entries.last().role == QLatin1String("user")) {
        d->entries.removeLast();
        d->extras.removeLast();
    }
    d->setBusy(false);
    d->updateThinking();
    emit entriesChanged(false);
}

void ChatSession::clear() {
    if (d->current) {
        d->stop(d->current);
        d->current.reset();
        d->setBusy(false);
    }
    d->history.clear();
    d->entries.clear();
    d->extras.clear();
    d->updateThinking();
    if (auto *gc = dynamic_cast<GenericClient *>(d->client.get())) {
        if (auto cfg = gc->config()) cfg->resetGuid();
    }
    emit entriesChanged(false);
}

// ---- accept / reject / tools -------------------------------------------------------------

void ChatSession::acceptChanges(int index) {
    if (index < 0 || index >= d->entries.size()) return;
    ChatEntry &e = d->entries[index];
    if (!e.isApproval || e.accepted) return;
    DocumentEditor *target = d->extras[index].scope ? d->extras[index].scope : d->config.editor;
    if (!target) return;
    try {
        const QString patched = DiffApplier::apply(target->text(), e.diff);
        e.accepted = true;
        target->setText(patched);
    } catch (const DiffError &ex) {
        d->addAssistant(Msg::diffErrorRetry(ex.message()));
    }
    emit entriesChanged(false);
}

void ChatSession::rejectChanges(int index) {
    if (index < 0 || index >= d->entries.size()) return;
    d->entries[index].rejected = true;
    emit entriesChanged(false);
}

void ChatSession::toolDecision(int index, ToolDecision decision) {
    if (index < 0 || index >= d->entries.size()) return;
    ChatEntry &e = d->entries[index];
    if (!e.isTool() || e.toolState != ToolState::Pending) return;
    e.toolState = decision == ToolDecision::Deny ? ToolState::Denied : ToolState::Running;
    if (d->extras[index].approval) d->extras[index].approval->decide(decision);
    d->updateThinking();
    emit entriesChanged(false);
}

QString ChatSession::copyText(int index) const {
    if (index < 0 || index >= d->entries.size()) return {};
    const ChatEntry &e = d->entries[index];
    if (e.isApproval && !e.diff.isNull()) return e.diff;
    if (!e.copyContent.isNull()) return e.copyContent;
    return e.markdown;
}

// ---- client / prefs ----------------------------------------------------------------------

void ChatSession::setLlmClient(std::shared_ptr<LLMClient> client) { d->client = std::move(client); }

void ChatSession::refreshPreferences() {
    d->client.reset();
    d->toolsUnsupported = false;
}

// ---- folder / status ---------------------------------------------------------------------

QString ChatSession::workingDir() const { return d->workingDirImpl(); }

void ChatSession::setWorkingDirOverride(const QString &dir) {
    d->workDirOverride = dir.isEmpty() ? QString() : QDir(dir).absolutePath();
    emit statusChanged();
}

QString ChatSession::folderText() const {
    const QString dir = workingDir();
    return dir.isEmpty() ? Msg::folderNone() : Msg::folder(QDir::toNativeSeparators(dir));
}

QString ChatSession::statusText() const {
    DocumentEditor *editor = d->config.editor;
    if (!editor) return {};
    const int sp = utf8Bytes(d->systemPrompt);
    qint64 doc = utf8Bytes(editor->contextText());
    for (const auto &cp : d->config.contextProviders)
        if (cp.second) doc += utf8Bytes(cp.second());
    const QString docInfo = editor->text().size() > 20000 ? Msg::statusDocTruncated(groupDigits(doc))
                                                          : Msg::statusDoc(groupDigits(doc));
    return Msg::statusSystem(groupDigits(sp), groupDigits(d->ragBytes.load()), docInfo);
}

}  // namespace aichat
