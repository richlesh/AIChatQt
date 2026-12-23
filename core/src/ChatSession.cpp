// (c) 2026 Glowing Cat Software
// STUB: replaced by the Stage 3 implementation. Echoes the prompt back as the answer.
#include "aichat/ChatSession.h"

#include <QFileInfo>

namespace aichat {

struct ChatSession::Impl {
    Config config;
    std::shared_ptr<Preferences> prefs;
    std::shared_ptr<LLMClient> client;
    QList<ChatEntry> entries;
    QString workDirOverride;
};

ChatSession::ChatSession(Config config, std::shared_ptr<Preferences> prefs, QObject *parent)
    : QObject(parent), d(std::make_unique<Impl>()) {
    d->config = std::move(config);
    d->prefs = prefs ? std::move(prefs) : std::make_shared<Preferences>();
}

ChatSession::~ChatSession() = default;

const QList<ChatEntry> &ChatSession::entries() const { return d->entries; }
bool ChatSession::isBusy() const { return false; }
bool ChatSession::isIndexing() const { return false; }

bool ChatSession::submit(const QString &prompt, DocumentEditor *) {
    const QString t = prompt.trimmed();
    if (t.isEmpty()) return false;
    ChatEntry u; u.role = "user"; u.markdown = t;
    ChatEntry a; a.role = "assistant"; a.markdown = "(stub) " + t;
    d->entries << u << a;
    emit entriesChanged(true);
    return true;
}

void ChatSession::cancel() {}
void ChatSession::clear() { d->entries.clear(); emit entriesChanged(false); }
void ChatSession::acceptChanges(int) {}
void ChatSession::rejectChanges(int) {}
void ChatSession::toolDecision(int, ToolDecision) {}

QString ChatSession::copyText(int index) const {
    if (index < 0 || index >= d->entries.size()) return {};
    const auto &e = d->entries[index];
    return e.copyContent.isNull() ? e.markdown : e.copyContent;
}

void ChatSession::setLlmClient(std::shared_ptr<LLMClient> client) { d->client = std::move(client); }
void ChatSession::refreshPreferences() { d->client.reset(); }
std::shared_ptr<Preferences> ChatSession::preferences() const { return d->prefs; }

QString ChatSession::workingDir() const {
    if (!d->workDirOverride.isEmpty()) return d->workDirOverride;
    if (d->config.editor && !d->config.editor->filePath().isEmpty())
        return QFileInfo(d->config.editor->filePath()).absolutePath();
    return {};
}

void ChatSession::setWorkingDirOverride(const QString &dir) { d->workDirOverride = dir; emit statusChanged(); }
QString ChatSession::statusText() const { return {}; }
QString ChatSession::folderText() const { return {}; }

}  // namespace aichat
