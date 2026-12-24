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

// AI Settings dialog (AIChatPreferencesDialog)
inline QString prefsTitle() { return QStringLiteral("AI Settings"); }
inline QString prefsLlmConnection() { return QStringLiteral("LLM Connection"); }
inline QString prefsVendor() { return QStringLiteral("Vendor:"); }
inline QString prefsModel() { return QStringLiteral("Model:"); }
inline QString prefsApiKey() { return QStringLiteral("API Key:"); }
inline QString prefsEndpoint() { return QStringLiteral("Endpoint:"); }
inline QString prefsConfigure() { return QStringLiteral("Configure..."); }
inline QString prefsGetApiKey() { return QStringLiteral("Get API key..."); }
inline QString prefsOk() { return QStringLiteral("OK"); }
inline QString prefsCancel() { return QStringLiteral("Cancel"); }
inline QString prefsWebSearch() { return QStringLiteral("Web Search"); }
inline QString prefsSearchProvider() { return QStringLiteral("Provider:"); }
inline QString prefsWebSearchHint() {
    return QStringLiteral("Web search is off for the AI until an API key is entered.");
}
inline QString prefsAppearance() { return QStringLiteral("Appearance"); }
inline QString prefsFont() { return QStringLiteral("Font:"); }
inline QString prefsSize() { return QStringLiteral("Size:"); }
inline QString prefsCodeFont() { return QStringLiteral("Code Font:"); }
inline QString prefsCodeSize() { return QStringLiteral("Code Size:"); }
inline QString prefsUserBubble() { return QStringLiteral("User Bubble:"); }
inline QString prefsUserText() { return QStringLiteral("User Text:"); }
inline QString prefsAiBubble() { return QStringLiteral("AI Bubble:"); }
inline QString prefsAiText() { return QStringLiteral("AI Text:"); }
inline QString prefsSaveFailed() { return QStringLiteral("The settings could not be saved."); }
inline QString prefsText() { return QStringLiteral("Text:"); }

// Generic vendor dialog (GenericVendorDialog; these strings are hard-coded in the Java source)
inline QString genericTitle() { return QStringLiteral("Generic Vendor Configuration"); }
inline QString genericHeader() {
    return QStringLiteral(
        "<b>YAML Configuration</b><br><small>Variables: ${AUTH_TOKEN}, ${MODEL}, ${PROMPT}, "
        "${MESSAGES}, ${MESSAGES_NO_SYSTEM}, ${SYSTEM_PROMPT}, ${GUID}</small>");
}
inline QString genericReset() { return QStringLiteral("Reset to Defaults"); }
inline QString genericResetQuestion() { return QStringLiteral("Reset YAML to the default template?"); }
inline QString genericResetTitle() { return QStringLiteral("Reset Configuration"); }
inline QString genericOk() { return QStringLiteral("OK"); }
inline QString genericCancel() { return QStringLiteral("Cancel"); }
inline QString genericSaveFailed() { return QStringLiteral("The configuration could not be saved."); }

// Host window: menu
inline QString appHelp() { return QStringLiteral("&Help"); }
inline QString appAiSettings() { return QStringLiteral("AI Settings..."); }
inline QString appAiAssistant() { return QStringLiteral("AI Assistant"); }

}  // namespace aichat::ui::strings
