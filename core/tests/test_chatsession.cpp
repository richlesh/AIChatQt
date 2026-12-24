#include "aichat/ChatSession.h"

#include "aichat/ConfigPaths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <functional>
#include <mutex>

using namespace aichat;

namespace {

class FakeEditor : public DocumentEditor {
public:
    QString doc, path, ctx;
    QString text() const override { return doc; }
    void setText(const QString &t) override { doc = t; }
    QString filePath() const override { return path; }
    QString contextText() const override { return ctx.isNull() ? doc : ctx; }
};

class FakeLLM : public LLMClient {
public:
    std::function<QString(const QList<ChatMessage> &)> plain = [](const QList<ChatMessage> &) { return QString("ok"); };
    std::function<AgentReply(int, const QList<AgentMessage> &)> agent;
    bool tools = false;
    std::atomic<int> toolCalls{0};
    std::mutex mu;
    QList<ChatMessage> lastMessages;
    QString lastSystem;
    int chatCalls = 0;

    QString chat(const QList<ChatMessage> &m, const QString &sys) override {
        {
            std::lock_guard<std::mutex> lk(mu);
            lastMessages = m;
            lastSystem = sys;
            ++chatCalls;
        }
        return plain(m);
    }
    bool supportsTools() const override { return tools; }
    AgentReply chatWithTools(const QString &, const QList<AgentMessage> &m, const QList<ToolSpec> &) override {
        return agent(toolCalls++, m);
    }
    QList<ChatMessage> messages() {
        std::lock_guard<std::mutex> lk(mu);
        return lastMessages;
    }
};

AgentReply callReply(const QString &name, const QString &args, const QString &id = "c1") {
    AgentReply r;
    r.toolCalls = {{id, name, args}};
    return r;
}

}  // namespace

class ChatSessionTest : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    FakeEditor editor;
    std::shared_ptr<FakeLLM> llm;
    std::unique_ptr<ChatSession> session;
    int nags = 0;

    void make(const QString &contentType = "text", bool tools = false) {
        llm = std::make_shared<FakeLLM>();
        llm->tools = tools;
        ChatSession::Config cfg;
        cfg.editor = &editor;
        cfg.contentType = contentType;
        cfg.systemPrompt = "SYS PROMPT";
        cfg.onPromptNag = [this] { ++nags; };
        session = std::make_unique<ChatSession>(cfg, std::make_shared<Preferences>());
        session->setLlmClient(llm);
        nags = 0;
    }
    void send(const QString &p, DocumentEditor *scope = nullptr) {
        QVERIFY(session->submit(p, scope));
        QTRY_VERIFY(!session->isBusy());
    }

private slots:
    void initTestCase() {
        QVERIFY(tmp.isValid());
        ConfigPaths::setHomeOverride(tmp.path());
    }
    void cleanupTestCase() { ConfigPaths::setHomeOverride(QString()); }
    void init() {
        editor.doc = "doc text";
        editor.path.clear();
        editor.ctx = QString();
        make();
    }

    void plainAnswer() {
        llm->plain = [](const QList<ChatMessage> &) { return QString("Hello there"); };
        QSignalSpy busy(session.get(), &ChatSession::busyChanged);
        QVERIFY(session->submit("  hi  "));
        QVERIFY(session->isBusy());
        QTRY_VERIFY(!session->isBusy());
        QCOMPARE(busy.size(), 2);
        QCOMPARE(session->entries().size(), 2);
        QCOMPARE(session->entries()[0].role, QString("user"));
        QCOMPARE(session->entries()[0].markdown, QString("hi"));
        QCOMPARE(session->entries()[1].role, QString("assistant"));
        QCOMPARE(session->entries()[1].markdown, QString("Hello there"));
        QCOMPARE(session->copyText(1), QString("Hello there"));
        QCOMPARE(llm->lastSystem.startsWith("SYS PROMPT"), true);
        QVERIFY(llm->lastSystem.endsWith("\nResponses should be in English."));
    }

    void ignoredWhenEmptyOrBusy() {
        QVERIFY(!session->submit("   \n"));
        QVERIFY(session->entries().isEmpty());
        llm->plain = [](const QList<ChatMessage> &) { QThread::msleep(200); return QString("x"); };
        QVERIFY(session->submit("one"));
        QVERIFY(!session->submit("two"));
        QTRY_VERIFY(!session->isBusy());
        QCOMPARE(session->entries().size(), 2);
    }

    void contextShapeAndCleanHistory() {
        editor.path = "/x/doc.txt";
        editor.doc = "BODY";
        editor.ctx = "CTX";
        send("first");
        const auto m = llm->messages();
        QCOMPARE(m.size(), 2);
        QCOMPARE(m[0].role, QString("system"));
        QCOMPARE(m[0].content.startsWith("SYS PROMPT"), true);
        QCOMPARE(m[1].role, QString("user"));
        const QRegularExpression re(
            R"(^Current date/time: \d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(Z|[+-]\d\d:\d\d(:\d\d)?) \([^)]+\)\n\nCurrent document: /x/doc\.txt\n```text\nCTX\n```\n\nUser request: first$)");
        QVERIFY2(re.match(m[1].content).hasMatch(), qPrintable(m[1].content));

        llm->plain = [](const QList<ChatMessage> &) { return QString("second answer"); };
        send("second");
        const auto m2 = llm->messages();
        QCOMPARE(m2.size(), 4);   // system, user(bare), assistant, user(augmented)
        QCOMPARE(m2[1].content, QString("first"));           // history keeps bare text
        QCOMPARE(m2[2].role, QString("assistant"));
        QCOMPARE(m2[2].content, QString("ok"));
        QVERIFY(m2[3].content.contains("User request: second"));
        QCOMPARE(m2.count(), 4);
    }

    void unsavedDocumentPathIsNull() {
        send("hi");
        QVERIFY(llm->messages()[1].content.contains("Current document: null\n```text\n"));
    }

    void contextProviders() {
        ChatSession::Config cfg;
        cfg.editor = &editor;
        cfg.contextProviders = {{"Console", [] { return QString("out"); }}, {"Empty", [] { return QString(); }}};
        session = std::make_unique<ChatSession>(cfg, nullptr);
        session->setLlmClient(llm);
        send("hi");
        const QString c = llm->messages().last().content;
        QVERIFY(c.contains("\n\nConsole:\n```\nout\n```"));
        QVERIFY(!c.contains("Empty:"));
    }

    void devFilesWrittenToConfigDir() {
        llm->plain = [](const QList<ChatMessage> &) { return QString("RESP"); };
        send("write files");
        const QString dir = ConfigPaths::configDir();
        QVERIFY(dir.startsWith(QFileInfo(tmp.path()).canonicalFilePath()) || dir.startsWith(tmp.path()));
        auto rd = [&](const QString &n) {
            QFile f(dir + "/" + n);
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString("<missing>");
        };
        QVERIFY(rd("glowingcat-ai-system-prompt.md").startsWith("SYS PROMPT"));
        QVERIFY(rd("glowingcat-ai-prompt.md").endsWith("User request: write files"));
        QCOMPARE(rd("glowingcat-ai-response.md"), QString("RESP"));
#ifndef Q_OS_WIN
        QCOMPARE(QFileInfo(dir + "/glowingcat-ai-response.md").permissions() & (QFile::ReadGroup | QFile::ReadOther), QFileDevice::Permissions());
#endif
    }

    void nagEveryTenthPrompt() {
        for (int i = 1; i <= 21; ++i) {
            QVERIFY(session->submit(QString("p%1").arg(i)));
            QTRY_VERIFY(!session->isBusy());
            if (i == 9) QCOMPARE(nags, 0);
            if (i == 10) QCOMPARE(nags, 1);
        }
        QCOMPARE(nags, 2);
    }

    void fullReplacementAppliedImmediately() {
        llm->plain = [](const QList<ChatMessage> &) { return QString("I changed it.\n```fulltext\nNEW\nDOC\n```"); };
        send("rewrite");
        QCOMPARE(editor.doc, QString("NEW\nDOC"));
        const auto &e = session->entries().last();
        QCOMPARE(e.markdown, QString("I changed it."));
        QVERIFY(!e.isApproval);
        QCOMPARE(session->copyText(session->entries().size() - 1), QString("NEW\nDOC"));
    }

    void fullReplacementDefaultText() {
        llm->plain = [](const QList<ChatMessage> &) { return QString("```fulltext\nZ\n```"); };
        send("rewrite");
        QCOMPARE(editor.doc, QString("Z"));
        QCOMPARE(session->entries().last().markdown, QString("Updated the source code."));
    }

    void diffProposalAcceptAndReject() {
        editor.doc = "one\ntwo\nthree\n";
        llm->plain = [](const QList<ChatMessage> &) {
            return QString("Fix:\n```diff\n@@ -1,3 +1,3 @@\n one\n-two\n+TWO\n three\n```");
        };
        send("change");
        QCOMPARE(editor.doc, QString("one\ntwo\nthree\n"));  // not applied yet
        const int idx = session->entries().size() - 1;
        const auto e = session->entries()[idx];
        QVERIFY(e.isApproval);
        QCOMPARE(e.markdown, QString("Fix:"));
        QVERIFY(e.diff.startsWith("@@ -1,3 +1,3 @@"));
        QCOMPARE(session->copyText(idx), e.diff);
        session->acceptChanges(idx);
        QCOMPARE(editor.doc, QString("one\nTWO\nthree\n"));
        QVERIFY(session->entries()[idx].accepted);

        editor.doc = "one\ntwo\nthree\n";
        send("again");
        const int idx2 = session->entries().size() - 1;
        session->rejectChanges(idx2);
        QVERIFY(session->entries()[idx2].rejected);
        QCOMPARE(editor.doc, QString("one\ntwo\nthree\n"));
    }

    void diffWithoutExplanationHasDefaultText() {
        llm->plain = [](const QList<ChatMessage> &) { return QString("```diff\n-doc text\n+x\n```"); };
        send("go");
        // Java stores the (empty) explanation; each renderer picks its own default text.
        QVERIFY(session->entries().last().isApproval);
        QVERIFY(session->entries().last().markdown.isEmpty());
    }

    void scrollFlagOnlyForUserSend() {
        const QString work = tmp.filePath("work_scroll");
        QDir().mkpath(work);
        editor.path = work + "/doc.txt";
        make("text", true);
        llm->agent = [](int step, const QList<AgentMessage> &) -> AgentReply {
            if (step == 0) return callReply("write_file", R"({"path":"s.txt","content":"x"})");
            return AgentReply{"final", {}};
        };
        QList<bool> flags;
        connect(session.get(), &ChatSession::entriesChanged, this, [&](bool f) { flags.append(f); });
        QSignalSpy approval(session.get(), &ChatSession::toolApprovalNeeded);
        QVERIFY(session->submit("go"));
        QVERIFY(!flags.isEmpty());
        QCOMPARE(flags.first(), true);           // the user bubble
        QTRY_COMPARE(approval.size(), 1);
        session->toolDecision(approval.at(0).at(0).toInt(), ToolDecision::Allow);
        QTRY_VERIFY(!session->isBusy());
        QCOMPARE(session->entries().last().markdown, QString("final"));
        QVERIFY(flags.size() >= 4);              // user, busy, card, decision, result, answer
        for (int i = 1; i < flags.size(); ++i) QVERIFY2(!flags[i], qPrintable(QString("entry %1").arg(i)));
        // error entry
        flags.clear();
        llm->tools = false;
        llm->plain = [](const QList<ChatMessage> &) -> QString { throw LLMError("boom"); };
        QVERIFY(session->submit("fail"));
        QTRY_VERIFY(!session->isBusy());
        QCOMPARE(flags.first(), true);
        for (int i = 1; i < flags.size(); ++i) QVERIFY(!flags[i]);
        disconnect(session.get(), &ChatSession::entriesChanged, this, nullptr);
    }

    void thinkingHiddenWhileToolPending() {
        const QString work = tmp.filePath("work_think");
        QDir().mkpath(work);
        editor.path = work + "/doc.txt";
        make("text", true);
        llm->agent = [](int step, const QList<AgentMessage> &) -> AgentReply {
            if (step == 0) return callReply("write_file", R"({"path":"t.txt","content":"x"})");
            return AgentReply{"done", {}};
        };
        QSignalSpy approval(session.get(), &ChatSession::toolApprovalNeeded);
        QSignalSpy thinking(session.get(), &ChatSession::thinkingChanged);
        QVERIFY(!session->isThinking());
        QVERIFY(session->submit("go"));
        QVERIFY(session->isBusy());
        QVERIFY(session->isThinking());
        QTRY_COMPARE(approval.size(), 1);
        QVERIFY(session->isBusy());
        QVERIFY(!session->isThinking());          // card is Pending
        session->toolDecision(approval.at(0).at(0).toInt(), ToolDecision::Allow);
        QVERIFY(session->isThinking());           // true again after the decision
        QTRY_VERIFY(!session->isBusy());
        QVERIFY(!session->isThinking());
        QVERIFY(thinking.size() >= 3);            // on, off (pending), on, off
        QCOMPARE(thinking.last().at(0).toBool(), false);
    }

    void refreshPreferencesKeepsInMemoryValues() {
        auto prefs = std::make_shared<Preferences>();
        ChatSession::Config cfg;
        cfg.editor = &editor;
        ChatSession s(cfg, prefs);
        prefs->llmModel = "in-memory-model-not-on-disk";
        prefs->aiFontSize = 31;
        s.refreshPreferences();
        QCOMPARE(s.preferences()->llmModel, QString("in-memory-model-not-on-disk"));
        QCOMPARE(s.preferences()->aiFontSize, 31);
    }

    void errorWithoutMessageSaysNull() {
        llm->plain = [](const QList<ChatMessage> &) -> QString { throw 42; };
        send("go");
        QCOMPARE(session->entries().last().markdown, QString("Error (Exception): null"));
    }

    void diffAppliesToScopeDocument() {
        FakeEditor selection;
        selection.doc = "sel one\nsel two\n";
        llm->plain = [](const QList<ChatMessage> &) { return QString("```diff\n@@ -1,2 +1,2 @@\n sel one\n-sel two\n+SEL\n```"); };
        send("edit selection", &selection);
        QVERIFY(llm->messages().last().content.contains("sel one"));
        QVERIFY(!llm->messages().last().content.contains("doc text"));
        session->acceptChanges(session->entries().size() - 1);
        QCOMPARE(selection.doc, QString("sel one\nSEL\n"));
        QCOMPARE(editor.doc, QString("doc text"));
    }

    void fullReplacementGoesToScope() {
        FakeEditor selection;
        selection.doc = "sel";
        llm->plain = [](const QList<ChatMessage> &) { return QString("```fulltext\nREPL\n```"); };
        send("x", &selection);
        QCOMPARE(selection.doc, QString("REPL"));
        QCOMPARE(editor.doc, QString("doc text"));
    }

    void diffErrorFromBrokenHunk() {
        llm->plain = [](const QList<ChatMessage> &) { return QString("```diff\n@@ -99999999999 +1 @@\n-a\n+b\n```"); };
        send("go");
        const int idx = session->entries().size() - 1;
        session->acceptChanges(idx);
        QCOMPARE(session->entries().size(), idx + 2);
        const QString m = session->entries().last().markdown;
        QVERIFY2(m.startsWith("Failed to apply diff: "), qPrintable(m));
        QVERIFY(m.endsWith(". Try asking the AI to regenerate the changes."));
        QCOMPARE(session->entries().last().role, QString("assistant"));
        QVERIFY(!session->entries()[idx].accepted);
    }

    void errorEntry() {
        llm->plain = [](const QList<ChatMessage> &) -> QString { throw LLMError("HTTP 500: boom"); };
        send("go");
        QCOMPARE(session->entries().size(), 2);
        QCOMPARE(session->entries()[1].markdown, QString("Error (RuntimeException): HTTP 500: boom"));
        QCOMPARE(session->entries()[1].role, QString("assistant"));
        // History keeps the user text (Java does not remove it on error)
        llm->plain = [](const QList<ChatMessage> &) { return QString("ok"); };
        send("again");
        const auto m = llm->messages();
        QCOMPARE(m.size(), 3);  // system, user, user(augmented)
    }

    void nonCodeContentTypeUnwrapsFences() {
        make("cpp");
        llm->plain = [](const QList<ChatMessage> &) { return QString("````markdown\n```fulltext\nint x;\n```\n````"); };
        send("go");
        QCOMPARE(editor.doc, QString("int x;"));
        llm->plain = [](const QList<ChatMessage> &) { return QString("ok"); };
        send("next");
        QCOMPARE(llm->messages()[2].content, QString("```fulltext\nint x;\n```"));
    }

    void cancelDuringRequest() {
        std::atomic_bool release{false};
        llm->plain = [&](const QList<ChatMessage> &) {
            while (!release) QThread::msleep(10);
            return QString("late answer");
        };
        QVERIFY(session->submit("slow"));
        QVERIFY(session->isBusy());
        session->cancel();
        QVERIFY(!session->isBusy());
        QVERIFY(session->entries().isEmpty());  // the user entry is removed
        release = true;
        QTest::qWait(300);                       // the late answer is dropped
        QVERIFY(session->entries().isEmpty());
        // history lost the cancelled user message: next send has system + user only
        llm->plain = [](const QList<ChatMessage> &) { return QString("fresh"); };
        send("again");
        QCOMPARE(llm->messages().size(), 2);
        QCOMPARE(session->entries().last().markdown, QString("fresh"));
    }

    void clearResetsEverything() {
        send("a");
        send("b");
        QCOMPARE(session->entries().size(), 4);
        session->clear();
        QVERIFY(session->entries().isEmpty());
        send("c");
        QCOMPARE(llm->messages().size(), 2);  // history was cleared (only system + new user)
    }

    void toolApprovalAllowAlwaysDeny() {
        const QString work = tmp.filePath("work");
        QDir().mkpath(work);
        editor.path = work + "/doc.txt";
        make("text", true);
        llm->agent = [](int step, const QList<AgentMessage> &) -> AgentReply {
            if (step < 3)
                return callReply("write_file", QString(R"({"path":"f%1.txt","content":"x"})").arg(step),
                                 QString("c%1").arg(step));
            return AgentReply{"all done", {}};
        };
        QSignalSpy approval(session.get(), &ChatSession::toolApprovalNeeded);
        QVERIFY(session->submit("write things"));
        QTRY_COMPARE(approval.size(), 1);
        int idx = approval.takeFirst().at(0).toInt();
        QVERIFY(session->entries()[idx].isTool());
        QCOMPARE(session->entries()[idx].toolName, QString("write_file"));
        QCOMPARE(session->entries()[idx].toolState, ToolState::Pending);
        QVERIFY(!session->entries()[idx].argsDisplay.isEmpty());
        QVERIFY(session->isBusy());
        QVERIFY(!QFileInfo::exists(work + "/f0.txt"));   // worker is blocked
        session->toolDecision(idx, ToolDecision::Allow);
        QCOMPARE(session->entries()[idx].toolState, ToolState::Running);
        QTRY_COMPARE(session->entries()[idx].toolState, ToolState::Done);
        QVERIFY(QFileInfo::exists(work + "/f0.txt"));

        QTRY_COMPARE(approval.size(), 1);   // second write asks again
        idx = approval.takeFirst().at(0).toInt();
        session->toolDecision(idx, ToolDecision::Deny);
        QCOMPARE(session->entries()[idx].toolState, ToolState::Denied);
        QTRY_COMPARE(approval.size(), 1);   // third write
        idx = approval.takeFirst().at(0).toInt();
        session->toolDecision(idx, ToolDecision::Always);
        QTRY_VERIFY(!session->isBusy());
        QVERIFY(!QFileInfo::exists(work + "/f1.txt"));
        QVERIFY(QFileInfo::exists(work + "/f2.txt"));
        QCOMPARE(session->entries().last().markdown, QString("all done"));

        // Always sticks for the rest of the session: no approval for the next write
        llm->toolCalls = 0;
        QVERIFY(session->submit("again"));
        QTRY_VERIFY(!session->isBusy());
        QCOMPARE(approval.size(), 0);
        QVERIFY(QFileInfo::exists(work + "/f0.txt"));
    }

    void cancelDuringApproval() {
        const QString work = tmp.filePath("work2");
        QDir().mkpath(work);
        editor.path = work + "/doc.txt";
        make("text", true);
        llm->agent = [](int, const QList<AgentMessage> &) { return callReply("write_file", R"({"path":"n.txt","content":"x"})"); };
        QSignalSpy approval(session.get(), &ChatSession::toolApprovalNeeded);
        QVERIFY(session->submit("write"));
        QTRY_COMPARE(approval.size(), 1);
        const int idx = approval.at(0).at(0).toInt();
        session->cancel();
        QVERIFY(!session->isBusy());
        QCOMPARE(session->entries()[idx].toolState, ToolState::Denied);
        // the card stays (last entry is not a user entry), the user entry too (Java: only a trailing user entry goes)
        QCOMPARE(session->entries().size(), 2);
        QTest::qWait(300);
        QVERIFY(!QFileInfo::exists(work + "/n.txt"));
        QCOMPARE(session->entries().size(), 2);
        QVERIFY(!session->isBusy());
        // a new request works afterwards
        llm->agent = [](int, const QList<AgentMessage> &) { return AgentReply{"fine", {}}; };
        send("next");
        QCOMPARE(session->entries().last().markdown, QString("fine"));
    }

    void destructorWhileWaitingForApproval() {
        const QString work = tmp.filePath("work3");
        QDir().mkpath(work);
        editor.path = work + "/doc.txt";
        make("text", true);
        llm->agent = [](int, const QList<AgentMessage> &) { return callReply("write_file", R"({"path":"n.txt","content":"x"})"); };
        QSignalSpy approval(session.get(), &ChatSession::toolApprovalNeeded);
        QVERIFY(session->submit("write"));
        QTRY_COMPARE(approval.size(), 1);
        session.reset();   // must cancel and join without hanging
        QVERIFY(!QFileInfo::exists(work + "/n.txt"));
    }

    void toolsUnsupportedFallsBackToChat() {
        const QString work = tmp.filePath("work4");
        QDir().mkpath(work);
        editor.path = work + "/doc.txt";
        make("text", true);
        llm->agent = [](int, const QList<AgentMessage> &) -> AgentReply { throw ToolsUnsupportedError("no tools"); };
        llm->plain = [](const QList<ChatMessage> &) { return QString("plain reply"); };
        send("hi");
        QVERIFY(llm->messages()[1].content.contains("Agent tools: you can call tools"));
        QCOMPARE(session->entries().size(), 3);
        QVERIFY(session->entries()[1].markdown.startsWith("This model doesn't support tools"));
        QCOMPARE(session->entries()[2].markdown, QString("plain reply"));
        // later prompts skip tools entirely
        const int calls = llm->toolCalls;
        send("again");
        QCOMPARE(int(llm->toolCalls), calls);
        QVERIFY(!llm->messages().last().content.contains("Agent tools:"));
    }

    void statusAndFolderText() {
        editor.doc = "abc";
        editor.ctx = QString::fromUtf8("h\xC3\xA9llo");  // 6 bytes
        const int sp = QString("SYS PROMPT\nResponses should be in English.").toUtf8().size();
        QCOMPARE(session->statusText(), QString("System: %1 bytes    RAG: 0 bytes    Document: 6 bytes").arg(sp));
        editor.doc = QString(20001, 'a');
        editor.ctx = QString(20000, 'a');
        QVERIFY(session->statusText().endsWith("Document: 20,000 bytes (truncated to 20,000 for LLM)"));
        editor.doc = QString(30000, 'a');
        editor.ctx = editor.doc;
        QVERIFY(session->statusText().endsWith("Document: 30,000 bytes (truncated to 20,000 for LLM)"));
        editor.doc = "short";
        editor.ctx = QString();
        QVERIFY(session->statusText().endsWith("    RAG: 0 bytes    Document: 5 bytes"));
        QVERIFY(session->statusText().startsWith("System: "));

        QCOMPARE(session->folderText(), QString("Folder: none (save the document or click Set Directory)"));
        const QString work = tmp.filePath("folder");
        QDir().mkpath(work);
        editor.path = work + "/a.txt";
        QCOMPARE(session->workingDir(), QDir(work).absolutePath());
        QCOMPARE(session->folderText(), "Folder: " + QDir::toNativeSeparators(QDir(work).absolutePath()));
        const QString other = tmp.filePath("other");
        QDir().mkpath(other);
        session->setWorkingDirOverride(other);
        QCOMPARE(session->workingDir(), QDir(other).absolutePath());
        session->setWorkingDirOverride(tmp.filePath("missing"));   // not a directory: falls back to the document
        QCOMPARE(session->workingDir(), QDir(work).absolutePath());
    }

    void systemPromptDefaultAndStatusSystemBytes() {
        ChatSession::Config cfg;
        cfg.editor = &editor;
        editor.doc = "d";
        ChatSession s(cfg, nullptr);
        const QString expected = "You are an AI writing assistant.\nResponses should be in English.";
        QVERIFY(s.statusText().startsWith(QString("System: %1 bytes").arg(expected.toUtf8().size())));
    }
};

QTEST_GUILESS_MAIN(ChatSessionTest)
#include "test_chatsession.moc"
