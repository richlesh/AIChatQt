#pragma once
// (c) 2026 Glowing Cat Software
#include <QString>
#include <QStringList>

namespace aichat {

/// Working-folder sandbox for the agent's file tools (port of AgentTools.resolveInside).
/// Paths that resolve outside the folder (through "..", absolute paths or symlinks) are refused,
/// and ~/.config/glowingcat, ~/.ssh, ~/.aws, ~/.gnupg and ~/Library/Keychains are always refused.
class PathSandbox {
public:
    struct Result {
        bool ok = false;
        QString path;    // canonical absolute path when ok
        QString error;   // user-visible message (same text as the Java IOException) when !ok
    };

    /// `workingDir` may be empty (every resolve fails). `home` defaults to the user's home.
    explicit PathSandbox(const QString &workingDir, const QString &home = QString());

    Result resolve(const QString &path) const;

    /// Canonical working folder ("" if unset or missing).
    QString root() const { return m_root; }
    QString workingDir() const { return m_workingDir; }
    /// Canonical forms of the always-refused folders.
    QStringList blockedFolders() const { return m_blocked; }

    /// True if `path` equals `dir` or lies below it (case-insensitive on Windows).
    static bool isInside(const QString &path, const QString &dir);

private:
    QString m_workingDir;
    QString m_root;
    QStringList m_blocked;
};

}  // namespace aichat
