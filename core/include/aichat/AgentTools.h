#pragma once
// (c) 2026 Glowing Cat Software
#include "aichat/HttpClient.h"
#include "aichat/PathSandbox.h"
#include "aichat/ProcessRunner.h"
#include "aichat/ToolSpec.h"

#include <QList>
#include <QString>
#include <memory>

namespace aichat {

/// A web search provider (Java: VendorRegistry.SearchProviderInfo). type is "brave" or "tavily".
struct SearchProvider {
    QString name;
    QString type;
    QString endpoint;
};

/// Tools the AI can call in agent mode. Port of AgentTools.java.
/// execute() never throws: errors come back as "Error: ..." text for the model.
class AgentTools {
public:
    static constexpr int kMaxReadChars = 60000;
    static constexpr int kMaxFetchChars = 30000;
    static constexpr int kMaxFetchBytes = 3 * 1024 * 1024;
    static constexpr int kMaxListEntries = 500;
    static constexpr int kCommandTimeoutSeconds = 120;

    /// workingDir empty disables file tools and commands; provider.name empty or blank apiKey
    /// disables web search. `home` is injectable for tests (protected folders live below it).
    AgentTools(const QString &workingDir, const SearchProvider &provider, const QString &searchApiKey,
               std::shared_ptr<HttpClient> http, const QString &home = QString());

    bool webSearchEnabled() const;
    QString workingDir() const { return m_workingDir; }
    const PathSandbox &sandbox() const { return m_sandbox; }

    QList<ToolSpec> specs() const;
    static bool needsApproval(const QString &toolName);

    QString execute(const QString &name, const QString &argumentsJson, CancelToken cancel = nullptr);

    /// Short summary of a call's arguments for the tool card.
    static QString describeArguments(const QString &name, const QString &argumentsJson);

    /// Rough HTML to text conversion (exposed for tests).
    static QString htmlToText(const QString &html);

    void setCommandTimeoutMs(int ms) { m_commandTimeoutMs = ms; }

private:
    QString webSearch(const QString &query, CancelToken cancel);
    QString webFetch(const QString &url, CancelToken cancel);
    QString listDirectory(const QString &path);
    QString readFile(const QString &path);
    QString writeFile(const QString &path, const QString &content);
    QString runCommand(const QString &command, CancelToken cancel);

    QString m_workingDir;
    SearchProvider m_provider;
    QString m_apiKey;
    std::shared_ptr<HttpClient> m_http;
    PathSandbox m_sandbox;
    int m_commandTimeoutMs = ProcessRunner::kDefaultTimeoutMs;
};

}  // namespace aichat
