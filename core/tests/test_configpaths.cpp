#include "aichat/ConfigPaths.h"
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using aichat::ConfigPaths;

// Unix mode bits of a path (Qt reports owner and user flags both, so map back to a plain mode).
[[maybe_unused]] static int ownerBits(const QString& path) {
    const auto p = QFileInfo(path).permissions();
    int m = 0;
    if (p & QFileDevice::ReadOwner) m |= 0400;
    if (p & QFileDevice::WriteOwner) m |= 0200;
    if (p & QFileDevice::ExeOwner) m |= 0100;
    if (p & QFileDevice::ReadGroup) m |= 040;
    if (p & QFileDevice::WriteGroup) m |= 020;
    if (p & QFileDevice::ExeGroup) m |= 010;
    if (p & QFileDevice::ReadOther) m |= 04;
    if (p & QFileDevice::WriteOther) m |= 02;
    if (p & QFileDevice::ExeOther) m |= 01;
    return m;
}

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <aclapi.h>
#  include <sddl.h>
#  ifdef _MSC_VER
#    pragma comment(lib, "advapi32.lib")
#  endif

namespace {
struct DaclInfo {
    bool ok = false;
    bool protectedDacl = false;
    int aceCount = 0;
    bool allAllowed = true;
    bool onlyCurrentUser = true;
    bool userHasFullAccess = false;
    QString sddl;
};

QByteArray currentUserSid() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return {};
    DWORD len = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &len);
    QByteArray buf(int(len), 0);
    QByteArray sid;
    if (GetTokenInformation(token, TokenUser, buf.data(), len, &len)) {
        auto *u = reinterpret_cast<TOKEN_USER *>(buf.data());
        sid = QByteArray(reinterpret_cast<const char *>(u->User.Sid), int(GetLengthSid(u->User.Sid)));
    }
    CloseHandle(token);
    return sid;
}

DaclInfo readDacl(const QString &path) {
    DaclInfo info;
    const std::wstring w = QDir::toNativeSeparators(path).toStdWString();
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (GetNamedSecurityInfoW(w.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl,
                              nullptr, &sd) != ERROR_SUCCESS || !dacl) {
        if (sd) LocalFree(sd);
        return info;
    }
    SECURITY_DESCRIPTOR_CONTROL ctrl = 0;
    DWORD rev = 0;
    if (GetSecurityDescriptorControl(sd, &ctrl, &rev)) info.protectedDacl = (ctrl & SE_DACL_PROTECTED) != 0;
    LPWSTR str = nullptr;
    if (ConvertSecurityDescriptorToStringSecurityDescriptorW(sd, SDDL_REVISION_1, DACL_SECURITY_INFORMATION, &str, nullptr)) {
        info.sddl = QString::fromWCharArray(str);
        LocalFree(str);
    }
    QByteArray me = currentUserSid();
    ACL_SIZE_INFORMATION size;
    if (!me.isEmpty() && GetAclInformation(dacl, &size, sizeof(size), AclSizeInformation)) {
        info.aceCount = int(size.AceCount);
        for (DWORD i = 0; i < size.AceCount; ++i) {
            void *ace = nullptr;
            if (!GetAce(dacl, i, &ace)) continue;
            auto *hdr = static_cast<ACE_HEADER *>(ace);
            if (hdr->AceType != ACCESS_ALLOWED_ACE_TYPE) { info.allAllowed = false; continue; }
            auto *a = static_cast<ACCESS_ALLOWED_ACE *>(ace);
            PSID sid = reinterpret_cast<PSID>(&a->SidStart);
            if (EqualSid(sid, reinterpret_cast<PSID>(me.data()))) {
                if ((a->Mask & FILE_ALL_ACCESS) == FILE_ALL_ACCESS) info.userHasFullAccess = true;
            } else {
                info.onlyCurrentUser = false;
            }
        }
        info.ok = true;
    }
    LocalFree(sd);
    return info;
}
}  // namespace
#endif

class ConfigPathsTest : public QObject {
    Q_OBJECT
    QTemporaryDir home;

private slots:
    void init() {
        QVERIFY(home.isValid());
        QDir(home.path()).removeRecursively();
        QDir().mkpath(home.path());
        ConfigPaths::setHomeOverride(home.path());
    }
    void cleanupTestCase() { ConfigPaths::setHomeOverride(QString()); }

    void configDirCreated() {
        const QString d = ConfigPaths::configDir();
        QCOMPARE(d, home.path() + "/.config/glowingcat");
        QVERIFY(QFileInfo(d).isDir());
#ifndef Q_OS_WIN
        QCOMPARE(ownerBits(d), 0700);
#endif
    }
    void envOverride() {
        ConfigPaths::setHomeOverride(QString());
        qputenv("AICHAT_HOME", home.path().toUtf8());
        QCOMPARE(ConfigPaths::homeDir(), home.path());
        qunsetenv("AICHAT_HOME");
        ConfigPaths::setHomeOverride(home.path());
    }
    void writeStringIsOwnerOnly() {
        const QString p = ConfigPaths::file("x.json");
        QVERIFY(ConfigPaths::writeString(p, QString::fromUtf8("héllo")));
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(f.readAll()), QString::fromUtf8("héllo"));
        f.close();
#ifndef Q_OS_WIN
        QCOMPARE(ownerBits(p), 0600);
        // widened permissions are reset on the next write
        QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadOther);
        QVERIFY(ConfigPaths::writeString(p, "y"));
        QCOMPARE(ownerBits(p), 0600);
#endif
        QVERIFY(ConfigPaths::writeString(p, "short"));
        QCOMPARE(QFileInfo(p).size(), qint64(5)); // truncated
    }
#ifdef Q_OS_WIN
    void winFileDaclIsProtectedAndOwnerOnly() {
        const QString p = ConfigPaths::file("acl.json");
        QVERIFY(ConfigPaths::writeString(p, "secret"));
        const DaclInfo d = readDacl(p);
        QVERIFY2(d.ok, "could not read DACL");
        QVERIFY2(d.protectedDacl, qPrintable(d.sddl));
        QVERIFY2(d.aceCount == 1, qPrintable(d.sddl));
        QVERIFY2(d.allAllowed && d.onlyCurrentUser, qPrintable(d.sddl));
        QVERIFY2(d.userHasFullAccess, qPrintable(d.sddl));
        QVERIFY(ConfigPaths::writeString(p, "again"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("again"));
    }

    void winWideningIsResetOnNextWrite() {
        const QString p = ConfigPaths::file("widen.json");
        QVERIFY(ConfigPaths::writeString(p, "a"));
        // re-enable inheritance (adds the parent's ACEs back), as an external tool might
        const std::wstring w = QDir::toNativeSeparators(p).toStdWString();
        QCOMPARE(SetNamedSecurityInfoW(const_cast<LPWSTR>(w.c_str()), SE_FILE_OBJECT,
                                       DACL_SECURITY_INFORMATION | UNPROTECTED_DACL_SECURITY_INFORMATION,
                                       nullptr, nullptr, nullptr, nullptr),
                 DWORD(ERROR_SUCCESS));
        QVERIFY(ConfigPaths::writeString(p, "b"));
        const DaclInfo d = readDacl(p);
        QVERIFY2(d.ok && d.protectedDacl && d.aceCount == 1 && d.onlyCurrentUser, qPrintable(d.sddl));
    }

    void winDirDaclIsProtectedAndInherits() {
        const DaclInfo di = readDacl(ConfigPaths::configDir());
        QVERIFY(di.ok);
        QVERIFY2(di.protectedDacl, qPrintable(di.sddl));
        // a folder has the folder ACE plus an inherit-only ACE for children
        QVERIFY2(di.aceCount >= 1 && di.aceCount <= 2 && di.onlyCurrentUser && di.userHasFullAccess, qPrintable(di.sddl));
        const QString sub = ConfigPaths::dir("aclsub");
        QVERIFY(readDacl(sub).protectedDacl);
        QVERIFY(ConfigPaths::writeString(sub + "/f.txt", "x"));
        const DaclInfo fi = readDacl(sub + "/f.txt");
        QVERIFY2(fi.aceCount == 1, qPrintable(fi.sddl));
        QFile g(sub + "/loose.txt");
        QVERIFY(g.open(QIODevice::WriteOnly));
        g.close();
        ConfigPaths::dir("aclsub");
        const DaclInfo gi = readDacl(sub + "/loose.txt");
        QVERIFY2(gi.protectedDacl && gi.aceCount == 1, qPrintable(gi.sddl));
    }
#endif

    void migratesLegacyFile() {
        const QString legacy = home.path() + "/.legacy.json";
        QFile l(legacy);
        QVERIFY(l.open(QIODevice::WriteOnly));
        l.write("data");
        l.close();
        const QString p = ConfigPaths::file("new.json", ".legacy.json");
        QVERIFY(!QFileInfo::exists(legacy));
        QVERIFY(QFileInfo(p).isFile());
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("data"));
    }
    void existingTargetNotOverwrittenByLegacy() {
        const QString p = ConfigPaths::file("new.json");
        QVERIFY(ConfigPaths::writeString(p, "current"));
        QFile l(home.path() + "/.legacy.json");
        QVERIFY(l.open(QIODevice::WriteOnly));
        l.write("old");
        l.close();
        ConfigPaths::file("new.json", ".legacy.json");
        QVERIFY(QFileInfo::exists(home.path() + "/.legacy.json"));
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("current"));
    }
    void dirMigrationAndPermissions() {
        QDir().mkpath(home.path() + "/.olddir");
        QFile l(home.path() + "/.olddir/dict.txt");
        QVERIFY(l.open(QIODevice::WriteOnly));
        l.write("w");
        l.close();
        const QString d = ConfigPaths::dir("newdir", ".olddir");
        QVERIFY(QFileInfo(d + "/dict.txt").isFile());
        QVERIFY(!QFileInfo::exists(home.path() + "/.olddir"));
#ifndef Q_OS_WIN
        QCOMPARE(ownerBits(d), 0700);
        QCOMPARE(ownerBits(d + "/dict.txt"), 0600);
#endif
    }
};

QTEST_APPLESS_MAIN(ConfigPathsTest)
#include "test_configpaths.moc"
