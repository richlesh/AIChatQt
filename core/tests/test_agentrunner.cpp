#include "aichat/AgentRunner.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>
#include <functional>

using namespace aichat;

namespace {

class FakeLLM : public LLMClient {
public:
    std::function<AgentReply(int step, const QList<AgentMessage> &)> script;
    int toolCalls = 0;
    int plainCalls = 0;
    QList<AgentMessage> lastConv;
    QList<ToolSpec> lastSpecs;
    QString plainAnswer = "plain answer";
    bool tools = true;

    QString chat(const QList<ChatMessage> &, const QString &) override { ++plainCalls; return plainAnswer; }
    bool supportsTools() const override { return tools; }
    AgentReply chatWithTools(const QString &, const QList<AgentMessage> &m, const QList<ToolSpec> &s) override {
        lastConv = m;
        lastSpecs = s;
        return script(toolCalls++, m);
    }
};

struct Obs : AgentObserver {
    QList<ToolDecision> decisions;   // consumed in order; Allow when empty
    QList<ToolRequest> requests;
    QStringList results, texts, notices;
    QList<bool> deniedFlags;
    std::function<void()> onRequest;
    ToolDecision onToolRequested(const ToolRequest &r) override {
        requests << r;
        if (onRequest) onRequest();
        return decisions.isEmpty() ? ToolDecision::Allow : decisions.takeFirst();
    }
    void onAssistantText(const QString &t) override { texts << t; }
    void onToolResult(const ToolCall &, const QString &r, bool d) override { results << r; deniedFlags << d; }
    void onNotice(const QString &t) override { notices << t; }
};

AgentReply callReply(const QString &name, const QString &args, const QString &id = "c1", const QString &text = {}) {
    AgentReply r;
    r.text = text;
    r.toolCalls = {{id, name, args}};
    return r;
}

}  // namespace

class AgentRunnerTest : public QObject {
    Q_OBJECT
    QTemporaryDir base;
    QString work, home;
    std::shared_ptr<FakeLLM> llm = std::make_shared<FakeLLM>();
    QList<ChatMessage> history{{"user", "hi"}};

    std::unique_ptr<AgentRunner> runner() {
        llm = std::make_shared<FakeLLM>();
        auto tools = std::make_shared<AgentTools>(work, SearchProvider{}, "", nullptr, home);
        return std::make_unique<AgentRunner>(llm, tools, "SYS");
    }

private slots:
    void initTestCase() {
        QVERIFY(base.isValid());
        work = base.filePath("work");
        home = base.filePath("home");
        QDir().mkpath(work);
        QFile f(work + "/a.txt");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("contents");
    }

    void toolCallThenFinalAnswer() {
        auto r = runner();
        llm->script = [](int step, const QList<AgentMessage> &) {
            return step == 0 ? callReply("read_file", R"({"path":"a.txt"})", "c1", "looking") : AgentReply{"done", {}};
        };
        Obs obs;
        auto res = r->run(history, obs);
        QCOMPARE(res.text, QString("done"));
        QVERIFY(!res.cancelled);
        QCOMPARE(obs.results, QStringList({"contents"}));
        QCOMPARE(obs.texts, QStringList({"looking"}));
        QCOMPARE(obs.requests.size(), 1);
        QVERIFY(!obs.requests[0].awaitingApproval);
        QCOMPARE(obs.requests[0].spec.name, QString("read_file"));
        QCOMPARE(obs.requests[0].description, QString("a.txt"));
        // conversation: user, assistant(with call), tool result
        QCOMPARE(llm->lastConv.size(), 3);
        QCOMPARE(llm->lastConv[1].role, QString("assistant"));
        QCOMPARE(llm->lastConv[2].role, QString("tool"));
        QCOMPARE(llm->lastConv[2].toolCallId, QString("c1"));
        QCOMPARE(llm->lastConv[2].text, QString("contents"));
        QVERIFY(!llm->lastSpecs.isEmpty());
    }

    void stepCapAt25() {
        auto r = runner();
        llm->script = [](int, const QList<AgentMessage> &) { return callReply("list_directory", "{}"); };
        Obs obs;
        auto res = r->run(history, obs);
        QCOMPARE(res.text, QString("Stopped after 25 tool steps without a final answer."));
        QCOMPARE(llm->toolCalls, 25);
        QCOMPARE(obs.results.size(), 25);
    }

    void denialTellsModel() {
        auto r = runner();
        llm->script = [](int step, const QList<AgentMessage> &) {
            return step == 0 ? callReply("write_file", R"({"path":"n.txt","content":"x"})") : AgentReply{"ok", {}};
        };
        Obs obs;
        obs.decisions = {ToolDecision::Deny};
        auto res = r->run(history, obs);
        QCOMPARE(res.text, QString("ok"));
        QVERIFY(obs.requests[0].awaitingApproval);
        QCOMPARE(obs.deniedFlags, QList<bool>({true}));
        QCOMPARE(llm->lastConv.last().text, QString("The user denied this tool call."));
        QVERIFY(!QFile::exists(work + "/n.txt"));
    }

    void allowRunsWriteButAsksEachTime() {
        auto r = runner();
        llm->script = [](int step, const QList<AgentMessage> &) {
            return step < 2 ? callReply("write_file", QString(R"({"path":"w%1.txt","content":"x"})").arg(step))
                            : AgentReply{"ok", {}};
        };
        Obs obs;
        obs.decisions = {ToolDecision::Allow, ToolDecision::Allow};
        r->run(history, obs);
        QCOMPARE(obs.requests.size(), 2);
        QVERIFY(obs.requests[0].awaitingApproval && obs.requests[1].awaitingApproval);
        QVERIFY(QFile::exists(work + "/w0.txt") && QFile::exists(work + "/w1.txt"));
        QVERIFY(!r->isAlwaysAllowed("write_file"));
    }

    void alwaysSkipsFurtherPrompts() {
        auto r = runner();
        llm->script = [](int step, const QList<AgentMessage> &) {
            return step < 3 ? callReply("write_file", QString(R"({"path":"al%1.txt","content":"x"})").arg(step))
                            : AgentReply{"ok", {}};
        };
        Obs obs;
        obs.decisions = {ToolDecision::Always};
        r->run(history, obs);
        QCOMPARE(obs.requests.size(), 3);
        QVERIFY(obs.requests[0].awaitingApproval);
        QVERIFY(!obs.requests[1].awaitingApproval && !obs.requests[2].awaitingApproval);
        QVERIFY(r->isAlwaysAllowed("write_file"));
        QVERIFY(!r->isAlwaysAllowed("run_command"));
        QVERIFY(QFile::exists(work + "/al2.txt"));
        // persists into the next run of the same session
        Obs obs2;
        llm->toolCalls = 0;
        r->run(history, obs2);
        QVERIFY(!obs2.requests[0].awaitingApproval);
    }

    void toolsUnsupportedFallsBackAndSticks() {
        auto r = runner();
        llm->script = [](int, const QList<AgentMessage> &) -> AgentReply { throw ToolsUnsupportedError("no tools"); };
        Obs obs;
        QVERIFY(r->useTools());
        auto res = r->run(history, obs);
        QCOMPARE(res.text, QString("plain answer"));
        QCOMPARE(obs.notices, QStringList({"This model doesn't support tools, so it is answering without web search, files or commands."}));
        QVERIFY(r->toolsUnsupported());
        QVERIFY(!r->useTools());
        r->resetToolsUnsupported();
        QVERIFY(r->useTools());
    }

    void toolsUnsupportedAfterFirstStepPropagates() {
        auto r = runner();
        llm->script = [](int step, const QList<AgentMessage> &) -> AgentReply {
            if (step == 0) return callReply("list_directory", "{}");
            throw ToolsUnsupportedError("no tools");
        };
        Obs obs;
        QVERIFY_THROWS_EXCEPTION(ToolsUnsupportedError, r->run(history, obs));
    }

    void llmErrorPropagates() {
        auto r = runner();
        llm->script = [](int, const QList<AgentMessage> &) -> AgentReply { throw LLMError("HTTP 500"); };
        Obs obs;
        QVERIFY_THROWS_EXCEPTION(LLMError, r->run(history, obs));
    }

    void cancelDuringApproval() {
        auto r = runner();
        auto cancel = makeCancelToken();
        llm->script = [](int, const QList<AgentMessage> &) { return callReply("write_file", R"({"path":"c.txt","content":"x"})"); };
        Obs obs;
        obs.onRequest = [cancel] { cancel->store(true); };
        auto res = r->run(history, obs, cancel);
        QVERIFY(res.cancelled);
        QVERIFY(!QFile::exists(work + "/c.txt"));
        QCOMPARE(llm->toolCalls, 1);
    }

    void cancelBeforeStart() {
        auto r = runner();
        auto cancel = makeCancelToken();
        cancel->store(true);
        llm->script = [](int, const QList<AgentMessage> &) { return AgentReply{"x", {}}; };
        Obs obs;
        QVERIFY(r->run(history, obs, cancel).cancelled);
        QCOMPARE(llm->toolCalls, 0);
    }

    void unknownToolStillReported() {
        auto r = runner();
        llm->script = [](int step, const QList<AgentMessage> &) {
            return step == 0 ? callReply("nope", "{}") : AgentReply{"fine", {}};
        };
        Obs obs;
        r->run(history, obs);
        QCOMPARE(obs.results, QStringList({"Error: unknown tool 'nope'"}));
    }
};

QTEST_MAIN(AgentRunnerTest)
#include "test_agentrunner.moc"
