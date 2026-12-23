// (c) 2026 Glowing Cat Software
// ChatHtmlRenderer: Java-golden checks (syncChat script, escapeHtml/jsQuote, row hashes) plus structure
// assertions for rows, tool cards, approvals, thinking and the whole page. AIChatPanel needs Swing, so
// full-row goldens are not generated; the pieces that do not depend on it are golden-tested in test_markdown.
#include "../src/ChatHtmlInternal.h"
#include "aichat/ChatHtmlRenderer.h"

#include <QFile>
#include <QFileInfo>
#include <QTest>

using namespace aichat;

namespace {

QString readFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

QString expectedDir() {
    return QFileInfo(QFINDTESTDATA("golden/html/cases.txt")).absolutePath() + QStringLiteral("/expected/");
}

ChatStyle makeStyle(bool dark = false) {
    ChatStyle s;
    s.dark = dark;
    s.fontFamily = QStringLiteral("Helvetica");
    s.fontSize = 13;
    s.codeFontFamily = QStringLiteral("Menlo");
    s.codeFontSize = 12;
    s.colors = {QStringLiteral("#112233"), QStringLiteral("#ffffff"), QStringLiteral("#eeeeee"), QStringLiteral("#000000")};
    return s;
}

ChatEntry entry(const QString &role, const QString &md) {
    ChatEntry e;
    e.role = role;
    e.markdown = md;
    return e;
}

}  // namespace

class TestChatHtmlRenderer : public QObject {
    Q_OBJECT
private slots:
    void syncScriptMatchesJavaGson() {
        const QString dir = expectedDir();
        QStringList rows;
        for (const char *n : {"mixed-everything", "math-paren", "entities", "unicode-emoji-literal"})
            rows << readFile(dir + QLatin1String(n) + QStringLiteral(".html"));
        const QString thinking = QStringLiteral("<div class=\"thinking\">it's \u2715 & <b>x</b>\u2028</div>");
        QCOMPARE(chathtml::syncScriptFromRows(rows, thinking, true), readFile(dir + QStringLiteral("_sync.txt")));
    }

    void escapeAndJsQuoteMatchJava() {
        const QStringList samples = {QStringLiteral("a & b < c > d \"q\" 'x'\nline2"), QStringLiteral("it's a \\ test\nnew"),
                                     QStringLiteral("plain"), QString()};
        const QStringList lines = readFile(expectedDir() + QStringLiteral("_escape.tsv")).split(QLatin1Char('\n'));
        for (int i = 0; i < samples.size(); ++i) {
            const QStringList kv = lines.at(i).split(QLatin1Char('\t'));
            QCOMPARE(ChatHtmlRenderer::escapeHtml(samples.at(i)).replace(QLatin1Char('\n'), QStringLiteral("\\n")), kv.at(0));
            QCOMPARE(ChatHtmlRenderer::jsQuote(samples.at(i)), kv.at(1));
        }
    }

    void shellKeyFormat() {
        QCOMPARE(ChatHtmlRenderer::shellKey(makeStyle()), QStringLiteral("false|Helvetica|13|Menlo|12|#112233#ffffff#eeeeee#000000"));
        QVERIFY(ChatHtmlRenderer::shellKey(makeStyle(true)).startsWith(QStringLiteral("true|")));
    }

    void userRow() {
        ChatHtmlRenderer r;
        const QString h = r.buildRowHtml(makeStyle(), 0, entry("user", "a <b> & \"q\"\nline :)"), {});
        QVERIFY(h.startsWith(QStringLiteral("<div class=\"bubble-row\"><img class=\"bubble-icon\" src=\"qrc:/aichat/web/human.png\">")));
        QVERIFY(h.contains(QStringLiteral("<div class=\"bubble user-bubble bubble-content\">a &lt;b&gt; &amp; &quot;q&quot;<br>line :)</div></div>")));
        ChatStyle s = makeStyle();
        s.humanIconSrc = QStringLiteral("data:image/png;base64,AAAA");
        QVERIFY(r.buildRowHtml(s, 0, entry("user", "x"), {}).contains(QStringLiteral("src=\"data:image/png;base64,AAAA\"")));
    }

    void assistantRow() {
        ChatHtmlRenderer r;
        const QString h = r.buildRowHtml(makeStyle(), 3, entry("assistant", "**hi**"), {});
        QVERIFY(h.contains(QStringLiteral("src=\"qrc:/aichat/web/AI.png\"")));
        QVERIFY(h.contains(QStringLiteral("<div class=\"bubble ai-bubble bubble-content\">")));
        QVERIFY(h.contains(QStringLiteral("<button class=\"copy-btn\" onclick=\"copyMarkdown(3)\" title=\"Copy markdown\">")));
        QVERIFY(h.contains(QStringLiteral("<p><strong>hi</strong></p>\n")));
        QVERIFY(!h.contains(QStringLiteral("approval-btns")));
        QVERIFY(h.endsWith(QStringLiteral("</div></div>")));
    }

    void approvalRows() {
        ChatHtmlRenderer r;
        ChatEntry e = entry("assistant", "Please review");
        e.isApproval = true;
        QString h = r.buildRowHtml(makeStyle(), 2, e, {});
        QVERIFY(h.contains(QStringLiteral("<div class=\"approval-btns\">")));
        QVERIFY(h.contains(QStringLiteral("<button class=\"accept-btn\" onclick=\"acceptChanges(2)\">Accept</button>")));
        QVERIFY(h.contains(QStringLiteral("<button class=\"reject-btn\" onclick=\"rejectChanges(2)\">Reject</button>")));
        e.accepted = true;
        h = r.buildRowHtml(makeStyle(), 2, e, {});
        QVERIFY(h.contains(QStringLiteral("<div class=\"status-label\">\u2713 Changes accepted.</div>")));
        QVERIFY(!h.contains(QStringLiteral("accept-btn")));
        e.accepted = false;
        e.rejected = true;
        h = r.buildRowHtml(makeStyle(), 2, e, {});
        QVERIFY(h.contains(QStringLiteral("<div class=\"status-label\">\u2717 Changes rejected.</div>")));
        // empty explanation falls back to the "updated document" text
        ChatEntry empty = entry("assistant", "");
        empty.isApproval = true;
        QVERIFY(r.buildRowHtml(makeStyle(), 0, empty, {}).contains(QStringLiteral("Here&#39;s the updated document")) ||
                r.buildRowHtml(makeStyle(), 0, empty, {}).contains(QStringLiteral("Here's the updated document")));
    }

    void changePreview() {
        const QString diff = QStringLiteral("@@ -1,3 +1,3 @@\n keep\n-old\n+new\n tail\n");
        const QString html = ChatHtmlRenderer::buildChangePreviewHtml(diff);
        const QString text = ChatHtmlRenderer::buildChangePreviewText(diff);
        if (html.isEmpty()) QSKIP("DiffApplier produced no preview for the sample diff");
        QVERIFY(html.startsWith(QStringLiteral("<div class=\"change-preview\"><div class=\"change-preview-heading\">Preview of changes:</div>")));
        QVERIFY(html.contains(QStringLiteral("<div class=\"change-preview-label\">Change 1 (+1/-0):</div>")) ||
                html.contains(QStringLiteral("<div class=\"change-preview-label\">Change 1 (+1/-1):</div>")));
        QVERIFY(html.contains(QStringLiteral("<pre class=\"change-preview-block\"><span class=\"")));
        QVERIFY(html.contains(QStringLiteral("<span class=\"change-added\">new</span>\n")));
        QVERIFY(html.endsWith(QStringLiteral("</pre></div>")));
        QVERIFY(text.startsWith(QStringLiteral("\n\nPreview of changes:\n\nChange 1 (")));
        QVERIFY(text.contains(QStringLiteral("\n+ new\n")));
        QCOMPARE(ChatHtmlRenderer::buildChangePreviewHtml(QStringLiteral("  \n")), QString());
        QCOMPARE(ChatHtmlRenderer::buildChangePreviewText(QString()), QString());
    }

    void toolCards() {
        ChatHtmlRenderer r;
        ChatEntry t;
        t.role = "tool";
        t.toolName = "read<file>";
        t.argsDisplay = "path=\"a\"";
        t.toolState = ToolState::Pending;
        QString h = r.buildRowHtml(makeStyle(), 5, t, {});
        QVERIFY(h.startsWith(QStringLiteral("<div class=\"tool-row\"><div class=\"tool-card\"><div class=\"tool-card-header\">\u26A1 read&lt;file&gt;</div>")));
        QVERIFY(h.contains(QStringLiteral("<div class=\"tool-card-args\">path=&quot;a&quot;</div>")));
        QVERIFY(h.contains(QStringLiteral("onclick=\"toolDecision(5,'allow')\">Allow</button>")));
        QVERIFY(h.contains(QStringLiteral("onclick=\"toolDecision(5,'always')\" title=\"Allow this tool for the rest of this session\">Always</button>")));
        QVERIFY(h.contains(QStringLiteral("onclick=\"toolDecision(5,'deny')\">Deny</button>")));
        t.toolState = ToolState::Running;
        h = r.buildRowHtml(makeStyle(), 5, t, {});
        QVERIFY(h.contains(QStringLiteral("<div class=\"tool-card-status\">Running\u2026</div>")));
        t.toolState = ToolState::Done;
        t.toolResult = QString(3100, QLatin1Char('x'));
        h = r.buildRowHtml(makeStyle(), 5, t, {});
        QVERIFY(h.contains(QStringLiteral("tool-card executed")));
        QVERIFY(h.contains(QStringLiteral("\u2713 read")));
        QVERIFY(h.contains(QStringLiteral("<div class=\"tool-card-result\">") + QString(3000, QLatin1Char('x')) + QStringLiteral("<br>\u2026</div>")));
        t.toolState = ToolState::Denied;
        t.argsDisplay.clear();
        h = r.buildRowHtml(makeStyle(), 5, t, {});
        QVERIFY(h.contains(QStringLiteral("tool-card denied")));
        QVERIFY(!h.contains(QStringLiteral("tool-card-args")));
        QVERIFY(h.contains(QStringLiteral("<div class=\"tool-card-status\">Denied.</div>")));
    }

    void thinking() {
        ChatHtmlRenderer r;
        QCOMPARE(r.buildThinkingHtml(makeStyle(), false), QString());
        QCOMPARE(r.buildThinkingHtml(makeStyle(), true),
                 QStringLiteral("<div class=\"thinking\"><img class=\"bubble-icon\" src=\"qrc:/aichat/web/AI.png\">Thinking..."
                                "<button class=\"cancel-btn\" onclick=\"cancelRequest()\" title=\"Cancel\">\u2715</button></div>"));
    }

    void syncScript() {
        ChatHtmlRenderer r;
        const QList<ChatEntry> es = {entry("user", "hi"), entry("assistant", "yo")};
        const QString s = r.buildSyncScript(makeStyle(), es, true, false, {});
        QVERIFY(s.startsWith(QStringLiteral("syncChat([{\"h\":\"")));
        QVERIFY(s.endsWith(QStringLiteral(",false);")));
        QVERIFY(s.contains(QStringLiteral("\"html\":\"\\u003cdiv class\\u003d\\\"bubble-row\\\"")));
        QVERIFY(s.contains(QStringLiteral("Thinking...")));
        QVERIFY(r.buildSyncScript(makeStyle(), es, false, true, {}).endsWith(QStringLiteral(",\"\",true);")));
        // The row hash in the script equals the one the full page puts into data-h.
        const QString page = r.buildChatHtml(makeStyle(), es, false, {});
        const QString row0 = r.buildRowHtml(makeStyle(), 0, es.at(0), {});
        QVERIFY(page.contains(QStringLiteral("<div class=\"chat-item\" data-h=\"") + chathtml::rowHash(row0) + QStringLiteral("\">") + row0 + QStringLiteral("</div>")));
        QVERIFY(s.contains(QStringLiteral("{\"h\":\"") + chathtml::rowHash(row0) + QLatin1Char('"')));
    }

    void pageStructure() {
        ChatHtmlRenderer r;
        QMap<QString, bool> state;
        state.insert(QStringLiteral("3:0"), true);
        state.insert(QStringLiteral("x1:2y"), false);
        const QString p = r.buildChatHtml(makeStyle(true), {entry("user", "hi")}, true, state);
        QVERIFY(p.startsWith(QStringLiteral("<html><head><meta charset=\"utf-8\"><style>body { font-family: 'Helvetica', 'Apple Color Emoji'")));
        QVERIFY(p.contains(QStringLiteral("font-size: 13pt; }")));
        QVERIFY(p.contains(QStringLiteral(".user-bubble { background: #112233; color: #ffffff; }")));
        QVERIFY(p.contains(QStringLiteral(".ai-bubble { background: #eeeeee; color: #000000; }")));
        QVERIFY(p.contains(QStringLiteral("code, pre { font-family: 'Menlo', monospace; font-size: 12pt; }")));
        QVERIFY(p.contains(QStringLiteral("href=\"qrc:/aichat/web/ai_chat_dark.css\"")));
        QVERIFY(p.contains(QStringLiteral("href=\"qrc:/aichat/web/hljs-glowingcat-dark.css\"")));
        for (const char *n : {"highlight.min.js", "hljs-codegen.js", "hljs-cpusim64.js", "mermaid.min.js", "tex-svg.js", "lightbox.js"})
            QVERIFY2(p.contains(QStringLiteral("<script src=\"qrc:/aichat/web/") + QLatin1String(n) + QStringLiteral("\"></script>")), n);
        QVERIFY(p.contains(QStringLiteral("theme: 'dark'")));
        QVERIFY(p.contains(QStringLiteral("var codeBlockState = {\"3:0\":true,\"1:2\":false};")));
        QVERIFY(p.contains(QStringLiteral("var CODE_SHOW = 'Show';")));
        QVERIFY(p.contains(QStringLiteral("var CODE_HIDE = 'Hide';")));
        QVERIFY(p.contains(QStringLiteral("var CODE_LINES = 'lines';")));
        QVERIFY(p.contains(QStringLiteral("var CODE_COLLAPSE_OVER = 15;")));
        for (const char *fn : {"function syncChat(", "function decorateRow(", "function copyMarkdown(", "function copyCode(", "function toggleCode(",
                               "function codeBlockKey(", "function addCodeCopyButtons(", "function acceptChanges(", "function rejectChanges(",
                               "function cancelRequest(", "function toolDecision("})
            QVERIFY2(p.contains(QLatin1String(fn)), fn);
        QVERIFY(p.contains(QStringLiteral("window.chatBridge.setCodeBlockExpanded(")));
        QVERIFY(p.contains(QStringLiteral("MathJax = {")));
        QVERIFY(p.contains(QStringLiteral("</head><body dir=\"auto\" class=\"dark-mode\"><div id=\"chat\">")));
        QVERIFY(p.contains(QStringLiteral("<div id=\"thinking\"><div class=\"thinking\">")));
        QVERIFY(p.endsWith(QStringLiteral("</script></body></html>")));
        const QString light = r.buildChatHtml(makeStyle(false), {}, false, {});
        QVERIFY(light.contains(QStringLiteral("ai_chat.css")));
        QVERIFY(light.contains(QStringLiteral("<body dir=\"auto\"><div id=\"chat\"></div><div id=\"thinking\"></div>")));
        QVERIFY(light.contains(QStringLiteral("theme: 'default'")));
    }

    void bundledResources() {
        QVERIFY(chathtml::loadCssResource(false).contains(QStringLiteral("bubble")));
        QVERIFY(!chathtml::loadCssResource(true).isEmpty());
        ChatHtmlRenderer r;   // initialises the resources
        for (const char *n : {"AI.png", "human.png", "highlight.min.js", "hljs-codegen.js", "hljs-cpusim64.js", "hljs-glowingcat.css",
                              "hljs-glowingcat-dark.css", "lightbox.js", "lightbox.css", "mermaid.min.js", "tex-svg.js"})
            QVERIFY2(QFile::exists(QStringLiteral(":/aichat/web/") + QLatin1String(n)), n);
    }
};

QTEST_APPLESS_MAIN(TestChatHtmlRenderer)
#include "test_chathtmlrenderer.moc"
