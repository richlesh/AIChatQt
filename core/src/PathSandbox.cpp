// (c) 2026 Glowing Cat Software
#include "aichat/PathSandbox.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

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

/// Canonical path of an existing file or folder. On Windows this asks the OS for the final path,
/// which also resolves junctions and other reparse points that QFileInfo::canonicalFilePath leaves alone.
QString canonicalExisting(const QString &p) {
#ifdef Q_OS_WIN
    const std::wstring w = QDir::toNativeSeparators(p).toStdWString();
    HANDLE h = CreateFileW(w.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        std::wstring buf(1024, L'\0');
        DWORD n = GetFinalPathNameByHandleW(h, buf.data(), DWORD(buf.size()), VOLUME_NAME_DOS);
        if (n >= buf.size()) {
            buf.assign(n + 1, L'\0');
            n = GetFinalPathNameByHandleW(h, buf.data(), DWORD(buf.size()), VOLUME_NAME_DOS);
        }
        CloseHandle(h);
        if (n > 0 && n < buf.size()) {
            QString r = QString::fromWCharArray(buf.c_str(), int(n));
            if (r.startsWith(QStringLiteral("\\\\?\\UNC\\"))) r = QStringLiteral("\\\\") + r.mid(8);
            else if (r.startsWith(QStringLiteral("\\\\?\\"))) r = r.mid(4);
            return QDir::cleanPath(QDir::fromNativeSeparators(r));
        }
    }
#endif
    return QFileInfo(p).canonicalFilePath();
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
    QString real = canonicalExisting(existing);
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
    if (!workingDir.isEmpty()) m_root = canonicalExisting(workingDir);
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
#ifdef Q_OS_WIN
    // Refuse the Win32 device/extended-length namespaces ("\\\\?\\...", "\\\\.\\...").
    // (QDir::fromNativeSeparators strips a leading "\\\\?\\", so test the raw text.)
    QString raw = path;
    raw.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (raw.startsWith(QStringLiteral("//?/")) || raw.startsWith(QStringLiteral("//./"))) {
        r.error = path + " is outside the working folder " + m_root;
        return r;
    }
#endif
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
