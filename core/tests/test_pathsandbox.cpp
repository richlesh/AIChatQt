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
