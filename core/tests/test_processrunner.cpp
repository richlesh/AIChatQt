#include "aichat/ProcessRunner.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>
#include <thread>

using aichat::ProcessRunner;

class ProcessRunnerTest : public QObject {
    Q_OBJECT
private slots:
    void truncateMatchesJava() {
        QCOMPARE(ProcessRunner::truncate("abc", 3), QString("abc"));
        QCOMPARE(ProcessRunner::truncate("abcdef", 3), QString("abc\n\u2026[truncated, 6 characters total]"));
    }

#ifdef Q_OS_WIN
    void winRunsInWorkingDirAndMergesStderr() {
        QTemporaryDir d;
        auto r = ProcessRunner::run("cd & echo err 1>&2 & exit 3", d.path());
        QVERIFY(r.error.isEmpty());
        QCOMPARE(r.exitCode, 3);
        QVERIFY2(r.output.contains(QDir::toNativeSeparators(QFileInfo(d.path()).canonicalFilePath()), Qt::CaseInsensitive),
                 qPrintable(r.output));
        QVERIFY(r.output.contains("err"));
        QVERIFY(!r.timedOut);
    }

    void winOutputTruncatedTo20000() {
        QTemporaryDir d;
        auto r = ProcessRunner::run(
            "powershell -NoProfile -NonInteractive -Command \"[Console]::Out.Write('a' * 50000)\"", d.path(), 60000);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        const QString suffix = QString("\n\u2026[truncated, 50000 characters total]");
        QVERIFY2(r.output.startsWith(QString(20000, 'a') + suffix), qPrintable(r.output.left(200)));
        QCOMPARE(r.output.size(), 20000 + suffix.size());
    }

    void winTimeoutKillsWholeTree() {
        QTemporaryDir d;
        const QString marker = d.filePath("alive.txt");
        // A background grandchild that would create the marker after ~3 s if it survived the timeout.
        QElapsedTimer t;
        t.start();
        auto r = ProcessRunner::run(
            "start /b cmd /c \"ping -n 4 127.0.0.1 > nul & echo x > alive.txt\" & ping -n 30 127.0.0.1 > nul",
            d.path(), 700);
        QVERIFY(r.timedOut);
        QVERIFY(t.elapsed() < 10000);
        QTest::qWait(6000);
        QVERIFY(!QFile::exists(marker));
    }

    void winTimeoutLeavesNoPing() {
        QTemporaryDir d;
        auto r = ProcessRunner::run("ping -n 30 127.0.0.1 > nul", d.path(), 700);
        QVERIFY(r.timedOut);
        QTest::qWait(1000);
        QProcess ts;
        ts.start("tasklist", {"/FI", "IMAGENAME eq PING.EXE", "/FO", "CSV", "/NH"});
        QVERIFY(ts.waitForFinished(20000));
        const QString out = QString::fromLocal8Bit(ts.readAllStandardOutput());
        QVERIFY2(!out.contains("PING.EXE", Qt::CaseInsensitive), qPrintable(out));
    }

    void winCancelStopsProcess() {
        QTemporaryDir d;
        auto cancel = aichat::makeCancelToken();
        std::thread th([cancel] { QThread::msleep(300); cancel->store(true); });
        QElapsedTimer t;
        t.start();
        auto r = ProcessRunner::run("ping -n 30 127.0.0.1 > nul", d.path(), 60000, cancel);
        th.join();
        QVERIFY(r.cancelled);
        QVERIFY(!r.timedOut);
        QVERIFY(t.elapsed() < 10000);
    }

    void winStartFailureReportsError() {
        auto r = ProcessRunner::run("echo hi", "C:\\nonexistent-dir-for-test");
        QVERIFY(!r.error.isEmpty());
    }
#endif

#ifndef Q_OS_WIN
    void honoursShellEnvironmentVariable() {
        QTemporaryDir d;
        const QString sh = d.filePath("myshell.sh");
        QFile f(sh);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\necho custom-shell \"$1\"\nshift\nexec /bin/sh -c \"$@\"\n");
        f.close();
        f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        const QByteArray old = qgetenv("SHELL");
        qputenv("SHELL", sh.toUtf8());
        auto r = ProcessRunner::run("echo hi", d.path());
        QVERIFY(r.output.startsWith("custom-shell -c"));
        QVERIFY(r.output.contains("hi"));
        qputenv("SHELL", "   ");   // blank: falls back to /bin/sh
        r = ProcessRunner::run("echo hi", d.path());
        QCOMPARE(r.output, QString("hi\n"));
        qunsetenv("SHELL");
        r = ProcessRunner::run("echo hi", d.path());
        QCOMPARE(r.output, QString("hi\n"));
        if (old.isEmpty()) qunsetenv("SHELL"); else qputenv("SHELL", old);
    }

    void runsInWorkingDirAndMergesStderr() {
        QTemporaryDir d;
        auto r = ProcessRunner::run("pwd; echo err 1>&2; exit 3", d.path());
        QVERIFY(r.error.isEmpty());
        QCOMPARE(r.exitCode, 3);
        QVERIFY(r.output.contains(QFileInfo(d.path()).canonicalFilePath()));
        QVERIFY(r.output.contains("err"));
        QVERIFY(!r.timedOut);
    }

    void outputTruncatedTo20000() {
        QTemporaryDir d;
        auto r = ProcessRunner::run("head -c 50000 /dev/zero | tr '\\0' 'a'", d.path());
        QVERIFY(r.output.startsWith(QString(20000, 'a') + "\n\u2026[truncated, 50000 characters total]"));
        QCOMPARE(r.output.size(), 20000 + QString("\n\u2026[truncated, 50000 characters total]").size());
    }

    void timeoutKillsWholeTree() {
        QTemporaryDir d;
        const QString marker = d.filePath("alive");
        // A grandchild that would create the marker after 3 s if it survived.
        QElapsedTimer t;
        t.start();
        auto r = ProcessRunner::run("(sleep 3; touch alive) & sleep 30", d.path(), 500);
        QVERIFY(r.timedOut);
        QVERIFY(t.elapsed() < 5000);
        QTest::qWait(3500);
        QVERIFY(!QFile::exists(marker));
    }

    void cancelStopsProcess() {
        QTemporaryDir d;
        auto cancel = aichat::makeCancelToken();
        std::thread th([cancel] { QThread::msleep(300); cancel->store(true); });
        QElapsedTimer t;
        t.start();
        auto r = ProcessRunner::run("sleep 30", d.path(), 60000, cancel);
        th.join();
        QVERIFY(r.cancelled);
        QVERIFY(!r.timedOut);
        QVERIFY(t.elapsed() < 5000);
    }

    void startFailureReportsError() {
        auto r = ProcessRunner::run("true", "/nonexistent-dir-for-test");
        QVERIFY(!r.error.isEmpty());
    }
#endif
};

QTEST_MAIN(ProcessRunnerTest)
#include "test_processrunner.moc"
