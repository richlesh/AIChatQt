// (c) 2026 Glowing Cat Software
#include "aichat/ProcessRunner.h"

#include <QElapsedTimer>
#include <QProcess>
#include <QStringList>

#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace aichat {

QString ProcessRunner::truncate(const QString &s, int max) {
    if (s.size() <= max) return s;
    return s.left(max) + QStringLiteral("\n\u2026[truncated, ") + QString::number(s.size())
           + QStringLiteral(" characters total]");
}

namespace {

constexpr int kMaxStoredBytes = ProcessRunner::kMaxOutputChars * 4;

void killTree(QProcess &proc) {
#ifdef Q_OS_WIN
    QProcess::execute("taskkill", {"/T", "/F", "/PID", QString::number(proc.processId())});
    proc.kill();
#else
    const qint64 pid = proc.processId();
    if (pid > 0) ::kill(-static_cast<pid_t>(pid), SIGKILL);  // the child is its own group leader
    proc.kill();
#endif
}

}  // namespace

ProcessRunner::Result ProcessRunner::run(const QString &command, const QString &workingDir,
                                         int timeoutMs, CancelToken cancel) {
    Result res;
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.setStandardInputFile(QProcess::nullDevice());
    if (!workingDir.isEmpty()) proc.setWorkingDirectory(workingDir);
#ifdef Q_OS_WIN
    proc.setProgram("cmd.exe");
    proc.setNativeArguments("/c " + command);
#else
    // Java: $SHELL -c command, falling back to /bin/sh when SHELL is unset or blank.
    const QString shell = qEnvironmentVariable("SHELL");
    proc.setProgram(shell.trimmed().isEmpty() ? QStringLiteral("/bin/sh") : shell);
    proc.setArguments({"-c", command});
    proc.setChildProcessModifier([]() { ::setsid(); });  // own process group, killable as a tree
#endif
    proc.start();
    if (!proc.waitForStarted(10000)) {
        res.error = proc.errorString();
        return res;
    }

    QByteArray out;
    auto drain = [&]() {
        const QByteArray chunk = proc.readAll();
        if (out.size() < kMaxStoredBytes) out.append(chunk.left(kMaxStoredBytes - out.size()));
    };

    QElapsedTimer timer;
    timer.start();
    bool finished = false;
    while (true) {
        if (proc.waitForFinished(25)) { finished = true; break; }
        drain();
        if (cancel && cancel->load()) { res.cancelled = true; break; }
        if (timer.elapsed() >= timeoutMs) break;
    }
    if (!finished) {
        killTree(proc);
        proc.waitForFinished(5000);
        res.timedOut = !res.cancelled;
    }
    drain();
    res.output = truncate(QString::fromUtf8(out), kMaxOutputChars);
    if (finished) {
        res.exitCode = proc.exitCode();
#ifdef Q_OS_UNIX
        if (proc.exitStatus() == QProcess::CrashExit) res.exitCode = 128 + proc.exitCode();
#endif
    }
    return res;
}

}  // namespace aichat
