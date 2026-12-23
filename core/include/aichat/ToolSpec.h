#pragma once
// (c) 2026 Glowing Cat Software
#include <QJsonObject>
#include <QString>

namespace aichat {

/// A tool definition sent to the model. Port of AgentTools.ToolSpec.
struct ToolSpec {
    QString name;
    QString description;
    QJsonObject parameters;   // JSON Schema object
    bool needsApproval = false;
};

}  // namespace aichat
