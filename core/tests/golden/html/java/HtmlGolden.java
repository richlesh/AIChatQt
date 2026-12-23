// (c) 2026 Glowing Cat Software
// Generates expected/*.html from cases.txt using the ORIGINAL Java pipeline
// (AIChatPanel.renderMarkdownToHtml with MarkdownExtras, commonmark-java 0.24.0 and EmojiReplacer).
import com.glowingcat.aichat.EmojiReplacer;
import com.glowingcat.aichat.MarkdownExtras;
import org.commonmark.Extension;
import org.commonmark.ext.autolink.AutolinkExtension;
import org.commonmark.ext.gfm.strikethrough.StrikethroughExtension;
import org.commonmark.ext.gfm.tables.TablesExtension;
import org.commonmark.ext.task.list.items.TaskListItemsExtension;
import org.commonmark.node.Node;
import org.commonmark.parser.Parser;
import org.commonmark.renderer.html.HtmlRenderer;

import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;

public class HtmlGolden {
    static final List<Extension> EXT = List.of(TablesExtension.create(), StrikethroughExtension.create(),
            TaskListItemsExtension.create(), AutolinkExtension.create());
    static final Parser P = Parser.builder().extensions(EXT).build();
    static final HtmlRenderer R = HtmlRenderer.builder().extensions(EXT).build();

    // Verbatim copy of AIChatPanel.renderMarkdownToHtml.
    static String renderMarkdownToHtml(String markdown) {
        if (markdown == null || markdown.isEmpty()) return "";
        String converted = markdown.replaceAll("\\\\\\(\\s*(.+?)\\s*\\\\\\)", "\\$$1\\$");
        converted = converted.replaceAll("(?s)\\\\\\[(.+?)\\\\\\]", "\\$\\$$1\\$\\$");
        converted = MarkdownExtras.preprocessMarkdown(converted);
        converted = MarkdownExtras.protectEscapedDollars(converted);
        Node document = P.parse(converted);
        String html = R.render(document);
        html = MarkdownExtras.postProcessHtml(html);
        html = MarkdownExtras.markInlineMath(html);
        return EmojiReplacer.replaceEmoji(html);
    }

    // Verbatim copy of AIChatPanel.rowHash.
    static String rowHash(String rowHtml) {
        return Integer.toHexString(rowHtml.hashCode()) + "-" + rowHtml.length();
    }

    // Verbatim copy of AIChatPanel.escapeHtml / jsQuote / codeBlockStateJson.
    static String escapeHtml(String text) {
        return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;").replace("\n", "<br>");
    }
    static String jsQuote(String text) {
        return "'" + text.replace("\\", "\\\\").replace("'", "\\'").replace("\n", "\\n") + "'";
    }

    public static void main(String[] args) throws Exception {
        Path dir = Path.of(args[0]);
        String all = Files.readString(dir.resolve("cases.txt"), StandardCharsets.UTF_8);
        Path out = dir.resolve("expected");
        Files.createDirectories(out);
        StringBuilder hashes = new StringBuilder();
        String name = null;
        StringBuilder body = new StringBuilder();
        List<String[]> cases = new ArrayList<>();
        for (String line : all.split("\n", -1)) {
            if (line.startsWith("@@@ ")) {
                if (name != null) cases.add(new String[]{name, body.toString()});
                name = line.substring(4).trim();
                body.setLength(0);
            } else {
                body.append(line).append('\n');
            }
        }
        if (name != null) cases.add(new String[]{name, body.toString()});
        for (String[] c : cases) {
            String md = c[1];
            if (md.endsWith("\n")) md = md.substring(0, md.length() - 1);   // the separator newline
            if (md.endsWith("\n")) md = md.substring(0, md.length() - 1);   // the blank line before the next @@@ is not content
            String html = renderMarkdownToHtml(md);
            Files.writeString(out.resolve(c[0] + ".html"), html, StandardCharsets.UTF_8);
            hashes.append(c[0]).append('\t').append(rowHash(html)).append('\n');
        }
        Files.writeString(out.resolve("_rowhash.tsv"), hashes.toString(), StandardCharsets.UTF_8);
        // Small helper fixtures for escapeHtml / jsQuote.
        String[] samples = {"a & b < c > d \"q\" 'x'\nline2", "it's a \\ test\nnew", "plain", ""};
        StringBuilder h = new StringBuilder();
        for (String s : samples) {
            h.append(escapeHtml(s).replace("\n", "\\n")).append('\t').append(jsQuote(s)).append('\n');
        }
        Files.writeString(out.resolve("_escape.tsv"), h.toString(), StandardCharsets.UTF_8);
        // syncChat script exactly as AIChatPanel.buildSyncScript builds it (Gson default, i.e. HTML-safe escaping).
        com.google.gson.Gson gson = new com.google.gson.Gson();
        com.google.gson.JsonArray rows = new com.google.gson.JsonArray();
        for (String n : new String[]{"mixed-everything", "math-paren", "entities", "unicode-emoji-literal"}) {
            String row = Files.readString(out.resolve(n + ".html"), StandardCharsets.UTF_8);
            com.google.gson.JsonObject o = new com.google.gson.JsonObject();
            o.addProperty("h", rowHash(row));
            o.addProperty("html", row);
            rows.add(o);
        }
        String thinking = "<div class=\"thinking\">it's \u2715 & <b>x</b>\u2028</div>";
        Files.writeString(out.resolve("_sync.txt"), "syncChat(" + gson.toJson(rows) + "," + gson.toJson(thinking) + "," + true + ");", StandardCharsets.UTF_8);
        System.out.println("wrote " + cases.size() + " cases");
    }
}
