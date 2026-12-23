// (c) 2026 Glowing Cat Software
#pragma once
// User-visible strings of the Qt UI layer (English, from AIChatMessages.properties), kept in one
// place so translation can be added later.
#include <QString>

namespace aichat::ui::strings {

inline QString title() { return QStringLiteral("AI Assistant"); }
inline QString send() { return QStringLiteral("Send"); }
inline QString clear() { return QStringLiteral("Clear"); }
inline QString accept() { return QStringLiteral("Accept"); }
inline QString reject() { return QStringLiteral("Reject"); }
inline QString thinking() { return QStringLiteral("Thinking..."); }
inline QString cancel() { return QStringLiteral("Cancel"); }
inline QString indexingTitle() { return QStringLiteral("Indexing"); }
inline QString indexingMsg(const QString &vendor) {
    return QStringLiteral("Indexing context documents for use by %1...").arg(vendor);
}
inline QString folderSet() { return QStringLiteral("Set Directory..."); }
inline QString folderChoose() { return QStringLiteral("Choose the folder the AI may use"); }
inline QString toolAllow() { return QStringLiteral("Allow"); }
inline QString toolAlways() { return QStringLiteral("Always"); }
inline QString toolDeny() { return QStringLiteral("Deny"); }
inline QString toolRunning() { return QStringLiteral("Running\u2026"); }
inline QString toolDenied() { return QStringLiteral("Denied."); }
inline QString changesAccepted() { return QStringLiteral("\u2713 Changes accepted."); }
inline QString changesRejected() { return QStringLiteral("\u2717 Changes rejected."); }
inline QString lightboxSaveTitle() { return QStringLiteral("Save Image"); }
inline QString lightboxSaveFailed(const QString &why) {
    return QStringLiteral("The image could not be saved: %1").arg(why);
}

// Host window of aichat-app
inline QString appOpen() { return QStringLiteral("&Open..."); }
inline QString appSave() { return QStringLiteral("&Save"); }
inline QString appSaveAs() { return QStringLiteral("Save &As..."); }
inline QString appFile() { return QStringLiteral("&File"); }

}  // namespace aichat::ui::strings
