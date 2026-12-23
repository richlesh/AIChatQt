// (c) 2026 Glowing Cat Software
#pragma once
#include <QString>

namespace aichat {

/// The host's document. Port of DocumentEditor.java. Called on the GUI thread only.
class DocumentEditor {
public:
    virtual ~DocumentEditor() = default;
    virtual QString text() const = 0;
    virtual void setText(const QString &text) = 0;
    /// File path of the document, or a null QString if unsaved.
    virtual QString filePath() const { return {}; }
    /// Text sent as LLM context; may be shortened by the host. Defaults to text().
    virtual QString contextText() const { return text(); }
};

/// Bubble colors supplied by a host (CSS hex strings). Port of ChatColors.java. When a host
/// supplies none, the colors in Preferences are used.
struct ChatColors {
    QString userPromptColor;
    QString userTextColor;
    QString aiResponseColor;
    QString aiTextColor;
};

/// State of a tool call card. Java: ToolState.
enum class ToolState { Pending, Running, Done, Denied };

/// One row of the chat transcript. Port of AIChatPanel.ChatMessage and ToolCallMessage
/// (a tool card is an entry with role "tool").
struct ChatEntry {
    QString role;          ///< "user", "assistant" or "tool"
    QString markdown;
    QString copyContent;   ///< if non-null, the copy button copies this instead of markdown
    bool accepted = false;     ///< change proposals
    bool rejected = false;
    bool isApproval = false;   ///< this entry proposes a document change (diff)
    QString diff;              ///< the unified diff of an approval entry (C++ addition: Java kept it in markdown)

    // Tool cards (role == "tool")
    QString toolName;
    QString argsDisplay;
    ToolState toolState = ToolState::Pending;
    QString toolResult;

    bool isTool() const { return role == QLatin1String("tool"); }
};

}  // namespace aichat
