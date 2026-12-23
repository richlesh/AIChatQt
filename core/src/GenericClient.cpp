// (c) 2026 Glowing Cat Software
#include "aichat/GenericClient.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

static void initGenericClientResources() { Q_INIT_RESOURCE(generic); }

namespace aichat {

GenericClient::GenericClient(QString apiKey, QString model, std::shared_ptr<HttpClient> http)
    : m_apiKey(std::move(apiKey)), m_model(std::move(model)), m_http(std::move(http)) {}

QString GenericClient::chat(const QList<ChatMessage> &messages, const QString &systemPrompt) {
    if (!m_config) m_config = std::make_shared<GenericVendorConfig>(m_http);
    else m_config->load();  // reload in case the user edited the config
    if (!m_config->isValid()) throw LLMError("Generic vendor not configured. Use Configure... in Preferences.");

    // Single-shot mode sends only the latest user prompt.
    QString lastPrompt;
    for (int i = messages.size() - 1; i >= 0; i--) {
        if (messages[i].role == "user") { lastPrompt = messages[i].content; break; }
    }

    const QString content = m_config->callPrompt(m_apiKey, m_model, lastPrompt, messages, systemPrompt, m_cancel);
    bool blank = true;
    for (QChar c : content) if (!c.isSpace()) { blank = false; break; }
    if (content.isNull() || blank) throw LLMError("Empty response from Generic vendor");
    return content;
}

QStringList GenericClient::listModels() {
    if (!m_config) m_config = std::make_shared<GenericVendorConfig>(m_http);
    else m_config->load();
    return m_config->fetchModels(m_apiKey);
}

bool copyGenericConfigExamples(const QString &homeDir) {
    initGenericClientResources();
    try {
        const QDir desktop(QDir(homeDir).filePath("Desktop"));
        if (!desktop.exists()) return false;
        const QString destDir = desktop.filePath("AI Config Examples");
        if (QFileInfo::exists(destDir)) return false;  // already installed

        QFile index(QStringLiteral(":/config/config-index.txt"));
        if (!index.open(QIODevice::ReadOnly)) return false;
        QStringList names;
        for (const QString &line : QString::fromUtf8(index.readAll()).split('\n')) {
            const QString t = line.trimmed();
            if (!t.isEmpty()) names << t;
        }
        if (names.isEmpty()) return false;

        if (!QDir().mkpath(destDir)) return false;
        bool any = false;
        for (const QString &name : names) {
            QFile src(":/config/" + name);
            if (!src.open(QIODevice::ReadOnly)) continue;
            QFile dst(QDir(destDir).filePath(name));
            if (!dst.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return any;  // Files.copy fails if it exists
            dst.write(src.readAll());
            any = true;
        }
        return any;
    } catch (...) {
        return false;
    }
}

}  // namespace aichat
