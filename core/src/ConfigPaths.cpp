// (c) 2026 Glowing Cat Software
#include "aichat/ConfigPaths.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <accctrl.h>
#  include <aclapi.h>
#  ifdef _MSC_VER
#    pragma comment(lib, "advapi32.lib")
#  endif
#else
#  include <fcntl.h>
#  include <unistd.h>
#endif

namespace aichat {

namespace {

QRecursiveMutex& mutex() {
    static QRecursiveMutex m;
    return m;
}
QString& homeOverride() {
    static QString s;
    return s;
}

#ifdef Q_OS_WIN
// Replaces the DACL of path with a protected one granting full control to the current user only.
// NOTE: written without a Windows build available to the author; verify on Windows CI.
void restrictOwnerOnly(const QString& path, bool isDir) {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return;
    DWORD len = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &len);
    if (len == 0) { CloseHandle(token); return; }
    QByteArray buf(int(len), 0);
    auto* user = reinterpret_cast<TOKEN_USER*>(buf.data());
    if (GetTokenInformation(token, TokenUser, user, len, &len)) {
        EXPLICIT_ACCESSW ea;
        ZeroMemory(&ea, sizeof(ea));
        ea.grfAccessPermissions = GENERIC_ALL;
        ea.grfAccessMode = SET_ACCESS;
        ea.grfInheritance = isDir ? (SUB_CONTAINERS_ONLY_INHERIT | OBJECT_INHERIT_ACE) : NO_INHERITANCE;
        ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea.Trustee.ptstrName = reinterpret_cast<LPWSTR>(user->User.Sid);
        PACL acl = nullptr;
        if (SetEntriesInAclW(1, &ea, nullptr, &acl) == ERROR_SUCCESS) {
            const std::wstring wpath = QDir::toNativeSeparators(path).toStdWString();
            SetNamedSecurityInfoW(const_cast<LPWSTR>(wpath.c_str()), SE_FILE_OBJECT,
                                  DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                  nullptr, nullptr, acl, nullptr);
            LocalFree(acl);
        }
    }
    CloseHandle(token);
}
#endif

void restrictFile(const QString& path) {
#ifdef Q_OS_WIN
    restrictOwnerOnly(path, false);
#else
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
}

void restrictDir(const QString& path) {
#ifdef Q_OS_WIN
    restrictOwnerOnly(path, true);
#else
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
#endif
}

void migrate(const QString& legacyName, const QString& target) {
    if (legacyName.isEmpty() || QFileInfo::exists(target)) return;
    const QString legacy = QDir(ConfigPaths::homeDir()).filePath(legacyName);
    const QFileInfo li(legacy);
    if (!li.exists()) return;
    bool ok;
    if (li.isDir() && !li.isSymLink()) {
        ok = QDir().rename(legacy, target);
    } else {
        ok = QFile::rename(legacy, target);
        if (!ok && QFile::copy(legacy, target)) ok = QFile::remove(legacy);
    }
    if (!ok) qWarning().noquote() << "ConfigPaths: could not move" << legacy << "to" << target;
}

} // namespace

void ConfigPaths::setHomeOverride(const QString& home) {
    QMutexLocker l(&mutex());
    homeOverride() = home;
}

QString ConfigPaths::homeDir() {
    QMutexLocker l(&mutex());
    if (!homeOverride().isEmpty()) return homeOverride();
    const QString env = qEnvironmentVariable("AICHAT_HOME");
    if (!env.isEmpty()) return env;
    return QDir::homePath();
}

QString ConfigPaths::configDir() {
    QMutexLocker l(&mutex());
    const QString dir = QDir(homeDir()).filePath(QStringLiteral(".config/glowingcat"));
    if (!QFileInfo(dir).isDir()) QDir().mkpath(dir);
    restrictDir(dir);
    return dir;
}

QString ConfigPaths::file(const QString& name, const QString& legacyName) {
    QMutexLocker l(&mutex());
    const QString target = QDir(configDir()).filePath(name);
    migrate(legacyName, target);
    if (QFileInfo(target).isFile()) restrictFile(target);
    return target;
}

QString ConfigPaths::dir(const QString& name, const QString& legacyName) {
    QMutexLocker l(&mutex());
    const QString target = QDir(configDir()).filePath(name);
    migrate(legacyName, target);
    QDir().mkpath(target);
    restrictDir(target);
    const QFileInfoList entries = QDir(target).entryInfoList(QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo& fi : entries) {
        if (!fi.isSymLink()) restrictFile(fi.absoluteFilePath());
    }
    return target;
}

bool ConfigPaths::createRestricted(const QString& path) {
    if (!QFileInfo::exists(path)) {
#ifdef Q_OS_WIN
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Append)) return false;
        f.close();
#else
        const QByteArray native = QFile::encodeName(path);
        int fd = ::open(native.constData(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd >= 0) ::close(fd);
        else if (!QFileInfo::exists(path)) return false; // else created concurrently
#endif
    }
    restrictFile(path);
    return QFileInfo(path).isFile();
}

std::unique_ptr<QFile> ConfigPaths::newWriter(const QString& path) {
    if (!createRestricted(path)) return nullptr;
    auto f = std::make_unique<QFile>(path);
    if (!f->open(QIODevice::WriteOnly | QIODevice::Truncate)) return nullptr;
    return f;
}

bool ConfigPaths::writeString(const QString& path, const QString& content) {
    auto f = newWriter(path);
    if (!f) return false;
    const QByteArray data = content.toUtf8();
    const bool ok = f->write(data) == data.size();
    f->close();
    return ok && f->error() == QFileDevice::NoError;
}

} // namespace aichat
