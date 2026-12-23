// (c) 2026 Glowing Cat Software
// Port of the HTML building parts of AIChatPanel.java (buildChatHtml, buildRowHtml, buildToolCardHtml,
// buildThinkingHtml, buildSyncScript, buildChangePreviewHtml/Text, rowHash, codeBlockStateJson, jsQuote,
// escapeHtml, loadCssResource). Differences from Java: scripts and static CSS are referenced from
// qrc:/aichat/web/ instead of being inlined; the bridge object may be named chatBridge (Java) or javaBridge.
#include "aichat/ChatHtmlRenderer.h"

#include "ChatHtmlInternal.h"
#include "aichat/DiffApplier.h"
#include "aichat/EmojiReplacer.h"

#include <QFile>

static void initChatWebResources() { Q_INIT_RESOURCE(chatweb); }

namespace aichat {

namespace {

// ---- UI strings: AIChatMessages.properties (English), kept in one place for later i18n ----
struct Messages {
    static QString thinking() { return QStringLiteral("Thinking..."); }
    static QString cancel() { return QStringLiteral("Cancel"); }
    static QString codeShow() { return QStringLiteral("Show"); }
    static QString codeHide() { return QStringLiteral("Hide"); }
    static QString codeLines() { return QStringLiteral("lines"); }
    static QString proposedChanges() { return QStringLiteral("Here are the proposed changes. Review and accept or reject."); }
    static QString updatedDocument() { return QStringLiteral("Here's the updated document. Review and accept or reject the changes."); }
    static QString previewHeading() { return QStringLiteral("Preview of changes:"); }
    static QString previewChangeLabel(int n, int added, int removed) {
        return QStringLiteral("Change %1 (+%2/-%3):").arg(n).arg(added).arg(removed);
    }
    static QString toolAllow() { return QStringLiteral("Allow"); }
    static QString toolAlways() { return QStringLiteral("Always"); }
    static QString toolAlwaysTip() { return QStringLiteral("Allow this tool for the rest of this session"); }
    static QString toolDeny() { return QStringLiteral("Deny"); }
    static QString toolRunning() { return QStringLiteral("Running\u2026"); }
    static QString toolDenied() { return QStringLiteral("Denied."); }
    // Literal strings in AIChatPanel's HTML (not in the properties file).
    static QString copyMarkdownTitle() { return QStringLiteral("Copy markdown"); }
    static QString copyCodeTitle() { return QStringLiteral("Copy code"); }
    static QString accept() { return QStringLiteral("Accept"); }
    static QString reject() { return QStringLiteral("Reject"); }
    static QString changesAccepted() { return QStringLiteral("\u2713 Changes accepted."); }
    static QString changesRejected() { return QStringLiteral("\u2717 Changes rejected."); }
};

const char *const kWebBase = "qrc:/aichat/web/";

QString web(const char *name) { return QLatin1String(kWebBase) + QLatin1String(name); }

QString humanIcon(const ChatStyle &s) { return s.humanIconSrc.isEmpty() ? web("human.png") : s.humanIconSrc; }
QString aiIcon(const ChatStyle &s) { return s.aiIconSrc.isEmpty() ? web("AI.png") : s.aiIconSrc; }

const QString kCopyIcon = QStringLiteral(
    "<svg width=\"14\" height=\"14\" viewBox=\"0 0 16 16\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"1.5\">"
    "<rect x=\"5\" y=\"5\" width=\"9\" height=\"9\" rx=\"1.5\"/><path d=\"M3 11V2.5A1.5 1.5 0 0 1 4.5 1H11\"/></svg>");

// Gson (default, HTML-safe) string literal, as produced by GSON.toJson(String).
QString gsonString(const QString &s) {
    QString out;
    out.reserve(s.size() + 2);
    out += QLatin1Char('"');
    for (const QChar qc : s) {
        const ushort c = qc.unicode();
        switch (c) {
        case '"': out += QStringLiteral("\\\""); break;
        case '\\': out += QStringLiteral("\\\\"); break;
        case '\b': out += QStringLiteral("\\b"); break;
        case '\f': out += QStringLiteral("\\f"); break;
        case '\n': out += QStringLiteral("\\n"); break;
        case '\r': out += QStringLiteral("\\r"); break;
        case '\t': out += QStringLiteral("\\t"); break;
        case '<': case '>': case '&': case '=': case '\'':
        case 0x2028: case 0x2029:
            out += QStringLiteral("\\u") + QString::number(c, 16).rightJustified(4, QLatin1Char('0'));
            break;
        default:
            if (c < 0x20) out += QStringLiteral("\\u") + QString::number(c, 16).rightJustified(4, QLatin1Char('0'));
            else out += qc;
        }
    }
    out += QLatin1Char('"');
    return out;
}

QString toolCardHtml(int index, const ChatEntry &tm) {
    QString cls;
    QString icon = QStringLiteral("\u26A1");
    switch (tm.toolState) {
    case ToolState::Done: cls = QStringLiteral(" executed"); icon = QStringLiteral("\u2713"); break;
    case ToolState::Denied: cls = QStringLiteral(" denied"); icon = QStringLiteral("\u2717"); break;
    default: break;
    }
    QString h;
    h += QStringLiteral("<div class=\"tool-row\"><div class=\"tool-card") + cls + QStringLiteral("\">");
    h += QStringLiteral("<div class=\"tool-card-header\">") + icon + QLatin1Char(' ') + ChatHtmlRenderer::escapeHtml(tm.toolName)
         + QStringLiteral("</div>");
    if (!tm.argsDisplay.isEmpty()) {
        h += QStringLiteral("<div class=\"tool-card-args\">") + ChatHtmlRenderer::escapeHtml(tm.argsDisplay) + QStringLiteral("</div>");
    }
    const QString idx = QString::number(index);
    switch (tm.toolState) {
    case ToolState::Pending:
        h += QStringLiteral("<div class=\"tool-card-btns\">");
        h += QStringLiteral("<button class=\"tool-allow-btn\" onclick=\"toolDecision(") + idx + QStringLiteral(",'allow')\">")
             + ChatHtmlRenderer::escapeHtml(Messages::toolAllow()) + QStringLiteral("</button>");
        h += QStringLiteral("<button class=\"tool-always-btn\" onclick=\"toolDecision(") + idx + QStringLiteral(",'always')\" title=\"")
             + ChatHtmlRenderer::escapeHtml(Messages::toolAlwaysTip()) + QStringLiteral("\">")
             + ChatHtmlRenderer::escapeHtml(Messages::toolAlways()) + QStringLiteral("</button>");
        h += QStringLiteral("<button class=\"tool-deny-btn\" onclick=\"toolDecision(") + idx + QStringLiteral(",'deny')\">")
             + ChatHtmlRenderer::escapeHtml(Messages::toolDeny()) + QStringLiteral("</button>");
        h += QStringLiteral("</div>");
        break;
    case ToolState::Running:
        h += QStringLiteral("<div class=\"tool-card-status\">") + ChatHtmlRenderer::escapeHtml(Messages::toolRunning())
             + QStringLiteral("</div>");
        break;
    case ToolState::Done: {
        QString r = tm.toolResult;
        if (r.size() > 3000) r = r.left(3000) + QStringLiteral("\n\u2026");
        h += QStringLiteral("<div class=\"tool-card-result\">") + ChatHtmlRenderer::escapeHtml(r) + QStringLiteral("</div>");
        break;
    }
    case ToolState::Denied:
        h += QStringLiteral("<div class=\"tool-card-status\">") + ChatHtmlRenderer::escapeHtml(Messages::toolDenied())
             + QStringLiteral("</div>");
        break;
    }
    h += QStringLiteral("</div></div>");
    return h;
}

QString codeBlockStateJson(const QMap<QString, bool> &expanded) {
    QString sb = QStringLiteral("{");
    bool first = true;
    for (auto it = expanded.cbegin(); it != expanded.cend(); ++it) {
        if (!first) sb += QLatin1Char(',');
        first = false;
        QString key;
        for (const QChar c : it.key()) {
            if ((c >= QLatin1Char('0') && c <= QLatin1Char('9')) || c == QLatin1Char(':')) key += c;   // replaceAll("[^0-9:]", "")
        }
        sb += QLatin1Char('"') + key + QStringLiteral("\":") + (it.value() ? QStringLiteral("true") : QStringLiteral("false"));
    }
    return sb + QLatin1Char('}');
}

// The page's functions. Java text with its Java string escapes resolved. Split into pieces
// because MSVC limits the length of a single string literal.
const char *const kPageJs1 = R"JSX(
document.addEventListener('click', function(e) {
  var a = e.target.closest('a');
  if(a && a.href && (a.href.startsWith('http://') || a.href.startsWith('https://'))) {
    e.preventDefault();
    if(window.chatBridge) window.chatBridge.openLink(a.href);
  }
});
function acceptChanges(idx) { if(window.chatBridge) window.chatBridge.acceptChanges(idx); }
function rejectChanges(idx) { if(window.chatBridge) window.chatBridge.rejectChanges(idx); }
function cancelRequest() { if(window.chatBridge) window.chatBridge.cancelRequest(); }
function toolDecision(idx, d) { if(window.chatBridge) window.chatBridge.toolDecision(idx, d); }
function decorateRow(el) {
  if(window.mermaid){ var nodes=[]; el.querySelectorAll('pre code.language-mermaid').forEach(function(c){
    var pre=c.parentElement; var div=document.createElement('div'); div.className='mermaid'; div.textContent=c.textContent;
    pre.parentElement.replaceChild(div,pre); nodes.push(div); });
    if(nodes.length){ try { mermaid.run({nodes: nodes}); } catch(e) {} } }
  if(window.hljs){ el.querySelectorAll('pre code').forEach(function(c){ try { hljs.highlightElement(c); } catch(e) {} }); }
  if(window.MathJax && MathJax.typesetPromise){ try { MathJax.typesetPromise([el]); } catch(e) {} }
  if(typeof addCodeCopyButtons==='function') addCodeCopyButtons();
}
function syncChat(rows, thinking, force) {
  var chat=document.getElementById('chat'); if(!chat) return;
  var doc=document.documentElement;
  var nearBottom=(window.innerHeight+window.pageYOffset)>=(doc.scrollHeight-60);
  for(var i=0;i<rows.length;i++){
    var el=chat.children[i];
    if(el && el.getAttribute('data-h')===rows[i].h) continue;
    var nu=document.createElement('div'); nu.className='chat-item'; nu.setAttribute('data-h', rows[i].h); nu.innerHTML=rows[i].html;
    if(el) chat.replaceChild(nu, el); else chat.appendChild(nu);
    decorateRow(nu);
  }
  while(chat.children.length>rows.length) chat.removeChild(chat.lastElementChild);
  var th=document.getElementById('thinking');
  if(th && th.getAttribute('data-t')!==thinking){ th.innerHTML=thinking; th.setAttribute('data-t', thinking); }
  if(nearBottom||force){ window.scrollTo(0, doc.scrollHeight);
    setTimeout(function(){ window.scrollTo(0, document.documentElement.scrollHeight); }, 400); }
}
function copyMarkdown(idx) {
  if(window.chatBridge) window.chatBridge.copyMarkdown(idx);
  var btn = event.currentTarget;
  btn.innerHTML = '<svg width="14" height="14" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 8.5L6.5 12L13 4"/></svg>';
}
)JSX";

const char *const kPageJs2 = R"JSX(
function copyCode(btn) {
  var wrap = btn.closest('.code-block');
  if(!wrap) return;
  var code = wrap.querySelector('pre');
  var text = code ? (code.innerText || code.textContent || '') : '';
  if(window.chatBridge) window.chatBridge.copyText(text);
  btn.innerHTML = '<svg width="13" height="13" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 8.5L6.5 12L13 4"/></svg>';
  setTimeout(function(){ btn.innerHTML = '<svg width="13" height="13" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5"><rect x="5" y="5" width="9" height="9" rx="1.5"/><path d="M3 11V2.5A1.5 1.5 0 0 1 4.5 1H11"/></svg>'; }, 1200);
}
function toggleCode(btn) {
  var wrap = btn.closest('.code-block');
  if(!wrap) return;
  var collapsed = wrap.classList.toggle('collapsed');
  btn.textContent = collapsed ? CODE_SHOW : CODE_HIDE;
  codeBlockState[wrap.getAttribute('data-key')] = !collapsed;
  if(window.chatBridge) window.chatBridge.setCodeBlockExpanded(wrap.getAttribute('data-key'), !collapsed);
}
function codeBlockKey(pre) {
  var row = pre.closest('.bubble-row');
  var r = Array.prototype.indexOf.call(document.querySelectorAll('.bubble-row'), row);
  var b = row ? Array.prototype.indexOf.call(row.querySelectorAll('pre'), pre) : 0;
  return r + ':' + b;
}
function addCodeCopyButtons() {
  document.querySelectorAll('pre').forEach(function(pre) {
    if(pre.classList.contains('change-preview-block')) return;
    if(pre.parentElement && pre.parentElement.classList.contains('code-block')) return;
    var key = codeBlockKey(pre);
    var lines = (pre.textContent || '').replace(/\n$/, '').split('\n').length;
    var expanded = (key in codeBlockState) ? codeBlockState[key] : lines <= CODE_COLLAPSE_OVER;
    var wrap = document.createElement('div');
    wrap.className = 'code-block' + (expanded ? '' : ' collapsed');
    wrap.setAttribute('data-key', key);
    pre.parentNode.insertBefore(wrap, pre);
    var bar = document.createElement('div');
    bar.className = 'code-toolbar';
    var toggle = document.createElement('button');
    toggle.className = 'code-toggle-btn';
    toggle.setAttribute('onclick', 'toggleCode(this)');
    toggle.textContent = expanded ? CODE_HIDE : CODE_SHOW;
    var count = document.createElement('span');
    count.className = 'code-line-count';
    count.textContent = lines + ' ' + CODE_LINES;
    bar.appendChild(toggle);
    bar.appendChild(count);
    wrap.appendChild(bar);
    wrap.appendChild(pre);
    var btn = document.createElement('button');
    btn.className = 'code-copy-btn';
    btn.title = 'Copy code';
    btn.setAttribute('onclick', 'copyCode(this)');
    btn.innerHTML = '<svg width="13" height="13" viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5"><rect x="5" y="5" width="9" height="9" rx="1.5"/><path d="M3 11V2.5A1.5 1.5 0 0 1 4.5 1H11"/></svg>';
    wrap.appendChild(btn);
  });
}
document.addEventListener('DOMContentLoaded', function() {
  if(window.mermaid){document.querySelectorAll('pre code.language-mermaid').forEach(function(el){
    var pre=el.parentElement;var div=document.createElement('div');
    div.className='mermaid';div.textContent=el.textContent;
    pre.parentElement.replaceChild(div,pre);});
  mermaid.run();}
  if(window.hljs){hljs.highlightAll();}
  addCodeCopyButtons();
});
)JSX";

const char *const kOnloadJs = R"JSX(window.onload = function() { window.scrollTo(0, document.body.scrollHeight); 
if(window.MathJax && MathJax.typesetPromise) MathJax.typesetPromise();
if(window.mermaid){document.querySelectorAll('pre code.language-mermaid').forEach(function(el){
var pre=el.parentElement;var div=document.createElement('div');
div.className='mermaid';div.textContent=el.textContent;
pre.parentElement.replaceChild(div,pre);});
mermaid.run();}
if(typeof addCodeCopyButtons==='function') addCodeCopyButtons();
};)JSX";

// Lets the page code (written for the Java host's `chatBridge`) use a bridge published as `javaBridge`.
const char *const kBridgeShim = R"JSX((function(){var cb;Object.defineProperty(window,'chatBridge',{configurable:true,get:function(){return cb||window.javaBridge;},set:function(v){cb=v;}});})();)JSX";

}  // namespace

namespace chathtml {

QString loadCssResource(bool dark) {
    initChatWebResources();
    QFile f(dark ? QStringLiteral(":/aichat/web/ai_chat_dark.css") : QStringLiteral(":/aichat/web/ai_chat.css"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

QString syncScriptFromRows(const QStringList &rowHtml, const QString &thinkingHtml, bool force) {
    QString rows = QStringLiteral("[");
    for (int i = 0; i < rowHtml.size(); ++i) {
        if (i > 0) rows += QLatin1Char(',');
        rows += QStringLiteral("{\"h\":") + gsonString(rowHash(rowHtml.at(i))) + QStringLiteral(",\"html\":") + gsonString(rowHtml.at(i))
                + QLatin1Char('}');
    }
    rows += QLatin1Char(']');
    return QStringLiteral("syncChat(") + rows + QLatin1Char(',') + gsonString(thinkingHtml) + QLatin1Char(',')
           + (force ? QStringLiteral("true") : QStringLiteral("false")) + QStringLiteral(");");
}

}  // namespace chathtml

ChatHtmlRenderer::ChatHtmlRenderer() { initChatWebResources(); }

QString ChatHtmlRenderer::renderMarkdown(const QString &markdown) const { return chathtml::renderMarkdownToHtml(markdown); }

QString ChatHtmlRenderer::shellKey(const ChatStyle &s) {
    return QString::fromLatin1(s.dark ? "true" : "false") + QLatin1Char('|') + s.fontFamily + QLatin1Char('|') + QString::number(s.fontSize)
           + QLatin1Char('|') + s.codeFontFamily + QLatin1Char('|') + QString::number(s.codeFontSize) + QLatin1Char('|')
           + s.colors.userPromptColor + s.colors.userTextColor + s.colors.aiResponseColor + s.colors.aiTextColor;
}

QString ChatHtmlRenderer::buildRowHtml(const ChatStyle &style, int i, const ChatEntry &msg, const QMap<QString, bool> &) const {
    QString h;
    if (msg.isTool()) {
        h += toolCardHtml(i, msg);
    } else if (msg.role == QLatin1String("user")) {
        h += QStringLiteral("<div class=\"bubble-row\">");
        h += QStringLiteral("<img class=\"bubble-icon\" src=\"") + humanIcon(style) + QStringLiteral("\">");
        h += QStringLiteral("<div class=\"bubble user-bubble bubble-content\">");
        h += EmojiReplacer::replaceEmoji(escapeHtml(msg.markdown));
        h += QStringLiteral("</div></div>");
    } else {
        QString rendered;
        if (msg.isApproval) {
            const QString explanationMd = msg.markdown.isEmpty() ? Messages::updatedDocument() : msg.markdown;
            rendered = renderMarkdown(explanationMd);
            if (!msg.diff.isNull()) rendered += buildChangePreviewHtml(msg.diff);
        } else {
            rendered = renderMarkdown(msg.markdown);
        }
        const QString idx = QString::number(i);
        h += QStringLiteral("<div class=\"bubble-row\">");
        h += QStringLiteral("<img class=\"bubble-icon\" src=\"") + aiIcon(style) + QStringLiteral("\">");
        h += QStringLiteral("<div class=\"bubble ai-bubble bubble-content\">");
        h += QStringLiteral("<button class=\"copy-btn\" onclick=\"copyMarkdown(") + idx + QStringLiteral(")\" title=\"")
             + Messages::copyMarkdownTitle() + QStringLiteral("\">") + kCopyIcon + QStringLiteral("</button>");
        h += rendered;
        if (msg.isApproval) {
            if (msg.accepted) {
                h += QStringLiteral("<div class=\"status-label\">") + Messages::changesAccepted() + QStringLiteral("</div>");
            } else if (msg.rejected) {
                h += QStringLiteral("<div class=\"status-label\">") + Messages::changesRejected() + QStringLiteral("</div>");
            } else {
                h += QStringLiteral("<div class=\"approval-btns\">");
                h += QStringLiteral("<button class=\"accept-btn\" onclick=\"acceptChanges(") + idx + QStringLiteral(")\">")
                     + Messages::accept() + QStringLiteral("</button>");
                h += QStringLiteral("<button class=\"reject-btn\" onclick=\"rejectChanges(") + idx + QStringLiteral(")\">")
                     + Messages::reject() + QStringLiteral("</button>");
                h += QStringLiteral("</div>");
            }
        }
        h += QStringLiteral("</div></div>");
    }
    return h;
}

QString ChatHtmlRenderer::buildThinkingHtml(const ChatStyle &style, bool thinking) const {
    if (!thinking) return {};
    return QStringLiteral("<div class=\"thinking\"><img class=\"bubble-icon\" src=\"") + aiIcon(style) + QStringLiteral("\">")
           + Messages::thinking() + QStringLiteral("<button class=\"cancel-btn\" onclick=\"cancelRequest()\" title=\"")
           + Messages::cancel() + QStringLiteral("\">\u2715</button></div>");
}

QString ChatHtmlRenderer::buildSyncScript(const ChatStyle &style, const QList<ChatEntry> &entries, bool thinking, bool scrollToBottom,
                                          const QMap<QString, bool> &codeBlockExpanded) const {
    QStringList rows;
    for (int i = 0; i < entries.size(); ++i) rows.append(buildRowHtml(style, i, entries.at(i), codeBlockExpanded));
    return chathtml::syncScriptFromRows(rows, buildThinkingHtml(style, thinking), scrollToBottom);
}

QString ChatHtmlRenderer::buildChatHtml(const ChatStyle &style, const QList<ChatEntry> &entries, bool thinking,
                                        const QMap<QString, bool> &codeBlockExpanded) const {
    const QString fontSize = QString::number(style.fontSize);
    QString html;
    html.reserve(16384);
    html += QStringLiteral("<html><head><meta charset=\"utf-8\"><style>");
    // Dynamic styles that depend on preferences
    html += QStringLiteral("body { font-family: '") + style.fontFamily
            + QStringLiteral("', 'Apple Color Emoji', 'Segoe UI Emoji', 'Noto Color Emoji', sans-serif; ");
    html += QStringLiteral("font-size: ") + fontSize + QStringLiteral("pt; }");
    html += QStringLiteral("p, li, h1, h2, h3, h4, h5, h6, blockquote, td, th { unicode-bidi: plaintext; }");
    html += QStringLiteral(".user-bubble { background: ") + style.colors.userPromptColor + QStringLiteral("; color: ")
            + style.colors.userTextColor + QStringLiteral("; }");
    html += QStringLiteral(".ai-bubble { background: ") + style.colors.aiResponseColor + QStringLiteral("; color: ")
            + style.colors.aiTextColor + QStringLiteral("; }");
    html += QStringLiteral(".approval-btns button { font-size: ") + fontSize + QStringLiteral("pt; }");
    html += QStringLiteral("code, pre { font-family: '") + style.codeFontFamily + QStringLiteral("', monospace; ");
    html += QStringLiteral("font-size: ") + QString::number(style.codeFontSize) + QStringLiteral("pt; }");
    html += QStringLiteral("</style>");
    // Static styles (Java inlines them from the classpath)
    html += QStringLiteral("<link rel=\"stylesheet\" href=\"") + web(style.dark ? "ai_chat_dark.css" : "ai_chat.css") + QStringLiteral("\">");
    html += QStringLiteral("<script>") + QLatin1String(kBridgeShim) + QStringLiteral("</script>");
    html += QStringLiteral("<style>") + EmojiReplacer::emojiCss() + QStringLiteral("</style>");
    html += QStringLiteral("<script>") + EmojiReplacer::emojiFallbackScript() + QStringLiteral("</script>");
    html += QStringLiteral("<script>");
    html += QStringLiteral("MathJax = {");
    html += QStringLiteral("  tex: { inlineMath: [['\\\\(','\\\\)']], displayMath: [['$$','$$'], ['\\\\[','\\\\]']] },");
    html += QStringLiteral("  options: { skipHtmlTags: ['script','noscript','style','textarea','pre','code'] },");
    html += QStringLiteral("  svg: { fontCache: 'global' }");
    html += QStringLiteral("};");
    html += QStringLiteral("</script>");
    html += QStringLiteral("<link rel=\"stylesheet\" href=\"") + web(style.dark ? "hljs-glowingcat-dark.css" : "hljs-glowingcat.css")
            + QStringLiteral("\">");
    html += QStringLiteral("<script src=\"") + web("highlight.min.js") + QStringLiteral("\"></script>");
    html += QStringLiteral("<script src=\"") + web("hljs-codegen.js") + QStringLiteral("\"></script>");
    html += QStringLiteral("<script src=\"") + web("hljs-cpusim64.js") + QStringLiteral("\"></script>");
    html += QStringLiteral("<script src=\"") + web("mermaid.min.js") + QStringLiteral("\"></script>");
    html += QStringLiteral("<script>if(window.mermaid){mermaid.initialize({startOnLoad: false, theme: '")
            + (style.dark ? QStringLiteral("dark") : QStringLiteral("default")) + QStringLiteral("'});}</script>");
    html += QStringLiteral("<script src=\"") + web("tex-svg.js") + QStringLiteral("\"></script>");
    html += QStringLiteral("<script>");
    html += QStringLiteral("var codeBlockState = ") + codeBlockStateJson(codeBlockExpanded) + QStringLiteral(";");
    html += QStringLiteral("var CODE_SHOW = ") + jsQuote(Messages::codeShow()) + QStringLiteral(";");
    html += QStringLiteral("var CODE_HIDE = ") + jsQuote(Messages::codeHide()) + QStringLiteral(";");
    html += QStringLiteral("var CODE_LINES = ") + jsQuote(Messages::codeLines()) + QStringLiteral(";");
    html += QStringLiteral("var CODE_COLLAPSE_OVER = 15;");
    html += QLatin1String(kPageJs1);
    html += QLatin1String(kPageJs2);
    html += QStringLiteral("</script>");
    // Lightbox for images and Mermaid diagrams (right-click to enlarge)
    html += QStringLiteral("<link rel=\"stylesheet\" href=\"") + web("lightbox.css") + QStringLiteral("\">");
    html += QStringLiteral("<script src=\"") + web("lightbox.js") + QStringLiteral("\"></script>");
    html += QStringLiteral("</head><body dir=\"auto\"") + (style.dark ? QStringLiteral(" class=\"dark-mode\"") : QString())
            + QStringLiteral(">");

    // Each message is wrapped so later updates can replace it in place
    html += QStringLiteral("<div id=\"chat\">");
    for (int i = 0; i < entries.size(); ++i) {
        const QString row = buildRowHtml(style, i, entries.at(i), codeBlockExpanded);
        html += QStringLiteral("<div class=\"chat-item\" data-h=\"") + chathtml::rowHash(row) + QStringLiteral("\">") + row
                + QStringLiteral("</div>");
    }
    html += QStringLiteral("</div>");
    html += QStringLiteral("<div id=\"thinking\">") + buildThinkingHtml(style, thinking) + QStringLiteral("</div>");
    html += QStringLiteral("<script>") + QLatin1String(kOnloadJs) + QStringLiteral("</script>");
    html += QStringLiteral("</body></html>");
    return html;
}

QString ChatHtmlRenderer::buildChangePreviewHtml(const QString &diff) {
    if (diff.trimmed().isEmpty()) return {};
    QList<DiffApplier::ChangePreview> previews;
    try {
        previews = DiffApplier::previewReplacements(diff);
    } catch (const DiffError &) {
        return {};
    }
    if (previews.isEmpty()) return {};
    QString sb;
    sb += QStringLiteral("<div class=\"change-preview\">");
    sb += QStringLiteral("<div class=\"change-preview-heading\">") + escapeHtml(Messages::previewHeading()) + QStringLiteral("</div>");
    for (int i = 0; i < previews.size(); ++i) {
        const DiffApplier::ChangePreview &p = previews.at(i);
        sb += QStringLiteral("<div class=\"change-preview-label\">")
              + escapeHtml(Messages::previewChangeLabel(i + 1, p.added, p.removed)) + QStringLiteral("</div>");
        sb += QStringLiteral("<pre class=\"change-preview-block\">");
        for (const DiffApplier::PreviewLine &line : p.lines) {
            const bool added = line.kind == DiffApplier::LineKind::Added;
            const QString text = line.text.isEmpty() ? QStringLiteral("\u200b") : escapeHtml(line.text);
            sb += QStringLiteral("<span class=\"") + (added ? QStringLiteral("change-added") : QStringLiteral("change-context"))
                  + QStringLiteral("\">") + text + QStringLiteral("</span>\n");
        }
        sb += QStringLiteral("</pre>");
    }
    sb += QStringLiteral("</div>");
    return sb;
}

QString ChatHtmlRenderer::buildChangePreviewText(const QString &diff) {
    if (diff.trimmed().isEmpty()) return {};
    QList<DiffApplier::ChangePreview> previews;
    try {
        previews = DiffApplier::previewReplacements(diff);
    } catch (const DiffError &) {
        return {};
    }
    if (previews.isEmpty()) return {};
    QString sb;
    sb += QStringLiteral("\n\n") + Messages::previewHeading();
    for (int i = 0; i < previews.size(); ++i) {
        const DiffApplier::ChangePreview &p = previews.at(i);
        sb += QStringLiteral("\n\n") + Messages::previewChangeLabel(i + 1, p.added, p.removed) + QStringLiteral("\n");
        for (const DiffApplier::PreviewLine &line : p.lines) {
            const bool added = line.kind == DiffApplier::LineKind::Added;
            sb += (added ? QStringLiteral("+ ") : QStringLiteral("  ")) + line.text + QStringLiteral("\n");
        }
    }
    return sb;
}

QString ChatHtmlRenderer::escapeHtml(const QString &text) {
    QString t = text;
    t.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    t.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    t.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    t.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    t.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return t;
}

QString ChatHtmlRenderer::jsQuote(const QString &text) {
    QString t = text;
    t.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    t.replace(QLatin1Char('\''), QStringLiteral("\\'"));
    t.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    return QLatin1Char('\'') + t + QLatin1Char('\'');
}

}  // namespace aichat
