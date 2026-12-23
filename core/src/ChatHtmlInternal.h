// (c) 2026 Glowing Cat Software
// Private helpers of ChatHtmlRenderer (exposed to the unit tests via a relative include).
#pragma once

#include <QString>
#include <QStringList>

namespace aichat {
namespace chathtml {

/// Java: AIChatPanel.renderMarkdownToHtml (math delimiter conversion, MarkdownExtras, CommonMark+GFM, emoji images).
QString renderMarkdownToHtml(const QString &markdown);

/// CommonMark + GFM (tables, strikethrough, task lists, autolink) through cmark-gfm, followed by
/// the documented normalisation pass that makes the output match commonmark-java 0.24.0.
QString commonMarkToHtml(const QString &markdown);

/// Task-list placeholder left by the AST pass: kTaskStart, 'x' or ' ', kTaskEnd (see ChatHtmlNormalize.cpp).
constexpr char16_t kTaskStart = 0xE010;
constexpr char16_t kTaskEnd = 0xE011;

/// The normalisation pass alone (cmark-gfm HTML in, commonmark-java style HTML out).
QString normalizeCmarkHtml(const QString &html);

/// Java: AIChatPanel.rowHash: Integer.toHexString(String.hashCode()) + "-" + length.
QString rowHash(const QString &rowHtml);

/// The syncChat(...) call for already-built row HTML (Gson-compatible JSON, as AIChatPanel.buildSyncScript).
QString syncScriptFromRows(const QStringList &rows, const QString &thinkingHtml, bool force);

/// Java: AIChatPanel.loadCssResource, from qrc:/aichat/web.
QString loadCssResource(bool dark);

}  // namespace chathtml
}  // namespace aichat
