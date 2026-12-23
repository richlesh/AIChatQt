// aichat-cli: headless chat and tool harness for aichat-core.
//   aichat-cli [options] "prompt"        (or prompt on stdin)
//   --vendor V --model M --key K --endpoint URL   override saved settings (otherwise ai-settings.json)
//   --dir DIR        working folder for file tools and commands (default: none)
//   --search NAME    web search provider name (Brave Search / Tavily); key from settings or --search-key
//   --yes            approve write_file and run_command without asking
//   --no-tools       plain chat only
#include "aichat/AgentRunner.h"
#include "aichat/LLMClientFactory.h"
#include "aichat/VendorRegistry.h"

#include <QCoreApplication>
#include <QTextStream>
#include <cstdio>

using namespace aichat;

namespace {
class CliObserver : public AgentObserver {
public:
    explicit CliObserver(bool yes) : m_yes(yes) {}
    ToolDecision onToolRequested(const ToolRequest &r) override {
        QTextStream err(stderr);
        err << "[tool] " << r.call.name << ": " << r.description << "\n" << Qt::flush;
        if (!r.awaitingApproval) return ToolDecision::Allow;
        if (m_yes) return ToolDecision::Allow;
        err << "  Allow? [y/N/a=always] " << Qt::flush;
        QTextStream in(stdin);
        const QString a = in.readLine().trimmed().toLower();
        if (a == "a") return ToolDecision::Always;
        return a == "y" ? ToolDecision::Allow : ToolDecision::Deny;
    }
    void onAssistantText(const QString &t) override { QTextStream(stderr) << "[assistant] " << t << "\n"; }
    void onToolResult(const ToolCall &c, const QString &res, bool denied) override {
        QTextStream(stderr) << "[result" << (denied ? " DENIED" : "") << "] " << c.name << ": "
                            << res.left(500) << (res.size() > 500 ? "..." : "") << "\n";
    }
    void onNotice(const QString &t) override { QTextStream(stderr) << "[notice] " << t << "\n"; }
private:
    bool m_yes;
};
}  // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Preferences prefs = Preferences::load();
    QString dir, search, searchKey, prompt;
    bool yes = false, noTools = false;
    const QStringList a = app.arguments().mid(1);
    for (int i = 0; i < a.size(); ++i) {
        auto next = [&]() { return i + 1 < a.size() ? a.at(++i) : QString(); };
        if (a[i] == "--vendor") prefs.llmVendor = next();
        else if (a[i] == "--model") prefs.llmModel = next();
        else if (a[i] == "--key") prefs.llmApiKey = next();
        else if (a[i] == "--endpoint") prefs.llmEndpoint = next();
        else if (a[i] == "--dir") dir = next();
        else if (a[i] == "--search") search = next();
        else if (a[i] == "--search-key") searchKey = next();
        else if (a[i] == "--yes") yes = true;
        else if (a[i] == "--no-tools") noTools = true;
        else prompt += (prompt.isEmpty() ? "" : " ") + a[i];
    }
    if (prompt.isEmpty()) prompt = QTextStream(stdin).readAll().trimmed();
    if (prompt.isEmpty()) { QTextStream(stderr) << "usage: aichat-cli [options] \"prompt\"\n"; return 64; }

    try {
        auto client = LLMClientFactory::create(prefs);
        SearchProvider sp;
        if (search.isEmpty()) search = prefs.webSearchProvider;
        if (const auto info = VendorRegistry::searchProvider(search)) sp = {info->name, info->type, info->endpoint};
        if (searchKey.isEmpty()) searchKey = prefs.webSearchApiKey(search);
        auto tools = std::make_shared<AgentTools>(dir, sp, searchKey, makeDefaultHttpClient());
        const QString system = "You are a helpful assistant." + (noTools ? QString() : AgentRunner::agentNote(dir));
        CliObserver obs(yes);
        const QList<ChatMessage> history{{"user", prompt}};
        QString text;
        if (noTools || !client->supportsTools()) {
            text = client->chat(history, system);
        } else {
            AgentRunner runner(client, tools, system);
            text = runner.run(history, obs).text;
        }
        QTextStream(stdout) << text << "\n";
        return 0;
    } catch (const std::exception &e) {
        QTextStream(stderr) << "Error: " << e.what() << "\n";
        return 1;
    }
}
