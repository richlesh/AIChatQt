// (c) 2026 Glowing Cat Software
#include "aichat/AgentTools.h"

#include "AgentToolsUtil.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace aichat {

using namespace detail;

namespace {

const QString WEB_SEARCH = QStringLiteral("web_search");
const QString WEB_FETCH = QStringLiteral("web_fetch");
const QString LIST_DIRECTORY = QStringLiteral("list_directory");
const QString READ_FILE = QStringLiteral("read_file");
const QString WRITE_FILE = QStringLiteral("write_file");
const QString RUN_COMMAND = QStringLiteral("run_command");

struct Prop { QString name, type, description; };

QJsonObject schema(const QList<Prop> &props, const QStringList &required = {}) {
    QJsonObject properties;
    for (const Prop &p : props)
        properties[p.name] = QJsonObject{{"type", p.type}, {"description", p.description}};
    QJsonArray req;
    for (const QString &r : required) req.append(r);
    return QJsonObject{{"type", "object"}, {"properties", properties}, {"required", req}};
}

}  // namespace

AgentTools::AgentTools(const QString &workingDir, const SearchProvider &provider,
                       const QString &searchApiKey, std::shared_ptr<HttpClient> http, const QString &home)
    : m_workingDir(workingDir), m_provider(provider), m_apiKey(searchApiKey), m_http(std::move(http)),
      m_sandbox(workingDir, home) {}

bool AgentTools::webSearchEnabled() const {
    return !m_provider.name.isEmpty() && !isBlank(m_apiKey);
}

QList<ToolSpec> AgentTools::specs() const {
    QList<ToolSpec> specs;
    if (webSearchEnabled()) {
        specs.append({WEB_SEARCH,
                      "Search the web (" + m_provider.name + "). Returns titles, URLs and snippets of the top results.",
                      schema({{"query", "string", "The search query"}}, {"query"}), false});
    }
    specs.append({WEB_FETCH, "Fetch a web page (http or https URL) and return its text content.",
                  schema({{"url", "string", "The URL to fetch"}}, {"url"}), false});
    if (!m_workingDir.isEmpty()) {
        specs.append({LIST_DIRECTORY, "List the files and folders in a directory inside the working folder.",
                      schema({{"path", "string",
                               "Directory path relative to the working folder; empty for the working folder itself"}}),
                      false});
        specs.append({READ_FILE, "Read a text file inside the working folder.",
                      schema({{"path", "string", "File path relative to the working folder"}}, {"path"}), false});
        specs.append({WRITE_FILE,
                      "Create or overwrite a text file inside the working folder with the given content. "
                      "The user must approve each write.",
                      schema({{"path", "string", "File path relative to the working folder"},
                              {"content", "string", "The complete new file content"}},
                             {"path", "content"}),
                      true});
        specs.append({RUN_COMMAND,
                      "Run a shell command in the working folder and return its output and exit code. "
                      "The user must approve each command. Times out after "
                          + QString::number(kCommandTimeoutSeconds) + " seconds.",
                      schema({{"command", "string", "The shell command to run"}}, {"command"}), true});
    }
    return specs;
}

bool AgentTools::needsApproval(const QString &toolName) {
    return toolName == WRITE_FILE || toolName == RUN_COMMAND;
}

QString AgentTools::execute(const QString &name, const QString &argumentsJson, CancelToken cancel) {
    QJsonObject args;
    {
        const QString src = isBlank(argumentsJson) ? QStringLiteral("{}") : argumentsJson;
        // Strict first; Gson's lenient reader accepts more (single quotes, trailing commas, comments...).
        QJsonParseError pe;
        const QJsonDocument doc = QJsonDocument::fromJson(src.toUtf8(), &pe);
        if (pe.error == QJsonParseError::NoError) {
            if (doc.isObject()) args = doc.object();
        } else {
            QJsonValue v;
            QString err;
            if (!parseLenientJson(src, &v, &err)) return "Error: tool arguments are not valid JSON: " + err;
            if (v.isObject()) args = v.toObject();
        }
    }
    if (name == WEB_SEARCH) return webSearch(jsonStr(args, "query"), cancel);
    if (name == WEB_FETCH) return webFetch(jsonStr(args, "url"), cancel);
    if (name == LIST_DIRECTORY) return listDirectory(jsonStr(args, "path"));
    if (name == READ_FILE) return readFile(jsonStr(args, "path"));
    if (name == WRITE_FILE) return writeFile(jsonStr(args, "path"), jsonStr(args, "content"));
    if (name == RUN_COMMAND) return runCommand(jsonStr(args, "command"), cancel);
    return "Error: unknown tool '" + name + "'";
}

QString AgentTools::describeArguments(const QString &name, const QString &argumentsJson) {
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(argumentsJson.toUtf8(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) return argumentsJson;
    const QJsonObject args = doc.object();
    if (name == WRITE_FILE) {
        const QString content = jsonStr(args, "content");
        return jsonStr(args, "path") + "\n\n"
               + (content.size() > 4000 ? content.left(4000) + QStringLiteral("\n\u2026") : content);
    }
    if (args.size() == 1) {
        const QString key = args.keys().first();
        const QJsonValue v = args.value(key);
        if (v.isObject() || v.isArray()) return compactJson(v);
        return v.isNull() ? QStringLiteral("null") : jsonStr(args, key);
    }
    // Pretty-print with two-space indentation like Gson.
    const QString pretty = QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Indented));
    QStringList lines = pretty.split('\n');
    for (QString &l : lines) {
        qsizetype n = 0;
        while (n < l.size() && l[n] == ' ') ++n;
        l = QString(n / 2, ' ') + l.mid(n);
    }
    return javaTrim(lines.join('\n'));
}

// ---- Files -------------------------------------------------------------------------

QString AgentTools::listDirectory(const QString &path) {
    const auto r = m_sandbox.resolve(isBlank(path) ? QStringLiteral(".") : path);
    if (!r.ok) return "Error: " + r.error;
    if (!QFileInfo(r.path).isDir()) return "Error: not a directory: " + path;
    QFileInfoList entries = QDir(r.path).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::NoSort);
    std::sort(entries.begin(), entries.end(),
              [](const QFileInfo &a, const QFileInfo &b) { return a.fileName() < b.fileName(); });
    QString sb;
    int count = 0;
    for (const QFileInfo &fi : entries) {
        if (++count > kMaxListEntries) {
            sb += QStringLiteral("\u2026 (more entries not shown)\n");
            break;
        }
        const bool isDir = fi.isDir();
        sb += (isDir ? "[dir] " : "") + fi.fileName();
        if (!isDir) sb += "  (" + QString::number(fi.size()) + " bytes)";
        sb += '\n';
    }
    return sb.isEmpty() ? QStringLiteral("(empty directory)") : javaTrim(sb);
}

QString AgentTools::readFile(const QString &path) {
    const auto r = m_sandbox.resolve(path);
    if (!r.ok) return "Error: " + r.error;
    if (!QFileInfo(r.path).isFile()) return "Error: not a file: " + path;
    QFile f(r.path);
    if (!f.open(QIODevice::ReadOnly)) return "Error: " + f.errorString();
    const QByteArray data = f.readAll();
    const qsizetype n = qMin<qsizetype>(data.size(), 8000);
    for (qsizetype i = 0; i < n; ++i)
        if (data[i] == 0) return "Error: " + path + " looks like a binary file";
    const QString text = QString::fromUtf8(data);
    if (text.size() > kMaxReadChars) {
        return text.left(kMaxReadChars) + "\n\n[TRUNCATED: file has " + QString::number(text.size())
               + " characters; only the first " + QString::number(kMaxReadChars) + " are shown]";
    }
    return text;
}

QString AgentTools::writeFile(const QString &path, const QString &content) {
    if (isBlank(path)) return "Error: path is empty";
    const auto r = m_sandbox.resolve(path);
    if (!r.ok) return "Error: " + r.error;
    const QFileInfo fi(r.path);
    if (fi.isDir()) return "Error: " + path + " is a directory";
    if (!QDir().mkpath(fi.absolutePath())) return "Error: cannot create folder " + fi.absolutePath();
    const bool existed = fi.exists();
    QFile f(r.path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return "Error: " + f.errorString();
    const QByteArray bytes = content.toUtf8();
    if (f.write(bytes) != bytes.size()) return "Error: " + f.errorString();
    f.close();
    return QString(existed ? "Overwrote " : "Created ") + QDir(m_sandbox.root()).relativeFilePath(r.path) + " ("
           + QString::number(bytes.size()) + " bytes)";
}

// ---- Commands ----------------------------------------------------------------------

QString AgentTools::runCommand(const QString &command, CancelToken cancel) {
    if (m_workingDir.isEmpty()) return "Error: no working folder is set";
    if (isBlank(command)) return "Error: command is empty";
    const auto res = ProcessRunner::run(command, m_workingDir, m_commandTimeoutMs, cancel);
    if (!res.error.isEmpty()) return "Error: " + res.error;
    if (res.cancelled) return "Error: cancelled";
    if (res.timedOut)
        return res.output + "\n[timed out after " + QString::number(m_commandTimeoutMs / 1000)
               + " seconds; process killed]";
    return (isBlank(res.output) ? QStringLiteral("(no output)") : res.output) + "\n[exit code "
           + QString::number(res.exitCode) + "]";
}

}  // namespace aichat
