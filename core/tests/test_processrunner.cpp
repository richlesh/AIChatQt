#include "aichat/ProcessRunner.h"

#include <QElapsedTimer>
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

#ifndef Q_OS_WIN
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
