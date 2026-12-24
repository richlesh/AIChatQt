#include "aichat/PathSandbox.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using aichat::PathSandbox;

class PathSandboxTest : public QObject {
    Q_OBJECT
    QTemporaryDir base;
    QString work, home, outside;

    static void touch(const QString &p) {
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }

private slots:
    void initTestCase() {
        QVERIFY(base.isValid());
        work = base.filePath("work");
        home = base.filePath("home");
        outside = base.filePath("outside");
        QDir().mkpath(work);
        QDir().mkpath(home + "/.ssh");
        QDir().mkpath(home + "/.config/glowingcat");
        QDir().mkpath(outside);
        touch(work + "/a.txt");
        touch(outside + "/secret.txt");
        touch(home + "/.ssh/id_rsa");
    }

    void insidePathsAllowed() {
        PathSandbox sb(work, home);
        auto r = sb.resolve("a.txt");
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.path, QFileInfo(work).canonicalFilePath() + "/a.txt");
        QVERIFY(sb.resolve(".").ok);
        QVERIFY(sb.resolve("sub/dir/new.txt").ok);   // non-existent target: parent resolved
        QVERIFY(sb.resolve("sub/../a.txt").ok);
    }

    void dotDotEscapeRefused() {
        PathSandbox sb(work, home);
        auto r = sb.resolve("../outside/secret.txt");
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains("is outside the working folder"));
        QVERIFY(!sb.resolve("a/../../outside").ok);
    }

    void absoluteOutsideRefused() {
        PathSandbox sb(work, home);
        QVERIFY(!sb.resolve(outside + "/secret.txt").ok);
        QVERIFY(sb.resolve(work + "/a.txt").ok);
    }

    void prefixSiblingRefused() {
        QDir().mkpath(base.filePath("work2"));
        PathSandbox sb(work, home);
        QVERIFY(!sb.resolve(base.filePath("work2")).ok);
    }

#ifndef Q_OS_WIN
    void symlinkEscapeRefused() {
        QVERIFY(QFile::link(outside, work + "/link"));
        PathSandbox sb(work, home);
        QVERIFY(!sb.resolve("link/secret.txt").ok);
        QVERIFY(!sb.resolve("link").ok);
        QVERIFY(!sb.resolve("link/newfile.txt").ok);   // write target below an escaping link
        QVERIFY(QFile::link(outside + "/secret.txt", work + "/filelink"));
        QVERIFY(!sb.resolve("filelink").ok);
    }

    void danglingSymlinkRefused() {
        QVERIFY(QFile::link(outside + "/missing", work + "/dangling"));
        PathSandbox sb(work, home);
        QVERIFY(!sb.resolve("dangling").ok);
    }

    void symlinkInsideAllowed() {
        QVERIFY(QFile::link(work + "/a.txt", work + "/inlink"));
        PathSandbox sb(work, home);
        QVERIFY(sb.resolve("inlink").ok);
    }
#endif

#ifdef Q_OS_WIN
    static QString nat(const QString &p) { return QDir::toNativeSeparators(p); }

    void winNativeSeparatorsAndCaseInsensitiveRoot() {
        PathSandbox sb(work, home);
        QVERIFY(sb.resolve(nat(work + "/a.txt")).ok);
        QVERIFY(sb.resolve("sub\\dir\\new.txt").ok);
        QVERIFY(sb.resolve(nat(work).toUpper() + "\\A.TXT").ok);
        QVERIFY(!sb.resolve("..\\outside\\secret.txt").ok);
        QVERIFY(!sb.resolve("sub\\..\\..\\outside").ok);
        QVERIFY(!sb.resolve(nat(outside + "/secret.txt")).ok);
    }

    void winDriveRelativeAndStreamsRefused() {
        PathSandbox sb(work, home);
        for (const char *p : {"C:foo", "C:", "D:foo.txt", "a.txt:stream", "a.txt:stream:$DATA", "sub\\a.txt:s",
                              "\\\\?\\C:\\Windows", "\\\\.\\C:\\Windows", "\\\\?\\GLOBALROOT\\Device"}) {
            auto r = sb.resolve(QString::fromLatin1(p));
            QVERIFY2(!r.ok, qPrintable(QString(p) + " -> " + r.path));
        }
        auto r = sb.resolve("a.txt:stream");
        QVERIFY(r.error.contains("is outside the working folder"));
        QVERIFY(sb.resolve(nat(work + "/a.txt")).ok);
    }

    void winOtherDriveAndUncRefused() {
        PathSandbox sb(work, home);
        const QString workDrive = QFileInfo(work).canonicalFilePath().left(1).toUpper();
        const QString other = workDrive == "D" ? "E" : "D";
        QVERIFY(!sb.resolve(other + ":\\secret.txt").ok);
        QVERIFY(!sb.resolve(other + ":/secret.txt").ok);
        QVERIFY(!sb.resolve("\\\\server\\share\\file.txt").ok);
        QVERIFY(!sb.resolve("//server/share/file.txt").ok);
        QVERIFY(!sb.resolve("\\\\127.0.0.1\\c$\\Windows").ok);
        QVERIFY(!sb.resolve("C:\\Windows").ok);   // exists, outside the folder
    }

    void winProtectedFoldersCaseInsensitive() {
        PathSandbox sb(home, home);
        auto r = sb.resolve(".SSH\\id_rsa");
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains("protected folder"));
        QVERIFY(!sb.resolve(".Ssh").ok);
        QVERIFY(!sb.resolve(".CONFIG\\GlowingCat\\prefs.yaml").ok);
        QVERIFY(!sb.resolve(".AWS\\credentials").ok);
        QVERIFY(!sb.resolve(".GnuPG").ok);
        QVERIFY(!sb.resolve(nat(home).toUpper() + "\\.SSH\\id_rsa").ok);
        QVERIFY(!sb.resolve(nat(home).toLower() + "\\.ssh\\id_rsa").ok);
        QVERIFY(sb.resolve("ok.txt").ok);
        PathSandbox sb2(home, nat(home).toUpper());
        QVERIFY(!sb2.resolve(".ssh\\id_rsa").ok);
    }

    void winJunctionEscapeRefused() {
        const QString jn = work + "/jn";
        QProcess mk;
        mk.start("cmd.exe", {"/c", "mklink", "/J", nat(jn), nat(outside)});
        QVERIFY(mk.waitForFinished(20000));
        QVERIFY2(mk.exitCode() == 0, qPrintable(QString::fromLocal8Bit(mk.readAll())));
        PathSandbox sb(work, home);
        QVERIFY(!sb.resolve("jn\\secret.txt").ok);
        QVERIFY(!sb.resolve("jn").ok);
        QVERIFY(!sb.resolve("jn\\newfile.txt").ok);
        QVERIFY(!sb.resolve(nat(jn) + "\\secret.txt").ok);
        // a junction that stays inside the folder is fine
        const QString inner = work + "/inner";
        QDir().mkpath(inner);
        const QString jn2 = work + "/jn2";
        QProcess mk2;
        mk2.start("cmd.exe", {"/c", "mklink", "/J", nat(jn2), nat(inner)});
        QVERIFY(mk2.waitForFinished(20000));
        QVERIFY(mk2.exitCode() == 0);
        QVERIFY(sb.resolve("jn2\\x.txt").ok);
        QProcess::execute("cmd.exe", {"/c", "rmdir", nat(jn)});   // removes the junction, not the target
        QProcess::execute("cmd.exe", {"/c", "rmdir", nat(jn2)});
        QVERIFY(QFileInfo::exists(outside + "/secret.txt"));
    }

    void winJunctionToProtectedFolderRefused() {
        const QString jn = work + "/protjn";
        QProcess mk;
        mk.start("cmd.exe", {"/c", "mklink", "/J", nat(jn), nat(home + "/.ssh")});
        QVERIFY(mk.waitForFinished(20000));
        QVERIFY(mk.exitCode() == 0);
        PathSandbox sb(work, home);
        QVERIFY(!sb.resolve("protjn\\id_rsa").ok);
        QProcess::execute("cmd.exe", {"/c", "rmdir", nat(jn)});
    }

    void winTrailingDotsAndSpaces() {
        PathSandbox sb(work, home);
        // Win32 strips trailing dots/spaces: whatever the sandbox decides, an accepted path must be inside.
        for (const char *p : {"a.txt.", "a.txt ", "a.txt. .", "sub./x.txt", "sub /x.txt", ".. /outside/secret.txt"}) {
            auto r = sb.resolve(QString::fromLatin1(p));
            if (r.ok) QVERIFY2(PathSandbox::isInside(r.path, sb.root()), p);
        }
        QVERIFY(!sb.resolve("../outside/secret.txt.").ok);
        QVERIFY(!sb.resolve("../outside/secret.txt ").ok);
        QVERIFY(!sb.resolve("..\\outside\\secret.txt...").ok);
        QVERIFY(!sb.resolve("sub./../../outside/secret.txt").ok);
    }
#endif

    void protectedFoldersRefusedEvenWhenWorkingDirIsHome() {
        PathSandbox sb(home, home);
        QVERIFY(sb.resolve("ok.txt").ok);
        auto r = sb.resolve(".ssh/id_rsa");
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains("protected folder"));
        QVERIFY(!sb.resolve(".config/glowingcat/prefs.yaml").ok);
        QVERIFY(!sb.resolve(".aws/credentials").ok);          // does not exist yet
        QVERIFY(!sb.resolve(".gnupg").ok);
        QVERIFY(!sb.resolve("Library/Keychains/login.keychain-db").ok);
    }

    void noWorkingFolder() {
        PathSandbox sb(QString(), home);
        auto r = sb.resolve("a.txt");
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains("no working folder is set"));
    }
};

QTEST_APPLESS_MAIN(PathSandboxTest)
#include "test_pathsandbox.moc"
