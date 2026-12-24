// (c) 2026 Glowing Cat Software
#pragma once
// User-visible strings of the Qt UI layer (AIChatMessages.properties) go through aichat::tr; strings Java did
// not localize stay English.
#include <QString>

#include "aichat/I18n.h"

namespace aichat::ui::strings {

inline QString title() { return tr("AI Assistant"); }
inline QString send() { return tr("Send"); }
inline QString clear() { return tr("Clear"); }
inline QString accept() { return tr("Accept"); }
inline QString reject() { return tr("Reject"); }
inline QString thinking() { return tr("Thinking..."); }
inline QString proposedChanges() { return tr("Here are the proposed changes. Review and accept or reject."); }
inline QString cancel() { return tr("Cancel"); }
inline QString indexingTitle() { return tr("Indexing"); }
inline QString indexingMsg(const QString &vendor) {
    return tr("Indexing context documents for use by %1...", vendor);
}
inline QString folderSet() { return tr("Set Directory..."); }
inline QString folderChoose() { return tr("Choose the folder the AI may use"); }
inline QString toolAllow() { return tr("Allow"); }
inline QString toolAlways() { return tr("Always"); }
inline QString toolDeny() { return tr("Deny"); }
inline QString toolRunning() { return tr("Running\xE2\x80\xA6"); }
inline QString toolDenied() { return tr("Denied."); }
inline QString changesAccepted() { return QStringLiteral("\u2713 Changes accepted."); }
inline QString changesRejected() { return QStringLiteral("\u2717 Changes rejected."); }
inline QString lightboxSaveTitle() { return tr("Save Image"); }
inline QString lightboxSaveFailed(const QString &why) {
    return tr("The image could not be saved: %1", why);
}

// Host window of aichat-app
inline QString appOpen() { return QStringLiteral("&Open..."); }
inline QString appSave() { return QStringLiteral("&Save"); }
inline QString appSaveAs() { return QStringLiteral("Save &As..."); }
inline QString appFile() { return QStringLiteral("&File"); }

// AI Settings dialog (AIChatPreferencesDialog)
inline QString prefsTitle() { return tr("AI Settings"); }
inline QString prefsLlmConnection() { return QStringLiteral("LLM Connection"); }
inline QString prefsVendor() { return tr("Vendor:"); }
inline QString prefsModel() { return tr("Model:"); }
inline QString prefsApiKey() { return tr("API Key:"); }
inline QString prefsEndpoint() { return tr("Endpoint:"); }
inline QString prefsConfigure() { return tr("Configure..."); }
inline QString prefsGetApiKey() { return tr("Get API key..."); }
inline QString prefsOk() { return tr("OK"); }
inline QString prefsCancel() { return tr("Cancel"); }
inline QString prefsWebSearch() { return tr("Web Search"); }
inline QString prefsSearchProvider() { return tr("Provider:"); }
inline QString prefsWebSearchHint() {
    return tr("Web search is off for the AI until an API key is entered.");
}
inline QString prefsAppearance() { return tr("Appearance"); }
inline QString prefsFont() { return tr("Font:"); }
inline QString prefsSize() { return tr("Size:"); }
inline QString prefsCodeFont() { return tr("Code Font:"); }
inline QString prefsCodeSize() { return tr("Code Size:"); }
inline QString prefsUserBubble() { return tr("User Bubble:"); }
inline QString prefsUserText() { return tr("User Text:"); }
inline QString prefsAiBubble() { return tr("AI Bubble:"); }
inline QString prefsAiText() { return tr("AI Text:"); }
inline QString prefsSaveFailed() { return QStringLiteral("The settings could not be saved."); }
inline QString prefsText() { return tr("Text:"); }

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
