#pragma once
// (c) 2026 Glowing Cat Software
#include "aichat/HttpClient.h"  // CancelToken

#include <QString>

namespace aichat {

/// Runs a shell command (/bin/sh -c, or cmd.exe /c on Windows) with a time limit and kills the
/// whole process tree on timeout or cancel. Output (stdout+stderr merged) is truncated like Java.
class ProcessRunner {
public:
    static constexpr int kDefaultTimeoutMs = 120 * 1000;
    static constexpr int kMaxOutputChars = 20000;

    struct Result {
        QString output;          // already truncated to kMaxOutputChars (with the Java suffix)
        int exitCode = 0;
        bool timedOut = false;
        bool cancelled = false;
        QString error;           // non-empty if the process could not be started
    };

    static Result run(const QString &command, const QString &workingDir,
                      int timeoutMs = kDefaultTimeoutMs, CancelToken cancel = nullptr);

    /// Java's truncate(): first `max` chars + "\n…[truncated, N characters total]".
    static QString truncate(const QString &s, int max);
};

}  // namespace aichat
