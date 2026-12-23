// (c) 2026 Glowing Cat Software
#include "aichat/PathSandbox.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace aichat {

namespace {

#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity kCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kCase = Qt::CaseSensitive;
#endif

bool existsNoFollow(const QString &p) {
    QFileInfo fi(p);
    return fi.exists() || fi.isSymLink();
}

/// Resolves symlinks on the deepest part of the path that exists, then appends the rest.
/// Returns false if the existing part cannot be resolved (for example a dangling symlink).
bool realPath(const QString &cleanAbs, QString *out) {
    QString existing = cleanAbs;
    QStringList rest;
    while (!existing.isEmpty() && !existsNoFollow(existing)) {
        const QString name = QFileInfo(existing).fileName();
        const QString parent = QFileInfo(existing).path();
        if (name.isEmpty() || parent == existing) break;
        rest.prepend(name);
        existing = parent;
    }
    QString real = QFileInfo(existing).canonicalFilePath();
    if (real.isEmpty()) return false;
    if (!rest.isEmpty()) {
        if (!real.endsWith('/')) real += '/';
        real = QDir::cleanPath(real + rest.join('/'));
    }
    *out = real;
    return true;
}

}  // namespace

bool PathSandbox::isInside(const QString &path, const QString &dir) {
    if (path.compare(dir, kCase) == 0) return true;
    QString prefix = dir;
    if (!prefix.endsWith('/')) prefix += '/';
    return path.startsWith(prefix, kCase);
}

PathSandbox::PathSandbox(const QString &workingDir, const QString &home)
    : m_workingDir(workingDir) {
    if (!workingDir.isEmpty()) m_root = QFileInfo(workingDir).canonicalFilePath();
    const QString h = home.isEmpty() ? QDir::homePath() : home;
    const char *rels[] = {".config/glowingcat", ".ssh", ".aws", ".gnupg", "Library/Keychains"};
    for (const char *rel : rels) {
        const QString p = QDir::cleanPath(QDir(h).absoluteFilePath(QString::fromLatin1(rel)));
        QString real;
        m_blocked << (realPath(p, &real) ? real : p);
    }
}

PathSandbox::Result PathSandbox::resolve(const QString &path) const {
    Result r;
    if (m_workingDir.isEmpty()) {
        r.error = "no working folder is set (use Set Directory in the AI Chat)";
        return r;
    }
    if (m_root.isEmpty()) {
        r.error = "working folder does not exist: " + m_workingDir;
        return r;
    }
#ifdef Q_OS_WIN
    // Refuse alternate data streams and drive-relative forms ("C:foo", "foo:stream").
    const int colon = path.indexOf(':');
    if (colon >= 0 && !(colon == 1 && path.size() > 2 && (path[2] == '/' || path[2] == '\\'))) {
        r.error = path + " is outside the working folder " + m_root;
        return r;
    }
#endif
    const QString native = QDir::fromNativeSeparators(path);
    const QString target = QDir::cleanPath(QDir::isAbsolutePath(native) ? native : m_root + '/' + native);

    QString real;
    if (!realPath(target, &real)) {
        r.error = "cannot resolve " + path;
        return r;
    }
    if (!isInside(real, m_root)) {
        r.error = path + " is outside the working folder " + m_root;
        return r;
    }
    for (const QString &blocked : m_blocked) {
        if (isInside(real, blocked)) {
            r.error = path + " is in a protected folder";
            return r;
        }
    }
    r.ok = true;
    r.path = real;
    return r;
}

}  // namespace aichat
