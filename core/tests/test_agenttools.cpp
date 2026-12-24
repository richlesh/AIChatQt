#include "aichat/AgentTools.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace aichat;

namespace {

class FakeHttp : public HttpClient {
public:
    HttpResponse response;
    HttpRequest last;
    int calls = 0;
    HttpResponse send(const HttpRequest &r, CancelToken) override {
        last = r;
        ++calls;
        return response;
    }
};

QString json(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

}  // namespace

class AgentToolsTest : public QObject {
    Q_OBJECT
    QTemporaryDir base;
    QString work, home;
    std::shared_ptr<FakeHttp> http = std::make_shared<FakeHttp>();

    std::unique_ptr<AgentTools> tools(const SearchProvider &p = {}, const QString &key = {}) {
        return std::make_unique<AgentTools>(work, p, key, http, home);
    }

private slots:
    void initTestCase() {
        QVERIFY(base.isValid());
        work = base.filePath("work");
        home = base.filePath("home");
        QDir().mkpath(work);
        QDir().mkpath(home + "/.ssh");
    }

    void specsMatchJava() {
        auto t = tools();
        auto specs = t->specs();
        QStringList names;
        for (auto &s : specs) names << s.name;
        QCOMPARE(names, QStringList({"web_fetch", "list_directory", "read_file", "write_file", "run_command"}));
        QVERIFY(!specs[0].needsApproval && !specs[1].needsApproval && !specs[2].needsApproval);
        QVERIFY(specs[3].needsApproval && specs[4].needsApproval);
        QCOMPARE(specs[4].description,
                 QString("Run a shell command in the working folder and return its output and exit code. "
                         "The user must approve each command. Times out after 120 seconds."));
        QCOMPARE(specs[3].parameters.value("required").toArray().size(), 2);
        QCOMPARE(specs[1].parameters.value("required").toArray().size(), 0);

        auto withSearch = tools({"Brave", "brave", "https://x/search"}, "key");
        QCOMPARE(withSearch->specs().first().name, QString("web_search"));
        QCOMPARE(withSearch->specs().first().description,
                 QString("Search the web (Brave). Returns titles, URLs and snippets of the top results."));
        QVERIFY(!tools({"Brave", "brave", "u"}, "  ")->webSearchEnabled());

        AgentTools noDir("", {}, "", http, home);
        QCOMPARE(noDir.specs().size(), 1);
        QVERIFY(AgentTools::needsApproval("write_file") && AgentTools::needsApproval("run_command"));
        QVERIFY(!AgentTools::needsApproval("read_file"));
    }

    void argumentErrors() {
        auto t = tools();
        QVERIFY(t->execute("read_file", "{nope").startsWith("Error: tool arguments are not valid JSON: "));
        QCOMPARE(t->execute("bogus", "{}"), QString("Error: unknown tool 'bogus'"));
        QCOMPARE(t->execute("write_file", "{\"content\":\"x\"}"), QString("Error: path is empty"));
    }

    void lenientArguments() {
        auto t = tools();
        QVERIFY(t->execute("write_file", "{'path': 'a.txt', content: \"hi\", /* c */ }").contains("a.txt (2 bytes)"));
        QCOMPARE(t->execute("read_file", "{'path':'a.txt',} // done"), QString("hi"));
        QCOMPARE(t->execute("read_file", "{path:'a.txt'}"), QString("hi"));
        QCOMPARE(t->execute("write_file", "'just a string'"), QString("Error: path is empty"));   // non-object: empty args
        QVERIFY(t->execute("read_file", "{'path': 'a.txt'} trailing").startsWith("Error: tool arguments are not valid JSON: "));
    }

    void nbspIsNotBlank() {
        auto t = tools();
        const QString out = t->execute("write_file", json({{"path", QString::fromUtf8("\xC2\xA0")}, {"content", "x"}}));
        QVERIFY(!out.startsWith("Error: path is empty"));
    }

    void writeReadList() {
        auto t = tools();
        QCOMPARE(t->execute("write_file", json({{"path", "d/f.txt"}, {"content", "h\xC3\xA9llo"}})),
                 QString("Created d/f.txt (6 bytes)"));
        QCOMPARE(t->execute("write_file", json({{"path", "d/f.txt"}, {"content", "x"}})),
                 QString("Overwrote d/f.txt (1 bytes)"));
        QCOMPARE(t->execute("read_file", json({{"path", "d/f.txt"}})), QString("x"));
        QCOMPARE(t->execute("list_directory", json({{"path", "d"}})), QString("f.txt  (1 bytes)"));
        QVERIFY(t->execute("list_directory", "{}").contains("[dir] d"));
        QCOMPARE(t->execute("read_file", json({{"path", "d"}})), QString("Error: not a file: d"));
        QCOMPARE(t->execute("list_directory", json({{"path", "d/f.txt"}})), QString("Error: not a directory: d/f.txt"));
        QCOMPARE(t->execute("write_file", json({{"path", "d"}, {"content", "x"}})), QString("Error: d is a directory"));
    }

    void sandboxEscapesReturnErrors() {
        auto t = tools();
        QVERIFY(t->execute("read_file", json({{"path", "../home/.ssh/x"}})).startsWith("Error: ../home/.ssh/x is outside"));
        QVERIFY(t->execute("write_file", json({{"path", "/etc/evil"}, {"content", "x"}})).contains("outside the working folder"));
        AgentTools inHome(home, {}, "", http, home);
        QVERIFY(inHome.execute("read_file", json({{"path", ".ssh/id_rsa"}})).contains("protected folder"));
    }

    void readLimits() {
        QFile f(work + "/big.txt");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(70000, 'a'));
        f.close();
        auto out = tools()->execute("read_file", json({{"path", "big.txt"}}));
        QCOMPARE(out, QString(60000, 'a') + "\n\n[TRUNCATED: file has 70000 characters; only the first 60000 are shown]");
        QFile b(work + "/bin.dat");
        QVERIFY(b.open(QIODevice::WriteOnly));
        b.write(QByteArray("ab\0cd", 5));
        b.close();
        QCOMPARE(tools()->execute("read_file", json({{"path", "bin.dat"}})), QString("Error: bin.dat looks like a binary file"));
    }

    void listLimit() {
        QDir().mkpath(work + "/many");
        for (int i = 0; i < 503; ++i) {
            QFile f(work + QString("/many/f%1.txt").arg(i, 4, 10, QChar('0')));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        auto lines = tools()->execute("list_directory", json({{"path", "many"}})).split('\n');
        QCOMPARE(lines.size(), 501);
        QCOMPARE(lines[0], QString("f0000.txt  (0 bytes)"));
        QCOMPARE(lines[500], QString("\u2026 (more entries not shown)"));
        QDir().mkpath(work + "/emptydir");
        QCOMPARE(tools()->execute("list_directory", json({{"path", "emptydir"}})), QString("(empty directory)"));
    }

#ifndef Q_OS_WIN
    void runCommand() {
        auto t = tools();
        QCOMPARE(t->execute("run_command", json({{"command", "echo hi"}})), QString("hi\n\n[exit code 0]"));
        QCOMPARE(t->execute("run_command", json({{"command", "true"}})), QString("(no output)\n[exit code 0]"));
        QVERIFY(t->execute("run_command", json({{"command", "exit 7"}})).endsWith("[exit code 7]"));
        QCOMPARE(t->execute("run_command", json({{"command", " "}})), QString("Error: command is empty"));
        t->setCommandTimeoutMs(300);
        QCOMPARE(t->execute("run_command", json({{"command", "echo a; sleep 20"}})),
                 QString("a\n\n[timed out after 0 seconds; process killed]"));
        auto big = tools();
        QVERIFY(big->execute("run_command", json({{"command", "head -c 30000 /dev/zero | tr '\\0' 'b'"}}))
                    .contains("[truncated, 30000 characters total]"));
    }
#endif

#ifdef Q_OS_WIN
    void runCommandWin() {
        auto t = tools();
        QCOMPARE(t->execute("run_command", json({{"command", "echo hi"}})), QString("hi\r\n\n[exit code 0]"));
        QVERIFY(t->execute("run_command", json({{"command", "exit 7"}})).endsWith("[exit code 7]"));
        QCOMPARE(t->execute("run_command", json({{"command", " "}})), QString("Error: command is empty"));
        t->setCommandTimeoutMs(700);
        const QString out = t->execute("run_command", json({{"command", "echo a & ping -n 30 127.0.0.1 > nul"}}));
        QVERIFY2(out.startsWith("a"), qPrintable(out));
        QVERIFY2(out.endsWith("[timed out after 0 seconds; process killed]"), qPrintable(out));
    }
#endif

    void webFetchHtml() {
        QFile f(QFINDTESTDATA("data/agent/page.html"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        http->response = {};
        http->response.status = 200;
        http->response.body = f.readAll();
        http->response.headers = {{"content-type", "text/html; charset=utf-8"}};
        auto out = tools()->execute("web_fetch", json({{"url", " https://example.com/x "}}));
        QCOMPARE(out, QString("Hello & welcome\n\nFirst para\nline two AB\n\n- one\n\n- two"));
        QCOMPARE(http->last.url.toString(), QString("https://example.com/x"));
        QCOMPARE(http->last.timeoutMs, 30000);
        QVERIFY(http->last.followRedirects);
        QCOMPARE(http->last.maxBodyBytes, qint64(3 * 1024 * 1024));
    }

    void webFetchErrorsAndLimit() {
        auto t = tools();
        http->calls = 0;
        QCOMPARE(t->execute("web_fetch", json({{"url", "file:///etc/passwd"}})),
                 QString("Error: only http and https URLs can be fetched"));
        QCOMPARE(http->calls, 0);
        http->response = {};
        http->response.status = 404;
        QCOMPARE(t->execute("web_fetch", json({{"url", "http://a/b"}})), QString("Error: HTTP 404 fetching http://a/b"));
        http->response.status = 200;
        http->response.headers = {{"Content-Type", "image/png"}};
        QCOMPARE(t->execute("web_fetch", json({{"url", "http://a/b"}})),
                 QString("Error: http://a/b is not a text page (image/png)"));
        http->response.headers = {{"Content-Type", "text/plain"}};
        http->response.body = QByteArray(40000, 'z');
        QCOMPARE(t->execute("web_fetch", json({{"url", "http://a/b"}})),
                 QString(30000, 'z') + "\n\u2026[truncated, 40000 characters total]");
        http->response = {};
        http->response.error = "boom";
        QCOMPARE(t->execute("web_fetch", json({{"url", "http://a/b"}})), QString("Error: boom"));
    }

    void braveSearch() {
        http->response = {};
        http->response.status = 200;
        http->response.body =
            R"({"web":{"results":[{"title":"A <b>x</b>","url":"http://a","description":"d &amp; e"},{"title":"B","url":"http://b","description":"f"}]}})";
        auto t = tools({"Brave", "brave", "https://api.example/search"}, "KEY");
        QCOMPARE(t->execute("web_search", json({{"query", "c++ qt"}})), QString("A x\nhttp://a\nd & e\n\nB\nhttp://b\nf"));
        QCOMPARE(http->last.url.toString(), QString("https://api.example/search?q=c+++qt&count=5").replace("+++", "%2B%2B+"));
        QCOMPARE(http->last.method, QString("GET"));
        bool token = false;
        for (auto &h : http->last.headers) token |= (h.first == "X-Subscription-Token" && h.second == "KEY");
        QVERIFY(token);
        http->response.body = R"({"web":{"results":[]}})";
        QCOMPARE(t->execute("web_search", json({{"query", "q"}})), QString("No results."));
        http->response.status = 500;
        http->response.body = "oops";
        QCOMPARE(t->execute("web_search", json({{"query", "q"}})), QString("Error: Brave returned HTTP 500: oops"));
        QCOMPARE(t->execute("web_search", json({{"query", " "}})), QString("Error: query is empty"));
    }

    void tavilySearch() {
        http->response = {};
        http->response.status = 200;
        http->response.body = R"({"results":[{"title":"T","url":"http://t","content":"body"}]})";
        auto t = tools({"Tavily", "tavily", "https://api.tavily.example/search"}, "TK");
        QCOMPARE(t->execute("web_search", json({{"query", "hello"}})), QString("T\nhttp://t\nbody"));
        QCOMPARE(http->last.method, QString("POST"));
        auto body = QJsonDocument::fromJson(http->last.body).object();
        QCOMPARE(body.value("query").toString(), QString("hello"));
        QCOMPARE(body.value("max_results").toInt(), 5);
        bool auth = false;
        for (auto &h : http->last.headers) auth |= (h.first == "Authorization" && h.second == "Bearer TK");
        QVERIFY(auth);
        auto bad = tools({"X", "other", "u"}, "k");
        QCOMPARE(bad->execute("web_search", json({{"query", "q"}})), QString("Error: unsupported search provider type 'other'"));
        QCOMPARE(tools()->execute("web_search", json({{"query", "q"}})),
                 QString("Error: web search is not configured (AI Settings > Web Search)."));
    }

    void describeArguments() {
        QCOMPARE(AgentTools::describeArguments("read_file", R"({"path":"a.txt"})"), QString("a.txt"));
        QCOMPARE(AgentTools::describeArguments("write_file", R"({"path":"a","content":"hi"})"), QString("a\n\nhi"));
        QCOMPARE(AgentTools::describeArguments("x", R"({"a":1,"b":"two"})"), QString("{\n  \"a\": 1,\n  \"b\": \"two\"\n}"));
        QCOMPARE(AgentTools::describeArguments("x", "garbage"), QString("garbage"));
        auto longContent = AgentTools::describeArguments("write_file", json({{"path", "p"}, {"content", QString(5000, 'c')}}));
        QCOMPARE(longContent, QString("p\n\n") + QString(4000, 'c') + "\n\u2026");
    }
};

QTEST_MAIN(AgentToolsTest)
#include "test_agenttools.moc"
